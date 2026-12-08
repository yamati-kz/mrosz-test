/* rclcpp_action 互換: Server と Client で共通の型 */
#ifndef RCLCPP_ACTION_TYPES_HPP_
#define RCLCPP_ACTION_TYPES_HPP_

#include <array>
#include <cstdint>

namespace rclcpp_action {

using GoalUUID = std::array<uint8_t, 16>;

} // namespace rclcpp_action

#endif /* RCLCPP_ACTION_TYPES_HPP_ */
