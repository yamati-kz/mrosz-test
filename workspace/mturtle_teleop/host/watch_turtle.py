#!/usr/bin/env python3
"""mturtle_teleop の確認用（orin などの ROS 2 側で実行する）

turtlesim_node を別に起動しておき、このスクリプトで
  - /turtle1/cmd_vel（マイコンが publish する Twist）の受信を表示する
  - /turtle1/pose が最初の位置から 0.1 以上動いたら "TURTLE MOVED" を表示する

例:
  ros2 run turtlesim turtlesim_node &   # 画面が無い場合は QT_QPA_PLATFORM=offscreen を付ける
  python3 -u watch_turtle.py
"""
import math
import os
import signal

import rclpy
from geometry_msgs.msg import Twist
from rclpy.node import Node
from turtlesim.msg import Pose


class WatchTurtle(Node):
    def __init__(self):
        super().__init__('watch_turtle')
        self.start = None
        self.moved = False
        self.create_subscription(Twist, '/turtle1/cmd_vel', self.on_cmd_vel, 10)
        self.create_subscription(Pose, '/turtle1/pose', self.on_pose, 10)
        print('waiting for /turtle1/cmd_vel and /turtle1/pose', flush=True)

    def on_cmd_vel(self, msg):
        print(f'cmd_vel: linear.x={msg.linear.x:.4f} angular.z={msg.angular.z:.4f}', flush=True)

    def on_pose(self, msg):
        if self.start is None:
            self.start = (msg.x, msg.y, msg.theta)
            print(f'pose start: x={msg.x:.3f} y={msg.y:.3f} theta={msg.theta:.3f}', flush=True)
            return
        d = math.hypot(msg.x - self.start[0], msg.y - self.start[1])
        dth = abs(msg.theta - self.start[2])
        if not self.moved and (d > 0.1 or dth > 0.1):
            self.moved = True
            print(f'TURTLE MOVED x={msg.x:.3f} y={msg.y:.3f} theta={msg.theta:.3f}', flush=True)


def main():
    rclpy.init()
    # ssh 越しに止めたとき（SIGTERM / SIGHUP）、rclpy の終了処理で止まったまま残らないよう、すぐ終える
    for sig in (signal.SIGTERM, signal.SIGHUP):
        signal.signal(sig, lambda *_: os._exit(0))
    node = WatchTurtle()
    try:
        # 受信が無い間も Python に戻り、シグナルのハンドラが動くよう、タイムアウト付きで回す
        while True:
            rclpy.spin_once(node, timeout_sec=0.5)
    except KeyboardInterrupt:
        pass


if __name__ == '__main__':
    main()
