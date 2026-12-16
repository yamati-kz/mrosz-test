#!/usr/bin/env python3
"""ROS 2 側（orin）の相手役。mros2-mbed の sub_long_string_pub_crc_node 相当。

/to_linux の std_msgs/msg/String を受信し、その CRC32 を std_msgs/msg/UInt32 として /to_stm へ返す。
CRC32 は zlib.crc32（IEEE 802.3、多項式 0xEDB88320）で、マイコン側の実装と同じ値になる。

使い方:
    source /opt/ros/jazzy/setup.bash
    export RMW_IMPLEMENTATION=rmw_zenoh_cpp
    python3 sub_long_string_pub_crc.py
"""
import zlib

import rclpy
from rclpy.node import Node
from std_msgs.msg import String, UInt32


class SubLongStringPubCrc(Node):
    def __init__(self):
        super().__init__("sub_long_string_pub_crc_node")
        self.pub = self.create_publisher(UInt32, "to_stm", 10)
        self.sub = self.create_subscription(String, "to_linux", self.on_string, 10)

    def on_string(self, msg):
        data = msg.data.encode("utf-8")
        crc = zlib.crc32(data) & 0xFFFFFFFF
        self.get_logger().info(f"received len={len(data)} crc=0x{crc:08x}")
        out = UInt32()
        out.data = crc
        self.pub.publish(out)


def main():
    rclpy.init()
    node = SubLongStringPubCrc()
    try:
        rclpy.spin(node)
    except KeyboardInterrupt:
        pass
    node.destroy_node()
    rclpy.shutdown()


if __name__ == "__main__":
    main()
