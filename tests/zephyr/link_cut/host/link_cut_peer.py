#!/usr/bin/env python3
"""link_cut の相手役（ROS 2 側）。1 秒ごとに /down へ送り、/up を受けて表示する。引数は動かす秒数。"""
import sys
import time

import rclpy
from std_msgs.msg import String


def main():
    end = time.monotonic() + float(sys.argv[1])
    rclpy.init()
    node = rclpy.create_node('link_cut_peer')
    node.create_subscription(String, 'up', lambda m: print('RX', m.data, flush=True), 10)
    pub = node.create_publisher(String, 'down', 10)
    count = 0

    def tick():
        nonlocal count
        pub.publish(String(data=f'down {count}'))
        print('TX', count, flush=True)  # 呼び出し元が終わると、ここで BrokenPipeError になって終わる
        count += 1

    node.create_timer(1.0, tick)
    while time.monotonic() < end:
        rclpy.spin_once(node, timeout_sec=0.5)


main()
