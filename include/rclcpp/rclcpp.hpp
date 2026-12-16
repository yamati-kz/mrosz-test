/* rclcpp 互換: 入口のヘッダ (#13 B) */
#ifndef RCLCPP_RCLCPP_HPP_
#define RCLCPP_RCLCPP_HPP_

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <memory>

#include <zephyr/kernel.h>

#include <mros_z/mros_z.h>

#include "rclcpp/callback_group.hpp"
#include "rclcpp/client.hpp"
#include "rclcpp/detail/context.hpp"
#include "rclcpp/executors.hpp"
#include "rclcpp/logging.hpp"
#include "rclcpp/node.hpp"
#include "rclcpp/parameter.hpp"
#include "rclcpp/publisher.hpp"
#include "rclcpp/qos.hpp"
#include "rclcpp/rate.hpp"
#include "rclcpp/service.hpp"
#include "rclcpp/subscription.hpp"
#include "rclcpp/timer.hpp"

namespace rclcpp {

/*
 * Zenoh セッションを開く。IPv4 アドレスが付いたあとに呼ぶこと
 * （サンプルでは mros_z_platform_network_connect の後）。引数は今は使わない。
 */
inline void init(int argc, char const *const argv[])
{
	(void)argc;
	(void)argv;
	if (detail::ok_flag()) {
		return;
	}
	int ret = mros_z_init(nullptr);

	if (ret != 0) {
		printk("[ERROR] [mros_z]: mros_z_init failed: %d\n", ret);
		return;
	}
	detail::ok_flag() = true;
}

inline bool ok() { return detail::ok_flag(); }

inline void shutdown()
{
	if (detail::ok_flag()) {
		mros_z_fini();
		detail::ok_flag() = false;
	}
}

/* 溜まっているコールバックを呼んで、すぐ戻る */
inline void spin_some(const std::shared_ptr<Node> &node)
{
	node->execute_pending();
}

/* shutdown されるまで、受信したメッセージのコールバックを呼び続ける（SingleThreadedExecutor と同じ） */
inline void spin(const std::shared_ptr<Node> &node)
{
	executors::SingleThreadedExecutor executor;

	executor.add_node(node);
	executor.spin();
}

enum class FutureReturnCode { SUCCESS, INTERRUPTED, TIMEOUT };

/*
 * future（Client の async_send_request の戻り値）が完了するまで spin する。
 * timeout が負（既定）なら、結果が出るまで待つ。Response がないまま終わったときは TIMEOUT。
 * コールバックの中からは呼ばないこと。
 */
template <typename FutureT, typename RepT = int64_t, typename PeriodT = std::milli>
FutureReturnCode spin_until_future_complete(
	const std::shared_ptr<Node> &node, const FutureT &future,
	std::chrono::duration<RepT, PeriodT> timeout = std::chrono::duration<RepT, PeriodT>(-1))
{
	executors::SingleThreadedExecutor executor;
	const bool infinite = timeout.count() < 0;
	int64_t remaining =
		std::chrono::duration_cast<std::chrono::milliseconds>(timeout).count();

	executor.add_node(node);
	while (detail::ok_flag()) {
		if (future.is_ready()) {
			return FutureReturnCode::SUCCESS;
		}
		if (future.failed() || (!infinite && remaining <= 0)) {
			return FutureReturnCode::TIMEOUT;
		}

		const int64_t start = k_uptime_get();

		executor.spin_once(std::chrono::milliseconds(
			infinite ? 100 : std::min<int64_t>(remaining, 100)));
		remaining -= std::max<int64_t>(k_uptime_get() - start, 1);
	}
	return FutureReturnCode::INTERRUPTED;
}

} // namespace rclcpp

#endif /* RCLCPP_RCLCPP_HPP_ */
