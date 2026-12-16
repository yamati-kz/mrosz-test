/*
 * qos: Topic の QoS（reliability、durability、depth）を指定する
 *
 *   /latched     起動時に 5 回だけ publish（transient_local、depth 3）。後から参加しても、最後の 3 つが届く
 *   /sensor      100 ms ごとに publish（SensorDataQoS = best_effort、depth 5）
 *   /config      受信（transient_local、depth 1）。先に publish された最後の 1 つも受け取る
 *
 * orin 側:
 *   ros2 topic info -v /latched
 *   ros2 topic echo /latched --qos-durability transient_local --qos-depth 3
 *   ros2 topic echo /sensor --qos-profile sensor_data
 *   ros2 topic pub /config std_msgs/msg/String "{data: v1}" --qos-durability transient_local
 */
#include <chrono>
#include <memory>
#include <string>

#include <zephyr/kernel.h>

#include "rclcpp/rclcpp.hpp"
#include "std_msgs/msg/string.hpp"

#include "mros_z-platform.h"

using namespace std::chrono_literals;
using std_msgs::msg::String;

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
	auto latched = node->create_publisher<String>(
		"latched", rclcpp::QoS(rclcpp::KeepLast(3)).transient_local());
	auto sensor = node->create_publisher<String>("sensor", rclcpp::SensorDataQoS());
	auto config = node->create_subscription<String>(
		"config", rclcpp::QoS(1).transient_local(), [node](const String &msg) {
			RCLCPP_INFO(node->get_logger(), "config: '%s'", msg.data.c_str());
		});

	if (!latched || !sensor || !config) {
		RCLCPP_ERROR(node->get_logger(), "create_publisher / create_subscription failed");
		return -1;
	}

	String message;

	for (int i = 1; i <= 5; i++) {
		message.data = "latched " + std::to_string(i);
		latched->publish(message);
	}
	RCLCPP_INFO(node->get_logger(), "published /latched 5 times");

	int count = 0;
	auto timer = node->create_wall_timer(100ms, [&] {
		String m;

		m.data = std::to_string(count++);
		sensor->publish(m);
		if (count % 50 == 0) {
			RCLCPP_INFO(node->get_logger(), "sensor: %d", count);
		}
	});

	rclcpp::spin(node);
	rclcpp::shutdown();
	return 0;
}
