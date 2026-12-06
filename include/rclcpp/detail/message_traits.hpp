/*
 * メッセージ型ごとの対応表 (#13 B)
 * 型を増やすときは、std_msgs/msg/string.hpp と同じように特殊化を足す（#9）。
 * 未対応の型は、ここの static_assert でコンパイルエラーになる。
 */
#ifndef RCLCPP_DETAIL_MESSAGE_TRAITS_HPP_
#define RCLCPP_DETAIL_MESSAGE_TRAITS_HPP_

#include <type_traits>

namespace rclcpp {
namespace detail {

template <typename T>
struct always_false : std::false_type {};

template <typename MessageT>
struct MessageTraits {
	static_assert(always_false<MessageT>::value,
		      "mros-z: このメッセージ型にはまだ対応していません");
};

} // namespace detail
} // namespace rclcpp

#endif /* RCLCPP_DETAIL_MESSAGE_TRAITS_HPP_ */
