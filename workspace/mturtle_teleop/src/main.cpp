/*
 * mturtle_teleop: mros2-mbed の mturtle_teleop と同じ動作
 *   - シリアルコンソール（115200 8N1）から 1 文字ずつ読み、
 *     /turtle1/cmd_vel へ geometry_msgs/msg/Twist を publish する
 *   - キー配置は teleop_twist_keyboard と同じ
 *       u i o / j k l / m , .  : 進む向き（k は停止）
 *       q/z : 並進と回転の速さを 10% 上げる / 下げる
 *       w/x : 並進の速さだけを 10% 上げる / 下げる
 *       e/c : 回転の速さだけを 10% 上げる / 下げる
 * ROS 2 側は `ros2 run turtlesim turtlesim_node` で動かす。
 * mros2-mbed との差分: CR/LF は無視する（端末の Enter で誤入力の表示が出ないように）。
 */
#include <memory>

#include <zephyr/console/console.h>
#include <zephyr/kernel.h>

#include "rclcpp/rclcpp.hpp"
#include "geometry_msgs/msg/twist.hpp"

#include "mros_z-platform.h"

static geometry_msgs::msg::Twist make_twist(double linear_x, double angular_z)
{
	geometry_msgs::msg::Twist twist;

	twist.linear.x = linear_x;
	twist.angular.z = angular_z;
	return twist;
}

int main(void)
{
	int ret = mros_z_platform_network_connect();

	if (ret != 0) {
		return ret;
	}

	rclcpp::init(0, nullptr);
	if (!rclcpp::ok()) {
		return -1;
	}

	auto node = std::make_shared<rclcpp::Node>("mros_z_node");
	auto publisher = node->create_publisher<geometry_msgs::msg::Twist>("turtle1/cmd_vel", 10);

	if (!publisher) {
		RCLCPP_ERROR(node->get_logger(), "create_publisher failed");
		return -1;
	}

	ret = console_init();
	if (ret != 0) {
		RCLCPP_ERROR(node->get_logger(), "console_init failed: %d", ret);
		return -1;
	}

	auto logger = node->get_logger();
	double speed = 0.5;
	double turn = 1.0;
	int publish_count = 10;

	while (rclcpp::ok()) {
		if (publish_count < 10) {
			publish_count++;
		} else {
			publish_count = 0;
			RCLCPP_INFO(logger, "keymap to move around:");
			RCLCPP_INFO(logger, "------------------");
			RCLCPP_INFO(logger, "   u    i    o");
			RCLCPP_INFO(logger, "   j    k    l");
			RCLCPP_INFO(logger, "   m    ,    .");
			RCLCPP_INFO(logger, "------------------");
			RCLCPP_INFO(logger, "q/z : increase/decrease max speeds by 10 percent");
			RCLCPP_INFO(logger, "w/x : increase/decrease only linear speed by 10 percent");
			RCLCPP_INFO(logger, "e/c : increase/decrease only angular speed by 10 percent");
			RCLCPP_INFO(logger, "currently: speed %.4f / turn %.4f", speed, turn);
		}

		int c = console_getchar();
		double lin = 0.0;
		double ang = 0.0;

		switch (c) {
		case '\r':
		case '\n':
			publish_count--; /* 入力として数えない */
			continue;
		/* 速さを変える */
		case 'q': speed *= 1.1; turn *= 1.1; break;
		case 'z': speed *= 0.9; turn *= 0.9; break;
		case 'w': speed *= 1.1; break;
		case 'x': speed *= 0.9; break;
		case 'e': turn *= 1.1; break;
		case 'c': turn *= 0.9; break;
		/* 向きを決めて publish する */
		case 'u': lin = speed; ang = turn; break;
		case 'i': lin = speed; break;
		case 'o': lin = speed; ang = -turn; break;
		case 'j': ang = turn; break;
		case 'k': break;
		case 'l': ang = -turn; break;
		case 'm': lin = -speed; ang = -turn; break;
		case ',': lin = -speed; break;
		case '.': lin = -speed; ang = turn; break;
		default:
			RCLCPP_INFO(logger, "ERROR: wrong command");
			publish_count = 10;
			continue;
		}

		switch (c) {
		case 'q': case 'z': case 'w': case 'x': case 'e': case 'c':
			RCLCPP_INFO(logger, "currently: speed %.4f / turn %.4f", speed, turn);
			break;
		default:
			RCLCPP_INFO(logger, "publishing Twist msg by '%c' command", c);
			publisher->publish(make_twist(lin, ang));
			break;
		}
	}

	rclcpp::shutdown();
	return 0;
}
