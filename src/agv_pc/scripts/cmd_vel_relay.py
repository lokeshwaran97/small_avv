#!/usr/bin/env python3
"""Nav2 (Jazzy) publishes geometry_msgs/Twist on /cmd_vel, but the robot's
diff_drive_controller takes TwistStamped. This node converts one to the other.

If use_zero_stamp is true the stamp is left at 0 and the controller uses its own
clock when it receives the message. That keeps the robot working even when the
PC and Pi clocks differ (the controller drops commands that look too old).
"""
import rclpy
from rclpy.executors import ExternalShutdownException
from rclpy.node import Node
from geometry_msgs.msg import Twist, TwistStamped


class CmdVelRelay(Node):
    def __init__(self):
        super().__init__('cmd_vel_relay')
        self.declare_parameter('input_topic', '/cmd_vel')
        self.declare_parameter('output_topic', '/diff_drive_controller/cmd_vel')
        self.declare_parameter('frame_id', 'base_footprint')
        self.declare_parameter('use_zero_stamp', True)
        self.declare_parameter('max_linear', 0.25)    # safety clamp, m/s
        self.declare_parameter('max_angular', 1.5)    # safety clamp, rad/s

        self.frame_id = self.get_parameter('frame_id').value
        self.zero_stamp = self.get_parameter('use_zero_stamp').value
        self.max_lin = self.get_parameter('max_linear').value
        self.max_ang = self.get_parameter('max_angular').value

        self.pub = self.create_publisher(
            TwistStamped, self.get_parameter('output_topic').value, 10)
        self.create_subscription(
            Twist, self.get_parameter('input_topic').value, self.on_twist, 10)
        self.get_logger().info(
            f"{self.get_parameter('input_topic').value} (Twist) -> "
            f"{self.get_parameter('output_topic').value} (TwistStamped)")

    @staticmethod
    def clamp(v, limit):
        return max(-limit, min(limit, v))

    def on_twist(self, msg: Twist):
        out = TwistStamped()
        if not self.zero_stamp:
            out.header.stamp = self.get_clock().now().to_msg()
        out.header.frame_id = self.frame_id
        out.twist.linear.x = self.clamp(msg.linear.x, self.max_lin)
        out.twist.angular.z = self.clamp(msg.angular.z, self.max_ang)
        self.pub.publish(out)


def main():
    rclpy.init()
    node = CmdVelRelay()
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
