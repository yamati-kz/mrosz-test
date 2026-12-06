/* pub_string_cpp: rclcpp 互換 API で std_msgs/msg/String を /chatter に 1 秒周期で publish する (#13 B) */
#include <memory>
#include <string>

#include <zephyr/kernel.h>

#include "rclcpp/rclcpp.hpp"
#include "std_msgs/msg/string.hpp"

#include "net_helper.h"

int main(void)
{
	int ret = net_helper_wait_ipv4(K_SECONDS(60));

	if (ret != 0) {
		return ret;
	}

	rclcpp::init(0, nullptr);
	if (!rclcpp::ok()) {
		return -1;
	}

	auto node = std::make_shared<rclcpp::Node>("mros_z_node");
	auto publisher = node->create_publisher<std_msgs::msg::String>("chatter", 10);

	if (!publisher) {
		RCLCPP_ERROR(node->get_logger(), "create_publisher failed");
		return -1;
	}

	int count = 0;

	while (rclcpp::ok()) {
		auto message = std_msgs::msg::String();

		message.data = "Hello mros-z (C++): " + std::to_string(count++);
		RCLCPP_INFO(node->get_logger(), "Publishing: '%s'", message.data.c_str());
		publisher->publish(message);
		k_sleep(K_SECONDS(1));
	}

	rclcpp::shutdown();
	return 0;
}
