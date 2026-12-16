/*
 * echoreply_wstring: wstring（UTF-16 の文字列）の送受信
 *   - /to_stm の example_interfaces/msg/WString を subscribe する
 *   - 末尾に「（mROS Z）」を足して、/to_linux へ publish して返す
 * コンソールは ASCII なので、文字は UTF-16 の 16 進で表示する。
 */
#include <cstdio>
#include <memory>
#include <string>

#include <zephyr/kernel.h>

#include "example_interfaces/msg/w_string.hpp"
#include "rclcpp/rclcpp.hpp"

#include "mros_z-platform.h"

using example_interfaces::msg::WString;

static std::string to_hex(const std::u16string &s)
{
	std::string out;
	char buf[8];

	for (char16_t c : s) {
		std::snprintf(buf, sizeof(buf), " %04x", static_cast<unsigned int>(c));
		out += buf;
	}
	return out;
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
	auto publisher = node->create_publisher<WString>("to_linux", 10);
	auto subscription = node->create_subscription<WString>(
		"to_stm", 10, [node, publisher](const WString &msg) {
			RCLCPP_INFO(node->get_logger(), "subscribed wstring (%u):%s",
				    static_cast<unsigned int>(msg.data.size()),
				    to_hex(msg.data).c_str());

			WString reply;

			reply.data = msg.data + u"（mROS Z）";
			publisher->publish(reply);
		});

	if (!publisher || !subscription) {
		RCLCPP_ERROR(node->get_logger(), "create_publisher / create_subscription failed");
		return -1;
	}

	RCLCPP_INFO(node->get_logger(), "ready to echo wstring");
	rclcpp::spin(node);
	rclcpp::shutdown();
	return 0;
}
