/* rclcpp 互換: 入口のヘッダ (#13 B) */
#ifndef RCLCPP_RCLCPP_HPP_
#define RCLCPP_RCLCPP_HPP_

#include <memory>

#include <zephyr/kernel.h>

#include <mros_z/mros_z.h>

#include "rclcpp/logging.hpp"
#include "rclcpp/node.hpp"
#include "rclcpp/publisher.hpp"
#include "rclcpp/qos.hpp"
#include "rclcpp/service.hpp"
#include "rclcpp/subscription.hpp"
#include "rclcpp/timer.hpp"

namespace rclcpp {

namespace detail {
inline bool &ok_flag()
{
	static bool ok = false;
	return ok;
}
} // namespace detail

/*
 * Zenoh セッションを開く。IPv4 アドレスが付いたあとに呼ぶこと
 * （サンプルでは net_helper_wait_ipv4 の後）。引数は今は使わない。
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

/* shutdown されるまで、受信したメッセージのコールバックを呼び続ける */
inline void spin(const std::shared_ptr<Node> &node)
{
	while (ok()) {
		/* 受信かタイマの期限まで待つ（最長 100 ms） */
		k_sem_take(&detail::wake_sem(), K_MSEC(node->wait_time_ms(100)));
		node->execute_pending();
	}
}

} // namespace rclcpp

#endif /* RCLCPP_RCLCPP_HPP_ */
