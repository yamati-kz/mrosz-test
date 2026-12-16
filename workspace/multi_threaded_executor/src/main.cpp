/*
 * multi_threaded_executor: MultiThreadedExecutor と CallbackGroup で、
 * 時間のかかるコールバックの間も、周期の短いタイマを動かし続ける。
 *
 *   /chatter に 100 ms ごとに publish（既定のグループ）
 *   2 秒ごとに、1 秒かかる処理をする（専用の MutuallyExclusive のグループ）
 *   /work を受信するたびに、1 秒かかる処理をして /done に結果を publish（Reentrant のグループ）
 *
 * 「1 秒かかる処理」は、センサの応答待ちのような、待っている処理（k_sleep）。
 * スレッドは時分割しないので、待たずに計算し続ける処理では、ほかのコールバックは進まない。
 *
 * orin 側（確認用）: python3 host/check_executor.py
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

class MultiThreadedSample : public rclcpp::Node {
public:
	MultiThreadedSample() : Node("mros_z_node")
	{
		slow_group_ = this->create_callback_group(rclcpp::CallbackGroupType::MutuallyExclusive);
		work_group_ = this->create_callback_group(rclcpp::CallbackGroupType::Reentrant);

		rclcpp::SubscriptionOptions options;

		options.callback_group = work_group_;
		publisher_ = this->create_publisher<std_msgs::msg::String>("chatter", 10);
		done_ = this->create_publisher<std_msgs::msg::String>("done", 10);
		subscription_ = this->create_subscription<std_msgs::msg::String>(
			"work", 10, std::bind(&MultiThreadedSample::work_callback, this, _1), options);
		fast_timer_ = this->create_wall_timer(
			100ms, std::bind(&MultiThreadedSample::fast_callback, this));
		slow_timer_ = this->create_wall_timer(
			2s, std::bind(&MultiThreadedSample::slow_callback, this), slow_group_);
	}

	bool ready() const { return publisher_ && done_ && subscription_; }

private:
	void fast_callback()
	{
		std_msgs::msg::String message;

		message.data = std::to_string(count_++);
		publisher_->publish(message);
	}

	void slow_callback()
	{
		slow_running_++;
		RCLCPP_INFO(this->get_logger(), "slow start (running: %d, chatter: %d)",
			    slow_running_, count_);
		k_sleep(K_SECONDS(1));
		RCLCPP_INFO(this->get_logger(), "slow end   (running: %d, chatter: %d)",
			    slow_running_, count_);
		slow_running_--;
	}

	void work_callback(const std_msgs::msg::String &msg)
	{
		const int running = ++work_running_;

		k_sleep(K_SECONDS(1));
		work_running_--;

		std_msgs::msg::String result;

		result.data = msg.data + " running=" + std::to_string(running);
		RCLCPP_INFO(this->get_logger(), "work '%s'", result.data.c_str());
		done_->publish(result);
	}

	rclcpp::CallbackGroup::SharedPtr slow_group_;
	rclcpp::CallbackGroup::SharedPtr work_group_;
	rclcpp::Publisher<std_msgs::msg::String>::SharedPtr publisher_;
	rclcpp::Publisher<std_msgs::msg::String>::SharedPtr done_;
	rclcpp::Subscription<std_msgs::msg::String>::SharedPtr subscription_;
	rclcpp::TimerBase::SharedPtr fast_timer_;
	rclcpp::TimerBase::SharedPtr slow_timer_;
	/* スレッドは時分割しないので、普通の変数でよい */
	int count_ = 0;
	int slow_running_ = 0;
	int work_running_ = 0;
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

	auto node = std::make_shared<MultiThreadedSample>();

	if (!node->ready()) {
		RCLCPP_ERROR(node->get_logger(), "create_publisher / create_subscription failed");
		return -1;
	}

#ifdef USE_SINGLE_THREADED
	rclcpp::executors::SingleThreadedExecutor executor;

	RCLCPP_INFO(node->get_logger(), "SingleThreadedExecutor");
#else
	rclcpp::executors::MultiThreadedExecutor executor;

	RCLCPP_INFO(node->get_logger(), "MultiThreadedExecutor: %u threads",
		    static_cast<unsigned int>(executor.get_number_of_threads()));
#endif
	executor.add_node(node);
	executor.spin();

	rclcpp::shutdown();
	return 0;
}
