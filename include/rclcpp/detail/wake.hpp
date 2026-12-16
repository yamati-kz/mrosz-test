/*
 * spin の待ち合わせ (#13 C)
 * zenoh の受信スレッドが受信キューに積んだら give し、spin 側が take して起きる。
 * MultiThreadedExecutor では、積まれた数だけスレッドを起こす。1 つのスレッドで回すときは、
 * 全部取り出すので、起きたあとに残りを捨てる（Executor::wait_and_execute）。
 */
#ifndef RCLCPP_DETAIL_WAKE_HPP_
#define RCLCPP_DETAIL_WAKE_HPP_

#include <zephyr/kernel.h>

namespace rclcpp {
namespace detail {

inline struct k_sem &wake_sem()
{
	static struct k_sem sem;
	static const bool initialized = [] {
		k_sem_init(&sem, 0, 8); /* 上限は、MultiThreadedExecutor のスレッドの数より少なくしない */
		return true;
	}();

	(void)initialized;
	return sem;
}

} // namespace detail
} // namespace rclcpp

#endif /* RCLCPP_DETAIL_WAKE_HPP_ */
