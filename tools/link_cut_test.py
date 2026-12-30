#!/usr/bin/env python3
"""通信の切断からの復帰を、ケーブルに触れずに確かめる（有線 LAN のボード。Lenovo などのビルド用 PC で実行する）

tests/zephyr/link_cut をビルドして書き込み、ボードの側からリンクを切って戻す。
ボードと ROS 2（orin）で 1 秒に 1 通ずつ送り合い、切断のたびに両方向が再開したかを判定する。

使い方の例:
  tools/link_cut_test.py                                          # NUCLEO-H743ZI2
  tools/link_cut_test.py -b esp32p4_function_ev_board/esp32p4/hpcore -p /dev/serial/by-id/...
  tools/link_cut_test.py -c "5 30"                                # 切る秒数を変える
  tools/link_cut_test.py -b esp32_devkitc/esp32/procpu -p PORT -- -DEXTRA_DTC_OVERLAY_FILE=...
複数のボードで同時に動かすときは、-d の Domain ID をボードごとに変える。

終了コード: 0=合格、1=不合格、2=ビルド・書き込み・準備の失敗
"""
import argparse
import glob
import os
import re
import select
import subprocess
import sys
import tempfile
import termios
import threading
import time
import tty

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
APP = os.path.join(REPO, 'tests/zephyr/link_cut')
START, SETTLE = 25, 40  # アプリの Kconfig へ渡す
LAG = 1.5    # 記録の時刻のずれの見込み（秒）。ESP32-P4 の USB のシリアルは、最大で約 1 秒遅れて届く
STALL = 5.0  # つながっている間に、これより長く届かなければ不合格（1 秒に 1 通）
LINE = re.compile(r'\s*([\d.]+) (SER|PEER|PORT) (.*)')


def judge(lines, cuts, limit):
    """記録の行（"秒 種類 内容"）から (合否, 報告の行のリスト) を返す"""
    events, up, down, ng = [], [], [], []
    started, end = False, None
    for line in lines:
        m = LINE.match(line)
        if not m:
            continue
        t, kind, text = float(m[1]), m[2], m[3]
        if kind == 'PORT':
            ng.append(f'{t:.0f} 秒: シリアルが途切れた（{text}）')
        elif kind == 'PEER':
            if q := re.match(r'RX up (\d+)$', text):
                up.append((t, int(q[1])))
        elif q := re.match(r'GOT down (\d+)$', text):
            down.append((t, int(q[1])))
        elif q := re.match(r'(CUT|JOIN) (\d+)$', text):
            events.append((t, q[1], int(q[2])))
        elif text.startswith('PUB'):
            started = True
        elif text.startswith('CUTS DONE'):
            end = t
        elif '*** Booting' in text and started:
            ng.append(f'{t:.0f} 秒: ボードが起動し直した')
        elif re.search(r'FATAL|CREATE FAILED|abort\(\)', text):
            ng.append(f'{t:.0f} 秒: {text}')
    if [(k, s) for _, k, s in events] != [(k, s) for s in cuts for k in ('CUT', 'JOIN')] or end is None:
        ng.append('予定した切断が最後まで進まなかった')

    report = []
    offs = [t for t, k, _ in events if k == 'CUT']
    ons = [t for t, k, _ in events if k == 'JOIN']
    for name, msgs in (('ボード→ROS 2', up), ('ROS 2→ボード', down)):
        # つながっている区間（最初、各切断のあと）ごとに、番号の抜けと、止まっていた時間を見る
        first = [(t, n) for t, n in msgs if not offs or t <= offs[0] + LAG]
        if len(first) < 3:
            ng.append(f'{name}: 切る前の通信が無い')
        periods = [('最初の切断の前', first, offs[0] if offs else None)]
        for i, (sec, off, on) in enumerate(zip(cuts, offs, ons)):
            head = f'{name} {i + 1} 回目（{sec} 秒）'
            if any(off + LAG < t < on - LAG for t, _ in msgs):
                ng.append(f'{head}: 切っている間も届いた（切れていない）')
            stop = offs[i + 1] if i + 1 < len(offs) else end
            before = [n for t, n in msgs if t <= off + LAG]
            after = [(t, n) for t, n in msgs if on - LAG <= t and (stop is None or t <= stop + LAG)]
            if not after:
                ng.append(f'{head}: 再開しなかった')
                continue
            resume = max(after[0][0] - on, 0.0)
            lost = after[0][1] - before[-1] - 1 if before else -1
            report.append(f'{head}: つないでから {resume:.1f} 秒で再開、届かなかった {lost} 件')
            if resume > limit:
                ng.append(f'{head}: 再開まで {resume:.1f} 秒（上限 {limit} 秒）')
            periods.append((f'{i + 1} 回目の切断のあと', after, stop))
        for where, part, stop in periods:
            if any(b[1] != a[1] + 1 for a, b in zip(part, part[1:])):
                ng.append(f'{name} {where}: 抜けがある')
            times = [t for t, _ in part] + ([stop] if stop is not None else [])
            for x, y in zip(times, times[1:]):
                if y - x > STALL:
                    ng.append(f'{name} {where}: つながっているのに {y - x:.1f} 秒止まった（{x:.0f} 秒から）')
    return not ng, report + ['NG ' + x for x in ng]


