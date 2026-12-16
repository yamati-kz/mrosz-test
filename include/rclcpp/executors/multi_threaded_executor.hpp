/*
 * rclcpp 互換: MultiThreadedExecutor
 *
 * spin を呼んだスレッドと、固定のワーカースレッド（CONFIG_MROS_Z_THREADS）で、コールバックを実行する。
 * どれを同時に動かしてよいかは、CallbackGroup で決まる。何も指定しなければ、ノードの既定のグループ
 * （MutuallyExclusive）に入るので、同じノードのコールバックは同時には動かない（ROS 2 と同じ）。
 *
 *   rclcpp::executors::MultiThreadedExecutor executor;
 *   executor.add_node(node);
 *   executor.spin();
 *
 * ROS 2 との違い: スレッドはどれも同じ優先度で、時分割しない（src/mros_z_thread.c を参照）。
 * ほかのコールバックが進むのは、sleep や待ち合わせで止まっている間だけで、計算の途中では切り替わらない。
 */
#ifndef RCLCPP_EXECUTORS_MULTI_THREADED_EXECUTOR_HPP_
#define RCLCPP_EXECUTORS_MULTI_THREADED_EXECUTOR_HPP_

#include <chrono>
#include <cstddef>

#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

#include <mros_z/mros_z.h>

#include "rclcpp/executor.hpp"

namespace rclcpp {
namespace executors {

#ifdef CONFIG_MROS_Z_THREADS

class MultiThreadedExecutor : public Executor {
public:
	/*
	 * number_of_threads は、spin を呼んだスレッドも含む数。0（既定）なら、使える最大
	 * （CONFIG_MROS_Z_MAX_THREADS + 1）。それより多い指定は、最大に減らす。
	 * yield_before_execute と timeout は、rclcpp との互換のためだけにある（使わない）。
	 */
	explicit MultiThreadedExecutor(const ExecutorOptions &options = ExecutorOptions(),
				       std::size_t number_of_threads = 0,
				       bool yield_before_execute = false,
				       std::chrono::nanoseconds timeout = std::chrono::nanoseconds(-1))
		: Executor(options), threads_(number_of_threads == 0 ? kMaxThreads : number_of_threads)
	{
		(void)yield_before_execute;
		(void)timeout;
		if (threads_ > kMaxThreads) {
			printk("[WARN] [mros_z]: MultiThreadedExecutor uses %u threads "
			       "(CONFIG_MROS_Z_MAX_THREADS + 1)\n",
			       static_cast<unsigned int>(kMaxThreads));
			threads_ = kMaxThreads;
		}
		k_sem_init(&finished_, 0, kMaxThreads);
	}

	std::size_t get_number_of_threads() const { return threads_; }

	/* rclcpp::shutdown() か cancel() まで実行し続ける。すべてのワーカーが終わってから戻る */
	void spin() override
	{
		std::size_t started = 0;

		begin_spin();
		for (std::size_t i = 1; i < threads_; i++) {
			if (mros_z_thread_submit(&run_worker, this) != 0) {
				printk("[WARN] [mros_z]: unable to start an executor thread\n");
				break;
			}
			started++;
		}
		spin_loop();
		for (std::size_t i = 0; i < started; i++) {
			k_sem_take(&finished_, K_FOREVER);
		}
	}

private:
	static constexpr std::size_t kMaxThreads = CONFIG_MROS_Z_MAX_THREADS + 1;

	static void run_worker(void *arg)
	{
		auto *self = static_cast<MultiThreadedExecutor *>(arg);

		self->spin_loop();
		k_sem_give(&self->finished_);
	}

	std::size_t threads_;
	struct k_sem finished_;
};

#else

class MultiThreadedExecutor : public Executor {
public:
	template <typename... Args>
	explicit MultiThreadedExecutor(Args &&...)
	{
		static_assert(sizeof...(Args) > 1000 /* 常に偽 */,
			      "mros-z: MultiThreadedExecutor には、prj.conf に CONFIG_MROS_Z_THREADS=y と "
			      "CONFIG_TIMESLICING=n が必要です");
	}
};

#endif /* CONFIG_MROS_Z_THREADS */

} // namespace executors
} // namespace rclcpp

#endif /* RCLCPP_EXECUTORS_MULTI_THREADED_EXECUTOR_HPP_ */
