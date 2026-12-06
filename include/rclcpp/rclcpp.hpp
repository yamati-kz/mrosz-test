/* rclcpp 互換: 入口のヘッダ (#13 B) */
#ifndef RCLCPP_RCLCPP_HPP_
#define RCLCPP_RCLCPP_HPP_

#include <mros_z/mros_z.h>

#include "rclcpp/logging.hpp"
#include "rclcpp/node.hpp"
#include "rclcpp/publisher.hpp"
#include "rclcpp/qos.hpp"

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

} // namespace rclcpp

#endif /* RCLCPP_RCLCPP_HPP_ */
