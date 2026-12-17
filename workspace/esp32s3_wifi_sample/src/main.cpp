/*
 * esp32s3_wifi_sample: ESP32-S3 を Wi-Fi で接続し、/chatter の std_msgs/msg/String を受信する。
 * NUCLEO-H743ZI2 の pub_string を、同じ Zenoh ルータ経由で受けることを想定している。
 * Wi-Fi への接続は mros_z_platform_network_connect() の中で行う（CONFIG_MROS_Z_WIFI）。
 */
#include <functional>
#include <memory>

#include <zephyr/kernel.h>

#include "rclcpp/rclcpp.hpp"
#include "std_msgs/msg/string.hpp"

#include "mros_z-platform.h"

using std::placeholders::_1;

class MinimalSubscriber : public rclcpp::Node {
public:
	MinimalSubscriber() : Node("esp32s3_node")
	{
		subscription_ = this->create_subscription<std_msgs::msg::String>(
			"chatter", 10, std::bind(&MinimalSubscriber::topic_callback, this, _1));
	}

	bool ready() const { return subscription_ != nullptr; }

private:
	void topic_callback(const std_msgs::msg::String &msg) const
	{
		RCLCPP_INFO(this->get_logger(), "I heard: '%s'", msg.data.c_str());
	}

	rclcpp::Subscription<std_msgs::msg::String>::SharedPtr subscription_;
};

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

	auto node = std::make_shared<MinimalSubscriber>();

	if (!node->ready()) {
		RCLCPP_ERROR(node->get_logger(), "create_subscription failed");
		return -1;
	}

	rclcpp::spin(node);
	rclcpp::shutdown();
	return 0;
}
