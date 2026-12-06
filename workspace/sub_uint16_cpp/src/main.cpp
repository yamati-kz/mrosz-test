/* sub_uint16_cpp: std_msgs/msg/UInt16 を /uint16 から受信する（mros2-mbed の sub_uint16 相当） */
#include <memory>

#include "rclcpp/rclcpp.hpp"
#include "std_msgs/msg/u_int16.hpp"

int main(void)
{
	rclcpp::init(0, nullptr);
	if (!rclcpp::ok()) {
		return -1;
	}

	auto node = std::make_shared<rclcpp::Node>("mros_z_node");
	auto subscription = node->create_subscription<std_msgs::msg::UInt16>(
		"uint16", 10, [&](const std_msgs::msg::UInt16 &msg) {
			RCLCPP_INFO(node->get_logger(), "I heard: %u", (unsigned)msg.data);
		});

	if (!subscription) {
		RCLCPP_ERROR(node->get_logger(), "create_subscription failed");
		return -1;
	}

	rclcpp::spin(node);
	rclcpp::shutdown();
	return 0;
}
