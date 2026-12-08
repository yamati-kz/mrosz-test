/*
 * action_client_fibonacci_cpp: example_interfaces/action/Fibonacci の Action Server を呼び出す (#29)
 *
 * 次の 2 つを交互に繰り返し、合否の回数を表示する。
 *   1. 最後まで実行して SUCCEEDED を受け取る（order 15 は約 14 秒。10 秒を超える Goal の確認）
 *   2. 約 3 秒後に Cancel して CANCELED を受け取る
 *
 * orin 側: ros2 run examples_rclcpp_minimal_action_server action_server_member_functions
 */
#include <chrono>
#include <memory>

#include <zephyr/kernel.h>

#include "example_interfaces/action/fibonacci.hpp"
#include "rclcpp/rclcpp.hpp"
#include "rclcpp_action/rclcpp_action.hpp"

#include "net_helper.h"

using namespace std::chrono_literals;
using Fibonacci = example_interfaces::action::Fibonacci;
using Client = rclcpp_action::Client<Fibonacci>;
using GoalHandle = rclcpp_action::ClientGoalHandle<Fibonacci>;

static constexpr int32_t kOrder = 15;

/* 期待どおりの結果なら true */
static bool run_goal(const std::shared_ptr<rclcpp::Node> &node, const Client::SharedPtr &client,
		     bool cancel)
{
	/* 失敗で先に戻った後に feedback が届くことがあるので、コールバックと共有して持つ */
	auto feedbacks = std::make_shared<int>(0);
	Client::SendGoalOptions options;

	options.feedback_callback = [feedbacks](GoalHandle::SharedPtr,
					const std::shared_ptr<const Fibonacci::Feedback> feedback) {
		(*feedbacks)++;
		if (!feedback->sequence.empty()) {
			printk("[INFO] [mros_z_node]: feedback: %d terms, last %d\n",
			       static_cast<int>(feedback->sequence.size()),
			       static_cast<int>(feedback->sequence.back()));
		}
	};

	Fibonacci::Goal goal;

	goal.order = kOrder;
	printk("[INFO] [mros_z_node]: send_goal: order %d%s\n", static_cast<int>(kOrder),
	       cancel ? " (will cancel)" : "");

	auto sent = client->async_send_goal(goal, options);

	if (rclcpp::spin_until_future_complete(node, sent, 15s) !=
		    rclcpp::FutureReturnCode::SUCCESS ||
	    !sent.get()) {
		printk("[ERROR] [mros_z_node]: goal was not accepted\n");
		return false;
	}

	auto handle = sent.get();
	auto result = client->async_get_result(handle);

	if (cancel) {
		rclcpp::spin_until_future_complete(node, result, 3s);

		auto canceling = client->async_cancel_goal(handle);

		if (rclcpp::spin_until_future_complete(node, canceling, 15s) !=
			    rclcpp::FutureReturnCode::SUCCESS ||
		    canceling.get()->goals_canceling.empty()) {
			printk("[ERROR] [mros_z_node]: cancel was not accepted\n");
			return false;
		}
		printk("[INFO] [mros_z_node]: cancel accepted\n");
	}

	if (rclcpp::spin_until_future_complete(node, result, 60s) !=
	    rclcpp::FutureReturnCode::SUCCESS) {
		printk("[ERROR] [mros_z_node]: no result\n");
		return false;
	}

	const auto wrapped = result.get();
	const auto expected = cancel ? rclcpp_action::ResultCode::CANCELED
				     : rclcpp_action::ResultCode::SUCCEEDED;
	const int terms = static_cast<int>(wrapped->result->sequence.size());

	printk("[INFO] [mros_z_node]: result: code %d, %d terms, %d feedbacks\n",
	       static_cast<int>(wrapped->code), terms, *feedbacks);
	return wrapped->code == expected && *feedbacks > 0 && (cancel || terms == kOrder + 1);
}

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

	std::shared_ptr<rclcpp::Node> node = rclcpp::Node::make_shared("mros_z_node");
	auto client = rclcpp_action::create_client<Fibonacci>(node, "fibonacci");

	if (!client) {
		RCLCPP_ERROR(node->get_logger(), "create_client failed");
		return -1;
	}

	bool cancel = false;
	int passed = 0;
	int failed = 0;

	while (rclcpp::ok()) {
		while (rclcpp::ok() && !client->wait_for_action_server(1s)) {
			RCLCPP_INFO(node->get_logger(), "action server not available, waiting...");
		}

		if (run_goal(node, client, cancel)) {
			passed++;
		} else {
			failed++;
		}
		printk("[INFO] [mros_z_node]: passed %d, failed %d\n", passed, failed);
		cancel = !cancel;
		k_sleep(K_SECONDS(2));
	}

	rclcpp::shutdown();
	return 0;
}
