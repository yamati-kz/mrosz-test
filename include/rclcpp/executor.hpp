/*
 * rclcpp 互換: Executor (#16)
 *
 * ノードを登録して、受信（Subscription）、Service の Request、タイマのコールバックを
 * 実行する。ROS 2 の Executor と同じ使い方（MultiThreadedExecutor は
 * rclcpp/executors/multi_threaded_executor.hpp を参照）。
 *
 *   rclcpp::executors::SingleThreadedExecutor executor;
 *   executor.add_node(node);
 *   executor.spin();
 */
#ifndef RCLCPP_EXECUTOR_HPP_
#define RCLCPP_EXECUTOR_HPP_

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include <zephyr/kernel.h>

#include "rclcpp/detail/context.hpp"
#include "rclcpp/detail/wake.hpp"
#include "rclcpp/node.hpp"

namespace rclcpp {

/* rclcpp::ExecutorOptions との互換のために置く（今は設定項目なし） */
struct ExecutorOptions {};

class Executor {
public:
	Executor(const Executor &) = delete;
	Executor &operator=(const Executor &) = delete;
	virtual ~Executor() = default;

	/* すでに登録済みのノードを渡しても、2 重には登録しない */
	void add_node(const std::shared_ptr<Node> &node)
	{
		if (node && std::find(nodes_.begin(), nodes_.end(), node) == nodes_.end()) {
			nodes_.push_back(node);
		}
	}

	void remove_node(const std::shared_ptr<Node> &node)
	{
		nodes_.erase(std::remove(nodes_.begin(), nodes_.end(), node), nodes_.end());
	}

	/* rclcpp::shutdown() か cancel() が呼ばれるまで、コールバックを実行し続ける */
	virtual void spin()
	{
		begin_spin();
		while (detail::ok_flag() && !cancelled_) {
			wait_and_execute(kSliceMs, true);
		}
	}

	/* 溜まっているコールバックを実行して、待たずに戻る */
	void spin_some() { execute_pending(); }

	/*
	 * 受信かタイマの期限を、最長 timeout だけ待って、溜まっているコールバックを実行して戻る。
	 * timeout が負（既定）なら、仕事が来るまで待つ。0 なら、待たずに 1 回実行する。
	 */
	void spin_once(std::chrono::nanoseconds timeout = std::chrono::nanoseconds(-1))
	{
		cancelled_ = false;

		const bool infinite = timeout.count() < 0;
		int64_t remaining =
			infinite ? 0
				 : std::chrono::duration_cast<std::chrono::milliseconds>(timeout)
					   .count();

		while (detail::ok_flag() && !cancelled_) {
			const int64_t slice = infinite ? kSliceMs : std::min(remaining, kSliceMs);

			if (wait_and_execute(slice, true)) {
				return;
			}
			if (!infinite) {
				remaining -= slice;
				if (remaining <= 0) {
					return;
				}
			}
		}
	}

	/* spin() / spin_once() を、別のスレッドやコールバックの中から止める */
	void cancel()
	{
		cancelled_ = true;
		k_sem_give(&detail::wake_sem());
	}

protected:
	explicit Executor(const ExecutorOptions &options = ExecutorOptions()) { (void)options; }

	void begin_spin() { cancelled_ = false; }

	/* MultiThreadedExecutor の各スレッドの本体。begin_spin() のあとに呼ぶ */
	void spin_loop()
	{
		while (detail::ok_flag() && !cancelled_) {
			wait_and_execute(kSliceMs, false);
		}
	}

private:
	/* spin が cancel / shutdown を確認する間隔 */
	static constexpr int64_t kSliceMs = 100;
	/* タイマがないときの「次の期限までの ms」 */
	static constexpr int64_t kNoTimer = INT32_MAX;

	void execute_pending()
	{
		/* コールバックの中で add_node / remove_node されても壊れないように、添字で回す */
		for (std::size_t i = 0; i < nodes_.size(); i++) {
			auto node = nodes_[i];

			node->execute_pending();
		}
	}

	/*
	 * 最長 max_ms まで、受信かタイマの期限を待って、溜まっている仕事を 1 回実行する。
	 * 仕事の知らせ（受信、またはタイマの期限）で起きたなら true、時間切れなら false。
	 * alone は、このスレッドだけで回しているとき true（溜まった知らせを、1 回にまとめる）。
	 */
	bool wait_and_execute(int64_t max_ms, bool alone)
	{
		int64_t next_timer = kNoTimer;

		for (std::size_t i = 0; i < nodes_.size(); i++) {
			auto node = nodes_[i];

			next_timer = std::min(next_timer, node->wait_time_ms(kNoTimer));
		}

		const int64_t wait = std::min(max_ms, next_timer);
		const bool woke = k_sem_take(&detail::wake_sem(), K_MSEC(wait)) == 0;

		while (alone && k_sem_take(&detail::wake_sem(), K_MSEC(0)) == 0) {
		}
		execute_pending();
		return woke || next_timer <= max_ms;
	}

	std::vector<std::shared_ptr<Node>> nodes_;
	std::atomic<bool> cancelled_{false};
};

} // namespace rclcpp

#endif /* RCLCPP_EXECUTOR_HPP_ */
