/* std_msgs/msg/String 互換 (#13 B)。後で .msg からの自動生成に置き換える（#9） */
#ifndef STD_MSGS_MSG_STRING_HPP_
#define STD_MSGS_MSG_STRING_HPP_

#include <string>

#include <mros_z/mros_z.h>

#include "rclcpp/detail/message_traits.hpp"

namespace std_msgs {
namespace msg {

struct String {
	std::string data;
};

} // namespace msg
} // namespace std_msgs

namespace rclcpp {
namespace detail {

template <>
struct MessageTraits<std_msgs::msg::String> {
	static void *create_publisher(const char *topic)
	{
		return mros_z_create_publisher_string(topic);
	}

	static int publish(void *handle, const std_msgs::msg::String &msg)
	{
		return mros_z_publish_string(static_cast<mros_z_publisher_t *>(handle),
					     msg.data.c_str());
	}
};

} // namespace detail
} // namespace rclcpp

#endif /* STD_MSGS_MSG_STRING_HPP_ */
