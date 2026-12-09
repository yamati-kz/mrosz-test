/*
 * echoback_string: mros2-mbed / mros2-esp32 の echoback_string と同じ動作
 *   - /to_linux へ std_msgs/msg/String を 1 秒周期で publish する
 *   - /to_stm を subscribe して、受信した内容を表示する
 * ROS 2 側で /to_linux を /to_stm へ折り返す（echoreply）と、往復を確認できる。
 */
#include <chrono>
#include <functional>
#include <memory>
#include <string>

#include <zephyr/kernel.h>

#include "rclcpp/rclcpp.hpp"
#include "std_msgs/msg/string.hpp"

#include "mros_z-platform.h"

using namespace std::chrono_literals;
using std::placeholders::_1;

class EchoBack : public rclcpp::Node {
public:
	EchoBack() : Node("mros_z_node")
	{
		publisher_ = this->create_publisher<std_msgs::msg::String>("to_linux", 10);
		subscription_ = this->create_subscription<std_msgs::msg::String>(
			"to_stm", 10, std::bind(&EchoBack::on_reply, this, _1));
		timer_ = this->create_wall_timer(1000ms, std::bind(&EchoBack::on_timer, this));
	}

	bool ready() const { return publisher_ != nullptr && subscription_ != nullptr; }

private:
	void on_timer()
	{
		auto message = std_msgs::msg::String();

		message.data = "Hello from mros-z onto STM32: " + std::to_string(count_++);
		RCLCPP_INFO(this->get_logger(), "publishing msg: '%s'", message.data.c_str());
		publisher_->publish(message);
	}

	void on_reply(const std_msgs::msg::String &msg) const
	{
		RCLCPP_INFO(this->get_logger(), "subscribed msg: '%s'", msg.data.c_str());
	}

	rclcpp::Publisher<std_msgs::msg::String>::SharedPtr publisher_;
	rclcpp::Subscription<std_msgs::msg::String>::SharedPtr subscription_;
	rclcpp::TimerBase::SharedPtr timer_;
	int count_ = 0;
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

	auto node = std::make_shared<EchoBack>();

	if (!node->ready()) {
		RCLCPP_ERROR(node->get_logger(), "create_publisher / create_subscription failed");
		return -1;
	}

	rclcpp::spin(node);
	rclcpp::shutdown();
	return 0;
}
