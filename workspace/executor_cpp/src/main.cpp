/*
 * executor_cpp: SingleThreadedExecutor で、タイマ・Publisher・Subscription を 1 つのスレッドで動かす (#16)
 * ROS 2 の examples の executors と同じ書き方（executor.add_node → executor.spin）。
 *
 *   /chatter に 1 秒ごとに String を publish（タイマ）
 *   /reply を受信したら表示（Subscription）
 *
 * orin 側:
 *   ros2 topic echo /chatter std_msgs/msg/String
 *   ros2 topic pub /reply std_msgs/msg/String "{data: hello}"
 */
#include <chrono>
#include <functional>
#include <memory>
#include <string>

#include <zephyr/kernel.h>

#include "rclcpp/rclcpp.hpp"
#include "std_msgs/msg/string.hpp"

#include "net_helper.h"

using namespace std::chrono_literals;
using std::placeholders::_1;

class ExecutorSample : public rclcpp::Node {
public:
	ExecutorSample() : Node("mros_z_node")
	{
		publisher_ = this->create_publisher<std_msgs::msg::String>("chatter", 10);
		subscription_ = this->create_subscription<std_msgs::msg::String>(
			"reply", 10, std::bind(&ExecutorSample::reply_callback, this, _1));
		timer_ = this->create_wall_timer(1s, std::bind(&ExecutorSample::timer_callback, this));
	}

	bool ready() const { return publisher_ && subscription_; }

private:
	void timer_callback()
	{
		std_msgs::msg::String message;

		message.data = "Hello from executor: " + std::to_string(count_++);
		RCLCPP_INFO(this->get_logger(), "Publishing: '%s'", message.data.c_str());
		publisher_->publish(message);
	}

	void reply_callback(const std_msgs::msg::String &msg) const
	{
		RCLCPP_INFO(this->get_logger(), "I heard: '%s'", msg.data.c_str());
	}

	rclcpp::Publisher<std_msgs::msg::String>::SharedPtr publisher_;
	rclcpp::Subscription<std_msgs::msg::String>::SharedPtr subscription_;
	rclcpp::TimerBase::SharedPtr timer_;
	int count_ = 0;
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

	auto node = std::make_shared<ExecutorSample>();

	if (!node->ready()) {
		RCLCPP_ERROR(node->get_logger(), "create_publisher / create_subscription failed");
		return -1;
	}

	rclcpp::executors::SingleThreadedExecutor executor;

	executor.add_node(node);
	executor.spin();

	rclcpp::shutdown();
	return 0;
}
