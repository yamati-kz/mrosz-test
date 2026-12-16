/*
 * echoreply_string: mros2-mbed / mros2-esp32 の echoreply_string と同じ動作
 *   - /to_stm の std_msgs/msg/String を subscribe する
 *   - 受信した内容を、そのまま /to_linux へ publish して返す
 */
#include <functional>
#include <memory>

#include <zephyr/kernel.h>

#include "rclcpp/rclcpp.hpp"
#include "std_msgs/msg/string.hpp"

#include "mros_z-platform.h"

using std::placeholders::_1;

class EchoReply : public rclcpp::Node {
public:
	EchoReply() : Node("mros_z_node")
	{
		publisher_ = this->create_publisher<std_msgs::msg::String>("to_linux", 10);
		subscription_ = this->create_subscription<std_msgs::msg::String>(
			"to_stm", 10, std::bind(&EchoReply::on_message, this, _1));
	}

	bool ready() const { return publisher_ != nullptr && subscription_ != nullptr; }

private:
	void on_message(const std_msgs::msg::String &msg) const
	{
		RCLCPP_INFO(this->get_logger(), "subscribed msg: '%s'", msg.data.c_str());
		RCLCPP_INFO(this->get_logger(), "publishing msg: '%s'", msg.data.c_str());
		publisher_->publish(msg);
	}

	rclcpp::Publisher<std_msgs::msg::String>::SharedPtr publisher_;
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

	auto node = std::make_shared<EchoReply>();

	if (!node->ready()) {
		RCLCPP_ERROR(node->get_logger(), "create_publisher / create_subscription failed");
		return -1;
	}

	rclcpp::spin(node);
	rclcpp::shutdown();
	return 0;
}
