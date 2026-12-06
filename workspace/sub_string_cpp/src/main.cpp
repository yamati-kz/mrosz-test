/*
 * sub_string_cpp: rclcpp 互換 API で /chatter の std_msgs/msg/String を受信する (#13 C)
 * ROS 2 の minimal_subscriber（メンバ関数 + std::bind）と同じ書き方。
 */
#include <functional>
#include <memory>

#include <zephyr/kernel.h>

#include "rclcpp/rclcpp.hpp"
#include "std_msgs/msg/string.hpp"

#include "net_helper.h"

using std::placeholders::_1;

class MinimalSubscriber : public rclcpp::Node {
public:
	MinimalSubscriber() : Node("mros_z_node")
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
	int ret = net_helper_wait_ipv4(K_SECONDS(60));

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
