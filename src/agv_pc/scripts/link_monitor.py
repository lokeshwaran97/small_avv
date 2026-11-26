#!/usr/bin/env python3
"""Prints the state of the link to the robot every 2 s:
rate of /scan, odometry and joint states arriving from the Pi."""
import time

import rclpy
from rclpy.executors import ExternalShutdownException
from rclpy.node import Node
from rclpy.qos import qos_profile_sensor_data
from nav_msgs.msg import Odometry
from sensor_msgs.msg import JointState, LaserScan


class LinkMonitor(Node):
    def __init__(self):
        super().__init__('link_monitor')
        self.declare_parameter('scan_topic', '/scan')
        self.declare_parameter('odom_topic', '/diff_drive_controller/odom')
        self.declare_parameter('joint_topic', '/joint_states')
        self.counts = {}
        self.last = {}
        for name, topic, typ, qos in (
            ('scan', self.get_parameter('scan_topic').value, LaserScan, qos_profile_sensor_data),
            ('odom', self.get_parameter('odom_topic').value, Odometry, 10),
            ('joints', self.get_parameter('joint_topic').value, JointState, 10),
        ):
            self.counts[name] = 0
            self.last[name] = None
            self.create_subscription(typ, topic, self._cb(name), qos)
        self.t0 = time.monotonic()
        self.create_timer(2.0, self.report)

    def _cb(self, name):
        def cb(_msg):
            self.counts[name] += 1
            self.last[name] = time.monotonic()
        return cb

    def report(self):
        now = time.monotonic()
        dt = now - self.t0
        self.t0 = now
        parts = []
        for name, n in self.counts.items():
            parts.append(f'{name}: {n / dt:5.1f} Hz' if n else f'{name}: NO DATA')
            self.counts[name] = 0
        self.get_logger().info(' | '.join(parts))


def main():
    rclpy.init()
    node = LinkMonitor()
    try:
        rclpy.spin(node)
    except (KeyboardInterrupt, ExternalShutdownException):
        pass
    finally:
        node.destroy_node()
        if rclpy.ok():
            rclpy.shutdown()


if __name__ == '__main__':
    main()
