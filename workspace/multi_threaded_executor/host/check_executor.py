#!/usr/bin/env python3
"""multi_threaded_executor の確認用。

/chatter の受信の間隔と欠落を数えながら、5 秒ごとに /work を 2 つ続けて送り、
/done が返るまでの時間を測る。10 秒ごとに集計を表示する。
"""
import time

import rclpy
from std_msgs.msg import String

rclpy.init()
node = rclpy.create_node('check_executor')
last = None
last_n = None
gap = total_gap = 0.0
count = lost = total_lost = works = dones = 0
sent = {}
took = []
running = []


def on_chatter(msg):
    global last, last_n, gap, count, lost
    now = time.monotonic()
    if last is not None:
        gap = max(gap, now - last)
        lost += max(int(msg.data) - last_n - 1, 0)
    last, last_n = now, int(msg.data)
    count += 1


def on_done(msg):
    global dones
    name, run = msg.data.split(' running=')
    dones += 1
    running.append(int(run))
    if name in sent:
        took.append(time.monotonic() - sent.pop(name))


def send_work():
    global works
    if last is None:
        return
    for _ in range(2):
        name = f'w{works}'
        works += 1
        sent[name] = time.monotonic()
        pub.publish(String(data=name))


def report():
    global gap, count, lost, total_gap, total_lost
    total_gap = max(total_gap, gap)
    total_lost += lost
    print(f'stats: chatter={count} lost={lost} max_gap={gap * 1000:.0f}ms '
          f'(all: {total_gap * 1000:.0f}ms, lost {total_lost}) '
          f'work={dones}/{works} max_running={max(running, default=0)} '
          f'max_took={max(took, default=0):.2f}s', flush=True)
    gap, count, lost = 0.0, 0, 0


pub = node.create_publisher(String, 'work', 10)
node.create_subscription(String, 'chatter', on_chatter, 10)
node.create_subscription(String, 'done', on_done, 10)
node.create_timer(5.0, send_work)
node.create_timer(10.0, report)
try:
    rclpy.spin(node)
except KeyboardInterrupt:
    pass
