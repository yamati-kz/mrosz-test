/* std_msgs/msg/String 互換 (#13 B)。後で .msg からの自動生成に置き換える（#9） */
#ifndef STD_MSGS_MSG_STRING_HPP_
#define STD_MSGS_MSG_STRING_HPP_

#include <memory>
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

	/* raw_cb は zenoh の受信スレッドから呼ばれる。data は文字列（NUL 終端） */
	static void *create_subscription(const char *topic,
					 void (*raw_cb)(const char *, void *), void *user_data)
	{
		return mros_z_create_subscription_string(topic, raw_cb, user_data);
	}

	static std::shared_ptr<std_msgs::msg::String> from_raw(const char *data)
	{
		auto msg = std::make_shared<std_msgs::msg::String>();

		msg->data = data;
		return msg;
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