class Recorder:
    """シリアルと相手役の行を、同じ時計の時刻を付けて 1 つのファイルに記録する"""

    def __init__(self, path):
        self.path, self.lines = path, []
        self.t0, self.lock = time.monotonic(), threading.Lock()
        self.file = open(path, 'w', buffering=1)

    def add(self, kind, text):
        text = re.sub(r'\x1b\[[0-9;]*m', '', text).strip()
        if text:
            with self.lock:
                line = f'{time.monotonic() - self.t0:8.2f} {kind} {text}'
                self.lines.append(line)
                self.file.write(line + '\n')

    def seen(self, text):
        return any(text in x for x in list(self.lines))


def open_port(port):
    fd = os.open(port, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
    tty.setraw(fd)
    a = termios.tcgetattr(fd)
    a[4] = a[5] = termios.B115200
    a[2] = (a[2] | termios.CLOCAL | termios.CREAD) & ~termios.HUPCL
    termios.tcsetattr(fd, termios.TCSANOW, a)
    return fd


def read_serial(port, rec):
    fd, buf = None, b''
    # 開く前にたまっていた、書き込み前のログがまとめて届くことがある。最初の 0.5 秒は捨てる
    skip_until = time.monotonic() + 0.5
    while True:
        try:
            if fd is None:
                fd = open_port(port)
            if select.select([fd], [], [], 0.5)[0]:
                data = os.read(fd, 4096)
                if not data:
                    raise OSError('EOF')
                if time.monotonic() < skip_until:
                    continue
                *full, buf = (buf + data).split(b'\n')
                for x in full:
                    rec.add('SER', x.decode(errors='replace'))
        except OSError as e:
            if fd is not None:
                os.close(fd)
                fd = None
                rec.add('PORT', str(e))
            time.sleep(0.2)


def default_port(board):
    found = glob.glob('/dev/serial/by-id/*STLINK*') if board.startswith('nucleo_') else []
    if len(found) != 1:
        # 別のボードのログで判定しないよう、ポートは推測しない
        print(f'{board} のシリアルポートを -p で指定してください（ls /dev/serial/by-id）', file=sys.stderr)
        sys.exit(2)
    return found[0]


def run_west(args, venv, ws, log):
    """venv を有効にして west を動かす。成功なら True"""
    with open(log, 'w') as f:
        return subprocess.run(['bash', '-c', '. "$0" && cd "$1" && shift && exec west "$@"', venv, ws, *args],
                              stdin=subprocess.DEVNULL, stdout=f, stderr=subprocess.STDOUT).returncode == 0


def main():
    home = os.path.expanduser('~')
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('-b', '--board', default='nucleo_h743zi')
    ap.add_argument('-p', '--port', help='シリアルポート（nucleo_* は ST-LINK を自動で探す。ほかは必須）')
    ap.add_argument('-c', '--cuts', default='5 30 30 110', help='切る秒数の並び（既定 "5 30 30 110"）')
    ap.add_argument('-d', '--domain', type=int, default=0, help='ROS_DOMAIN_ID（既定 0）')
    ap.add_argument('-l', '--locator', default='tcp/192.168.0.11:7447')
    ap.add_argument('-t', '--limit', type=float, default=35, help='再開までの上限の秒数（既定 35）')
    ap.add_argument('cmake_args', nargs='*', metavar='-- CMAKE_ARG', help='west build の -- 以降に足す引数')
    ap.add_argument('--peer', default='orin', help='相手役を動かす ssh の接続先（既定 orin）')
    a = ap.parse_args()
    try:
        cuts = [int(x) for x in a.cuts.split()]
    except ValueError:
        cuts = []
    if not cuts or min(cuts) < 5:
        ap.error('-c は、5 以上の整数を空白で区切って書く')
    if not 0 < a.limit < SETTLE:
        ap.error(f'-t は {SETTLE} 秒より短くする（次の切断が始まるため）')
    port = a.port or default_port(a.board)
    if not os.path.exists(port):
        print(f'シリアルポートがありません: {port}', file=sys.stderr)
        return 2

    ws = os.environ.get('WS', f'{home}/mros-z_ws')
    venv = os.environ.get('VENV', f'{home}/zephyrproject/.venv/bin/activate')
    # 同時に動かしてもぶつからないよう、ビルドの場所とログをポートごとに分ける
    tag = os.path.basename(os.path.realpath(port))
    build = f'{ws}/build_link_cut_{tag}'
    print(f'== build: {a.board}（{build}）', flush=True)
    log = f'/tmp/link_cut_{tag}_build.log'
    if not run_west(['build', '-p', 'always', '-b', a.board, '-d', build, APP, '--',
                     f'-DCONFIG_MROS_Z_LOCATOR="{a.locator}"', f'-DCONFIG_MROS_Z_DOMAIN_ID={a.domain}',
                     f'-DCONFIG_LINK_CUT_SECONDS="{" ".join(map(str, cuts))}"',
                     f'-DCONFIG_LINK_CUT_START_SECONDS={START}', f'-DCONFIG_LINK_CUT_SETTLE_SECONDS={SETTLE}',
                     *a.cmake_args], venv, ws, log):
        print(f'ビルド失敗（{log}）', file=sys.stderr)
        return 2
    with open(f'{build}/zephyr/.config') as f:
        if 'CONFIG_WIFI=y\n' in f:
            print('Wi-Fi のボードには使えません（有線 LAN だけ）', file=sys.stderr)
            return 2

    print(f'== flash: {port}', flush=True)
    log = f'/tmp/link_cut_{tag}_flash.log'
    flash = ['-r', 'openocd'] if a.board.startswith('nucleo_') else \
        ['--esp-device', port] if a.board.startswith('esp32') else []
    if not run_west(['flash', '-d', build, *flash], venv, ws, log):
        print(f'書き込み失敗（{log}）', file=sys.stderr)
        return 2

    fd, path = tempfile.mkstemp(prefix=f'link_cut_{tag}_', suffix='.log', dir='/tmp')
    os.close(fd)
    rec = Recorder(path)
    total = START + sum(cuts) + SETTLE * len(cuts)
    print(f'== cut: {cuts} 秒（約 {total // 60 + 1} 分、記録 {path}）', flush=True)
    threading.Thread(target=read_serial, args=(port, rec), daemon=True).start()
    with open(f'{APP}/host/link_cut_peer.py') as src:
        peer = subprocess.Popen(['ssh', '-o', 'ConnectTimeout=10', a.peer,
                                 f'. ~/ros2env.sh; ROS_DOMAIN_ID={a.domain} python3 - {total + 60}'],
                                stdin=src, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)

    def read_peer():
        for x in peer.stdout:
            rec.add('PEER', x)

    threading.Thread(target=read_peer, daemon=True).start()
    try:
        end = time.monotonic() + total + 45
        while time.monotonic() < end and not rec.seen('SER CUTS DONE'):
            if peer.poll() is not None:
                print(f'相手役（{a.peer}）が途中で終わりました', file=sys.stderr)
                print('\n'.join([x for x in rec.lines if ' PEER ' in x][-5:]), file=sys.stderr)
                return 2
            time.sleep(0.5)
    finally:
        peer.terminate()
    ok, report = judge(list(rec.lines), cuts, a.limit)
    print('\n'.join(report))
    print(f'RESULT: {"PASS" if ok else "FAIL"} ({a.board}) log={path}')
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
