"""tools/link_cut_test.py の判定のテスト（実機は使わない）"""
import importlib.util
import os

path = os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../tools/link_cut_test.py')
spec = importlib.util.spec_from_file_location('link_cut_test', path)
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)

# 20 秒に 5 秒、65 秒に 30 秒切る。down は、再開が 1 秒遅い
CUTS, OFF_ON, RESUME = [5, 30], [(20, 25), (65, 95)], [(20, 28), (65, 120)]


def log(skip=(), extra=(), resume=RESUME, cut=True, late=lambda t: t):
    rows = [(0.5, 'SER *** Booting Zephyr OS build v4.5.1 ***'), (135, 'SER CUTS DONE'), *extra]
    for (off, on), s in zip(OFF_ON, CUTS):
        rows += [(off, f'SER CUT {s}'), (on, f'SER JOIN {s}')]
    for n in range(2, 135):
        t = n + 0.3
        rows.append((t, f'SER PUB up {n}'))
        if n in skip or (cut and any(a < t < b for a, b in resume)):
            continue
        rows.append((late(t + 0.1), f'PEER RX up {n}'))
        if not (cut and any(b <= t < b + 1 for _, b in resume)):
            rows.append((t + 0.2, f'SER GOT down {n}'))
    return [f'{t:8.2f} {x}' for t, x in sorted(rows)]


def check(name, lines, want, cuts=CUTS):
    ok, report = mod.judge(lines, cuts, 35)
    ng = [x for x in report if x.startswith('NG')]
    assert ok == (want is None) and (want is None or any(want in x for x in ng)), (name, report)


check('復帰した', log(), None)
report = mod.judge(log(), CUTS, 35)[1]
assert len(report) == 4 and '3.4 秒で再開、届かなかった 8 件' in report[0], report
check('切れていない', log(cut=False), '切れていない')
check('再開しない', log(resume=[(20, 28), (65, 999)]), '再開しなかった')
check('再開が遅い', log(resume=[(20, 28), (65, 131)]), '上限')
check('再開後の抜け', log(skip=(40,)), '抜けがある')
# 実機で起きた例: 切る約 10 秒前から止まり、切る直前にまとめて届く。番号は抜けない
check('切る前に止まった', log(late=lambda t: 64.5 if 54 < t < 64.5 else t), '秒止まった')
check('切るまで届かない', log(skip=range(55, 65)), '秒止まった')
check('最後に止まった', log(skip=range(125, 135)), '秒止まった')
# シリアルが 1 秒遅れて届くと、「つないだ」の前に相手役が受け取ったように見える
check('時刻のずれ', log(resume=[(20, 24), (65, 94)]), None)
check('再起動', log(extra=[(50, 'SER *** Booting Zephyr OS build v4.5.1 ***')]), '起動し直した')
check('USB の切断', log(extra=[(50, 'PORT EOF')]), 'シリアルが途切れた')
check('途中で止まった', log()[:150], '最後まで進まなかった')
check('通信が無い', [x for x in log() if ' RX up' not in x], '切る前の通信が無い')
check('空の記録', [], '最後まで進まなかった')
print('LINK_CUT_JUDGE_OK')

# 長時間の記録の集計（tools/link_cut_log.py）
path = os.path.join(os.path.dirname(path), 'link_cut_log.py')
spec = importlib.util.spec_from_file_location('link_cut_log', path)
rec = importlib.util.module_from_spec(spec)
spec.loader.exec_module(rec)


def count(lines):
    return {k: (lost, len(stalls), len(resumes), dead) for k, (_, lost, stalls, resumes, dead) in
            rec.summarize(lines).items()}


assert count(log()) == {'up': (0, 0, 2, 0), 'down': (0, 0, 2, 0)}, count(log())
assert count(log(cut=False))['up'][:2] == (0, 0)
# まとめて届いた停止は、抜けなしで 1 回。切るまで届かない停止と、記録の終わりの停止も数える
assert count(log(late=lambda t: 64.5 if 54 < t < 64.5 else t))['up'] == (0, 1, 2, 0)
assert count(log(skip=range(55, 65))) == {'up': (0, 1, 2, 0), 'down': (0, 1, 2, 0)}
assert count(log(skip=range(125, 135)))['down'] == (0, 1, 2, 0)
assert count(log(skip=(40,)))['up'][0] == 1
assert count(log(resume=[(20, 28), (65, 999)]))['up'] == (0, 0, 1, 1)
print('LINK_CUT_LOG_OK')
