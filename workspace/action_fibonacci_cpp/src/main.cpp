/*
 * action_fibonacci_cpp: example_interfaces/action/Fibonacci の Action Server (#17)
 *
 * 計算はタイマで 1 秒に 1 項ずつ進める（spin を止めない）。同時に受ける Goal は 1 つ。
 * Cancel は受け付けて、次のタイマ（1 秒以内）で CANCELED にする。
 *
 * orin 側:
 *   ros2 action send_goal /fibonacci example_interfaces/action/Fibonacci "{order: 5}" --feedback
 *   ros2 service call /fibonacci/_action/cancel_goal action_msgs/srv/CancelGoal "{}"   # すべて Cancel
 */
#include <chrono>
#include <functional>
#include <memory>

#include <zephyr/kernel.h>

#include "example_interfaces/action/fibonacci.hpp"
#include "rclcpp/rclcpp.hpp"
#include "rclcpp_action/rclcpp_action.hpp"

#include "net_helper.h"

using namespace std::chrono_literals;

class FibonacciServer : public rclcpp::Node {
public:
	using Fibonacci = example_interfaces::action::Fibonacci;
	using GoalHandle = rclcpp_action::ServerGoalHandle<Fibonacci>;

	FibonacciServer() : Node("mros_z_node")
	{
		server_ = rclcpp_action::create_server<Fibonacci>(
			this, "fibonacci",
			[this](const rclcpp_action::GoalUUID &,
			       std::shared_ptr<const Fibonacci::Goal> goal) {
				/* int32 に収まるのは order 46 まで */
				if (goal_handle_ || goal->order < 0 || goal->order > 46) {
					RCLCPP_INFO(get_logger(), "goal rejected");
					return rclcpp_action::GoalResponse::REJECT;
				}
				RCLCPP_INFO(get_logger(), "goal accepted: order %d",
					    static_cast<int>(goal->order));
				return rclcpp_action::GoalResponse::ACCEPT_AND_EXECUTE;
			},
			[this](const std::shared_ptr<GoalHandle>) {
				RCLCPP_INFO(get_logger(), "cancel accepted");
				return rclcpp_action::CancelResponse::ACCEPT;
			},
			[this](const std::shared_ptr<GoalHandle> goal_handle) {
				goal_handle_ = goal_handle;
				feedback_ = std::make_shared<Fibonacci::Feedback>();
				feedback_->sequence = {0, 1};
				next_ = 1;
			});
		timer_ = create_wall_timer(1s, std::bind(&FibonacciServer::step, this));
	}

	bool ok() const { return server_ != nullptr; }

private:
	void step()
	{
		if (!goal_handle_) {
			return;
		}

		auto &seq = feedback_->sequence;

		if (goal_handle_->is_canceling()) {
			auto result = std::make_shared<Fibonacci::Result>();

			/* 途中までの結果を返す */
			result->sequence = seq;
			goal_handle_->canceled(result);
			goal_handle_.reset();
			RCLCPP_INFO(get_logger(), "goal canceled");
			return;
		}

		if (next_ < goal_handle_->get_goal()->order) {
			seq.push_back(seq[next_] + seq[next_ - 1]);
			next_++;
			goal_handle_->publish_feedback(feedback_);
			return;
		}

		auto result = std::make_shared<Fibonacci::Result>();

		result->sequence = seq;
		goal_handle_->succeed(result);
		goal_handle_.reset();
		RCLCPP_INFO(get_logger(), "goal succeeded");
	}

	rclcpp_action::Server<Fibonacci>::SharedPtr server_;
	rclcpp::TimerBase::SharedPtr timer_;
	std::shared_ptr<GoalHandle> goal_handle_;
	std::shared_ptr<Fibonacci::Feedback> feedback_;
	int32_t next_ = 1;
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

	auto node = std::make_shared<FibonacciServer>();

	if (!node->ok()) {
		RCLCPP_ERROR(node->get_logger(), "create_server failed");
		return -1;
	}

	RCLCPP_INFO(node->get_logger(), "Fibonacci action server ready.");
	rclcpp::spin(node);
	rclcpp::shutdown();
	return 0;
}
