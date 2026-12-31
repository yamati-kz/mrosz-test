#!/usr/bin/env python3
"""tests/zephyr/link_cut を書き込んだボードを長い時間記録し、つながっている間の停止と抜けを数える

書き込みは行わない。先に west で書き込んでおく。複数のボードを同時に記録できる。

使い方の例:
  tools/link_cut_log.py -s 7200 -o /tmp/log m5=4:/dev/serial/by-id/... h7=1:/dev/serial/by-id/...
                                         # 名前=Domain ID:シリアルポート
  tools/link_cut_log.py -o /tmp/log      # 記録ずみのログを、もう一度集計する

ログ: <名前>.log（シリアルと相手役）、router.ss（orin のルータから見た TCP の接続の状態、1 秒ごと）
"""
import argparse
import glob
import os
import re
import subprocess
import sys
import threading
import time

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from link_cut_test import APP, LAG, LINE, Recorder, read_serial  # noqa: E402

GAP = 2.5  # つながっている間に、これより長く届かなければ「停止」と数える（1 秒に 1 通）
SS = '''
import re, subprocess, time
KEYS = ('lastrcv', 'lastsnd', 'lastack', 'unacked', 'retrans', 'backoff', 'rto', 'snd_wnd', 'bytes_received')
while True:
    out = subprocess.run(['ss', '-tinH', 'sport = :7447'], capture_output=True, text=True).stdout.split('\\n')
    for a, b in zip(out[::2], out[1::2]):
        p = a.split()
        v = [(k, re.search(rf'(?<!\\w){k}:(\\S+)', b)) for k in KEYS]
        print(p[4], 'rq', p[1], 'sq', p[2], *[f'{k}={m[1] if m else 0}' for k, m in v], flush=True)
    time.sleep(1)
'''


def summarize(lines):
    """記録の行から、方向ごとの (件数, 抜け, 停止のリスト, 再開までの秒数のリスト, 再開しなかった回数) を返す"""
    msgs, cuts, joins, last = {'up': [], 'down': []}, [], [], 0.0
    for line in lines:
        m = LINE.match(line)
        if not m:
            continue
        last, text = float(m[1]), f'{m[2]} {m[3]}'
        if q := re.match(r'(?:PEER RX (up)|SER GOT (down)) (\d+)$', text):
            msgs[q[1] or q[2]].append((last, int(q[3])))
        elif q := re.match(r'SER (CUT|JOIN) \d+$', text):
            (cuts if q[1] == 'CUT' else joins).append(last)
    result = {}
    for name, got in msgs.items():
        lost, stalls, resumes, dead = 0, [], [], 0
        # つながっている区間（最初、各切断のあと）ごとに見る。次に切るまで届かなかった場合も、停止に数える
        for start, stop in zip([None, *joins], [*cuts, last][:len(joins) + 1]):
            part = [(t, n) for t, n in got if (start is None or t >= start - LAG) and t <= stop + LAG]
            if start is not None:
                # 切る直前の分が、LAG の範囲に入ることはない（切断は 5 秒以上）
                if not part:
                    dead += 1
                    continue
                resumes.append(max(part[0][0] - start, 0.0))
            lost += sum(b[1] - a[1] - 1 for a, b in zip(part, part[1:]))
            times = [t for t, _ in part] + [stop]
            stalls += [(x, y - x) for x, y in zip(times, times[1:]) if y - x > GAP]
        result[name] = (len(got), lost, stalls, resumes, dead)
    return result


def report(name, lines):
    boots = sum('*** Booting' in x for x in lines)
    print(f'{name}: 起動の表示 {boots} 回、PORT（シリアルの途切れ） {sum(" PORT " in x for x in lines)} 回')
    for way, (count, lost, stalls, resumes, dead) in summarize(lines).items():
        text = f'  {way}: {count} 件、抜け {lost}、{GAP} 秒を超える停止 {len(stalls)} 回'
        if resumes or dead:
            text += f'、切断 {len(resumes) + dead} 回のうち再開 {len(resumes)} 回'
        if resumes:
            text += f'（{min(resumes):.1f}〜{max(resumes):.1f} 秒）'
        print(text)
        for at, sec in stalls:
            print(f'    {at:.1f} 秒から {sec:.1f} 秒')


def ping_when_stalled(rec, end):
    """つながっているのに 5 秒止まったら ping を打つ。切断中と再開待ちの間は、復帰に影響しないよう打たない"""
    ip, cut, seen, last = None, False, 0, time.monotonic()
    while time.monotonic() < end:
        while seen < len(rec.lines):
            text = rec.lines[seen]
            seen += 1
            if ' SER GOT ' in text:
                last, cut = time.monotonic(), False
            elif ' SER CUT ' in text:
                cut = True
            elif q := re.search(r'net_dhcpv4: Received: ([\d.]+)', text):
                ip = q[1]
        if ip and not cut and time.monotonic() - last > 5:
            ok = subprocess.run(['ping', '-c1', '-W1', ip], capture_output=True).returncode == 0
            rec.add('PING', f'{ip} {"OK" if ok else "NG"}')
        time.sleep(1)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('-s', '--seconds', type=int, default=3600, help='記録する秒数（既定 3600）')
    ap.add_argument('-o', '--out', required=True, help='ログを置くディレクトリ')
    ap.add_argument('--peer', default='orin', help='相手役を動かす ssh の接続先（既定 orin）')
    ap.add_argument('boards', nargs='*', metavar='名前=DOMAIN:PORT')
    a = ap.parse_args()
    if not a.boards:
        logs = sorted(glob.glob(f'{a.out}/*.log'))
        for path in logs:
            with open(path) as f:
                report(os.path.basename(path)[:-4], f.read().split('\n'))
        return 0 if logs else 2

    targets = []
    for text in a.boards:
        m = re.match(r'(\w+)=(\d+):(.+)$', text)
        if not m or not os.path.exists(m[3]):
            ap.error(f'名前=DOMAIN:PORT の形でないか、ポートがありません: {text}')
        targets.append(m.groups())
    os.makedirs(a.out, exist_ok=True)
    if glob.glob(f'{a.out}/*.log'):
        ap.error(f'{a.out} に前の記録があります。別のディレクトリを指定してください')
    recs = {name: Recorder(f'{a.out}/{name}.log') for name, _, _ in targets}
    recs['router'] = Recorder(f'{a.out}/router.ss')
    t0 = time.monotonic()
    end = t0 + a.seconds
    for r in recs.values():
        r.t0 = t0

    def remote(rec, kind, command, code):
        while time.monotonic() < end - 3:
            p = subprocess.Popen(['ssh', '-o', 'ConnectTimeout=10', '-o', 'ServerAliveInterval=30', a.peer, command],
                                 stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            p.stdin.write(code)
            p.stdin.close()
            for x in p.stdout:
                rec.add(kind, x)
            rec.add(kind, 'EXIT')
            time.sleep(3)

    with open(f'{APP}/host/link_cut_peer.py') as f:
        code = f.read()
    jobs = [(remote, (recs['router'], 'SS', f'timeout {a.seconds} python3 -', SS))]
    for name, domain, port in targets:
        jobs += [(read_serial, (port, recs[name])), (ping_when_stalled, (recs[name], end)),
                 (remote, (recs[name], 'PEER', f'. ~/ros2env.sh; ROS_DOMAIN_ID={domain} python3 - {a.seconds}', code))]
    for func, args in jobs:
        threading.Thread(target=func, args=args, daemon=True).start()
    time.sleep(a.seconds)
    for name, _, _ in targets:
        report(name, list(recs[name].lines))
    return 0


if __name__ == '__main__':
    sys.exit(main())
