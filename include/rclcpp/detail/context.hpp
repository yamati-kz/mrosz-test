/* rclcpp 互換: init / shutdown の状態 (#13 B)。rclcpp.hpp と Executor が共有する */
#ifndef RCLCPP_DETAIL_CONTEXT_HPP_
#define RCLCPP_DETAIL_CONTEXT_HPP_

namespace rclcpp {
namespace detail {

inline bool &ok_flag()
{
	static bool ok = false;
	return ok;
}

} // namespace detail
} // namespace rclcpp

#endif /* RCLCPP_DETAIL_CONTEXT_HPP_ */
