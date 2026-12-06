/* pub_float32_cpp: std_msgs/msg/Float32 を /float32 に 1 秒周期で publish する（mros2-mbed の pub_float32 相当） */
#include <chrono>
#include <memory>

#include "rclcpp/rclcpp.hpp"
#include "std_msgs/msg/float32.hpp"

using namespace std::chrono_literals;

int main(void)
{
	rclcpp::init(0, nullptr);
	if (!rclcpp::ok()) {
		return -1;
	}

	auto node = std::make_shared<rclcpp::Node>("mros_z_node");
	auto publisher = node->create_publisher<std_msgs::msg::Float32>("float32", 10);

	if (!publisher) {
		RCLCPP_ERROR(node->get_logger(), "create_publisher failed");
		return -1;
	}

	float value = 0.0f;
	auto timer = node->create_wall_timer(1s, [&]() {
		std_msgs::msg::Float32 msg;

		msg.data = value;
		value += 0.5f;
		RCLCPP_INFO(node->get_logger(), "Publishing: %.2f", (double)msg.data);
		publisher->publish(msg);
	});

	rclcpp::spin(node);
	rclcpp::shutdown();
	return 0;
}
