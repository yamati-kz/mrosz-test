/* pub_twist_cpp: geometry_msgs/msg/Twist を /cmd_vel に 1 秒周期で publish する（mros2-mbed の pub_twist 相当） */
#include <chrono>
#include <memory>

#include "rclcpp/rclcpp.hpp"
#include "geometry_msgs/msg/twist.hpp"

using namespace std::chrono_literals;

int main(void)
{
	rclcpp::init(0, nullptr);
	if (!rclcpp::ok()) {
		return -1;
	}

	auto node = std::make_shared<rclcpp::Node>("mros_z_node");
	auto publisher = node->create_publisher<geometry_msgs::msg::Twist>("cmd_vel", 10);

	if (!publisher) {
		RCLCPP_ERROR(node->get_logger(), "create_publisher failed");
		return -1;
	}

	int count = 0;
	auto timer = node->create_wall_timer(1s, [&]() {
		geometry_msgs::msg::Twist msg;

		msg.linear.x = 0.1 * (count % 5);
		msg.angular.z = (count % 2) ? 0.5 : -0.5;
		count++;
		RCLCPP_INFO(node->get_logger(), "Publishing: linear.x=%.2f angular.z=%.2f",
			    msg.linear.x, msg.angular.z);
		publisher->publish(msg);
	});

	rclcpp::spin(node);
	rclcpp::shutdown();
	return 0;
}
