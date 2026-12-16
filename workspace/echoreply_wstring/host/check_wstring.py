#!/usr/bin/env python3
"""echoreply_wstring の相手役。ボードが起動してから始める（書き込み中に送った分は届かない）。
/to_stm に送り、/to_linux の返事が「送った文字列 + （mROS Z）」かを確かめる。"""
import sys
import time

import rclpy
from example_interfaces.msg import WString

SUFFIX = "（mROS Z）"
CASES = ["", "a", "hello", "こんにちは", "漢字とkanaの混在", "絵文字😀あり", "あ" * 200]

rclpy.init()
node = rclpy.create_node("check_wstring")
got = []
sub = node.create_subscription(WString, "to_linux", lambda m: got.append(m.data), 10)
pub = node.create_publisher(WString, "to_stm", 10)

end = time.time() + 60
while time.time() < end and not (pub.get_subscription_count() and node.count_publishers("to_linux")):
    rclpy.spin_once(node, timeout_sec=0.2)
time.sleep(2)

bad = 0
for text in CASES:
    got.clear()
    pub.publish(WString(data=text))
    end = time.time() + 5
    while time.time() < end and not got:
        rclpy.spin_once(node, timeout_sec=0.2)
    ok = got == [text + SUFFIX]
    bad += not ok
    print(f"{'OK' if ok else 'NG'}  len={len(text)}  sent={text[:20]!r}  got={[g[:30] for g in got]}", flush=True)
print(f"WSTRING RESULT {'PASS' if bad == 0 else 'FAIL'} ({len(CASES) - bad}/{len(CASES)})", flush=True)
rclpy.shutdown()
sys.exit(1 if bad else 0)
