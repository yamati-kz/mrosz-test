#!/usr/bin/env python3
"""
qos サンプルの相手役。ボードを起動する（書き込む）前に始める。
  1. /config に 2 つ publish しておく（transient_local）。後から起動したボードに、最後の 1 つが届くこと（ボードのログで確認）
  2. グラフに、ボードの QoS が見えること
  3. /latched: 後から参加して、transient_local なら最後の 3 つ、volatile なら 0 であること
  4. /sensor: best_effort で、約 10 Hz で届くこと
"""
import sys
import time

import rclpy
from rclpy.qos import DurabilityPolicy, QoSProfile, ReliabilityPolicy, qos_profile_sensor_data
from std_msgs.msg import String

TL = DurabilityPolicy.TRANSIENT_LOCAL
rclpy.init()
node = rclpy.create_node("check_qos")
bad = 0


def spin(sec, until=lambda: False):
    end = time.time() + sec
    while time.time() < end and not until():
        rclpy.spin_once(node, timeout_sec=0.1)


def check(name, ok, detail):
    global bad
    bad += not ok
    print(f"{'OK' if ok else 'NG'}  {name}: {detail}", flush=True)


config = node.create_publisher(String, "config", QoSProfile(depth=1, durability=TL))
for text in ("early 1", "early 2"):
    config.publish(String(data=text))
print("published /config early 1, early 2", flush=True)

# 起動し直したボードを待つ。書き込む前のボードが動いていれば、/sensor の番号が戻るのを待つ
first = []
s = node.create_subscription(String, "sensor", lambda m: first.append(int(m.data)), qos_profile_sensor_data)
spin(5)
running = bool(first)


def restarted():
    return any(b < a for a, b in zip(first, first[1:])) if running else bool(first)


spin(240, restarted)
if not restarted():
    print("QOS RESULT FAIL (board did not start)", flush=True)
    sys.exit(1)
node.destroy_subscription(s)
spin(5)

for topic, infos, want in (
        ("/latched", node.get_publishers_info_by_topic("/latched"), ("RELIABLE", "TRANSIENT_LOCAL", 3)),
        ("/sensor", node.get_publishers_info_by_topic("/sensor"), ("BEST_EFFORT", "VOLATILE", 5)),
        ("/config", node.get_subscriptions_info_by_topic("/config"), ("RELIABLE", "TRANSIENT_LOCAL", 1))):
    q = [(i.qos_profile.reliability.name, i.qos_profile.durability.name, i.qos_profile.depth) for i in infos]
    check(f"graph {topic}", want in q, q)

for name, qos, want in (
        ("transient_local depth 3", QoSProfile(depth=3, durability=TL), ["latched 3", "latched 4", "latched 5"]),
        ("transient_local depth 1", QoSProfile(depth=1, durability=TL), ["latched 5"]),
        ("transient_local best_effort depth 3",
         QoSProfile(depth=3, durability=TL, reliability=ReliabilityPolicy.BEST_EFFORT),
         ["latched 3", "latched 4", "latched 5"]),
        ("volatile", QoSProfile(depth=3), [])):
    got = []
    s = node.create_subscription(String, "latched", lambda m: got.append(m.data), qos)
    spin(4)
    node.destroy_subscription(s)
    check(f"late joiner {name}", got == want, got)

got = []
s = node.create_subscription(String, "sensor", lambda m: got.append(int(m.data)), qos_profile_sensor_data)
spin(2, lambda: bool(got))
got.clear()
spin(10)
lost = got[-1] - got[0] + 1 - len(got) if got else -1
check("sensor best_effort 10 s", 95 <= len(got) <= 105 and lost == 0, f"{len(got)} msgs, lost {lost}")

config.publish(String(data="live 3"))
spin(2)
late = node.create_publisher(String, "config", QoSProfile(depth=1, durability=TL))
late.publish(String(data="late publisher 4"))
spin(3)
print(f"QOS RESULT {'PASS' if bad == 0 else 'FAIL'}", flush=True)
