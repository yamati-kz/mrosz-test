/*
 * rclcpp 互換: SingleThreadedExecutor (#16)
 * すべてのコールバックを、spin を呼んだ 1 つのスレッドで、順に実行する。
 */
#ifndef RCLCPP_EXECUTORS_SINGLE_THREADED_EXECUTOR_HPP_
#define RCLCPP_EXECUTORS_SINGLE_THREADED_EXECUTOR_HPP_

#include "rclcpp/executor.hpp"

namespace rclcpp {
namespace executors {

class SingleThreadedExecutor : public Executor {
public:
	explicit SingleThreadedExecutor(const ExecutorOptions &options = ExecutorOptions())
		: Executor(options)
	{
	}
};

} // namespace executors
} // namespace rclcpp

#endif /* RCLCPP_EXECUTORS_SINGLE_THREADED_EXECUTOR_HPP_ */
