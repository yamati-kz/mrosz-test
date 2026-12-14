#!/usr/bin/env python3
"""mturtle_teleop_joy の確認用（orin などの ROS 2 側で実行する）

turtlesim_node を別に起動しておき、このスクリプトで
  - /turtle1/cmd_vel の受信回数・周期・受信間隔の最大値を、10 秒ごとに "stats:" として表示する
  - コンソールモードの値（linear.x が 0 / ±0.5、angular.z が 0 / ±1.0）に変わったら "cmd_vel:" を表示する。
    そのときの亀の姿勢と、前の変化からの移動距離（＝前の値で動いた量）も出す
    （ジョイスティックのモードの値は、変わるたびには表示しない。スティック無しでは入力が揺れるため）
  - /turtle1/pose が最初の位置から 0.1 以上動いたら "TURTLE MOVED" を表示する

例:
  ros2 run turtlesim turtlesim_node &   # 画面が無い場合は QT_QPA_PLATFORM=offscreen を付ける
  python3 -u watch_cmd_vel.py
"""
import math
import os
import signal
import time

import rclpy
from geometry_msgs.msg import Twist
from rclpy.node import Node
from turtlesim.msg import Pose

CONSOLE_LIN = (0.0, 0.5, -0.5)
CONSOLE_ANG = (0.0, 1.0, -1.0)


class WatchCmdVel(Node):
    def __init__(self):
        super().__init__('watch_cmd_vel')
        self.n = 0
        self.n_window = 0
        self.first = None
        self.last = None
        self.max_gap = 0.0
        self.max_gap_window = 0.0
        self.prev = None
        self.change_pose = None
        self.start_pose = None
        self.pose = None
        self.moved = False
        self.create_subscription(Twist, '/turtle1/cmd_vel', self.on_cmd_vel, 100)
        self.create_subscription(Pose, '/turtle1/pose', self.on_pose, 10)
        self.create_timer(10.0, self.on_stats)
        print('waiting for /turtle1/cmd_vel and /turtle1/pose', flush=True)

    def on_cmd_vel(self, msg):
        now = time.monotonic()
        if self.last is not None:
            gap = now - self.last
            self.max_gap = max(self.max_gap, gap)
            self.max_gap_window = max(self.max_gap_window, gap)
        else:
            self.first = now
            print('first cmd_vel received', flush=True)
        self.last = now
        self.n += 1
        self.n_window += 1
        cur = (round(msg.linear.x, 4), round(msg.angular.z, 4))
        if cur != self.prev and cur[0] in CONSOLE_LIN and cur[1] in CONSOLE_ANG:
            # 値が変わった時点の亀の姿勢と、前の変化からの移動距離（前の値で動いた量）を出す
            extra = ''
            if self.pose is not None:
                p = (self.pose.x, self.pose.y, self.pose.theta)
                extra = f' pose=({p[0]:.3f},{p[1]:.3f},{p[2]:.3f})'
                if self.change_pose is not None:
                    d = math.hypot(p[0] - self.change_pose[0], p[1] - self.change_pose[1])
                    dth = p[2] - self.change_pose[2]
                    extra += f' moved_since_prev_change={d:.3f} dtheta={dth:.3f}'
                self.change_pose = p
            print(f'cmd_vel: linear.x={msg.linear.x:.4f} angular.z={msg.angular.z:.4f} '
                  f'(n={self.n}){extra}', flush=True)
        self.prev = cur

    def on_pose(self, msg):
        self.pose = msg
        if self.start_pose is None:
            self.start_pose = (msg.x, msg.y, msg.theta)
            print(f'pose start: x={msg.x:.3f} y={msg.y:.3f} theta={msg.theta:.3f}', flush=True)
            return
        d = math.hypot(msg.x - self.start_pose[0], msg.y - self.start_pose[1])
        dth = abs(msg.theta - self.start_pose[2])
        if not self.moved and (d > 0.1 or dth > 0.1):
            self.moved = True
            print(f'TURTLE MOVED x={msg.x:.3f} y={msg.y:.3f} theta={msg.theta:.3f}', flush=True)

    def on_stats(self):
        if self.n == 0:
            print('stats: no cmd_vel yet', flush=True)
            return
        span = (self.last - self.first) if self.n > 1 else 0.0
        rate = (self.n - 1) / span if span > 0 else 0.0
        pose = (f' pose=({self.pose.x:.2f},{self.pose.y:.2f},{self.pose.theta:.2f})'
                if self.pose else '')
        last = self.prev
        print(f'stats: n={self.n} window={self.n_window} rate={rate:.2f}Hz '
              f'max_gap={self.max_gap * 1000:.0f}ms window_max_gap={self.max_gap_window * 1000:.0f}ms '
              f'last=({last[0]:.3f},{last[1]:.3f}){pose}', flush=True)
        self.n_window = 0
        self.max_gap_window = 0.0


def main():
    rclpy.init()
    # ssh 越しに止めたとき（SIGTERM / SIGHUP）、rclpy の終了処理で止まったまま残らないよう、すぐ終える
    for sig in (signal.SIGTERM, signal.SIGHUP):
        signal.signal(sig, lambda *_: os._exit(0))
    node = WatchCmdVel()
    try:
        # 受信が無い間も Python に戻り、シグナルのハンドラが動くよう、タイムアウト付きで回す
        while True:
            rclpy.spin_once(node, timeout_sec=0.5)
    except KeyboardInterrupt:
        pass


if __name__ == '__main__':
    main()
