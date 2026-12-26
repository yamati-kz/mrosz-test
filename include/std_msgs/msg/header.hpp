// 自動生成: tools/mros_z_gen.py（interfaces/msgs/std_msgs/msg/Header.msg）。手で編集しない
#ifndef STD_MSGS_MSG_HEADER_HPP_
#define STD_MSGS_MSG_HEADER_HPP_

#include <cstdint>
#include <string>
#include <vector>

#include "mros_z/cdr.hpp"
#include "mros_z/message_info.hpp"
#include "builtin_interfaces/msg/time.hpp"

namespace std_msgs {
namespace msg {

struct Header {
	builtin_interfaces::msg::Time stamp{};
	std::string frame_id{};
};

} // namespace msg
} // namespace std_msgs

namespace mros_z {

template <>
struct Info<std_msgs::msg::Header> {
	static constexpr const char *type_name = "std_msgs::msg::dds_::Header_";
	static constexpr const char *type_hash = "RIHS01_f49fb3ae2cf070f793645ff749683ac6b06203e41c891e17701b1cb597ce6a01";
};

namespace cdr {

template <>
struct Codec<std_msgs::msg::Header, void> {
	static void write(Writer &w, const std_msgs::msg::Header &m)
	{
		Codec<builtin_interfaces::msg::Time>::write(w, m.stamp);
		Codec<std::string>::write(w, m.frame_id);
	}

	static bool read(Reader &r, std_msgs::msg::Header &m)
	{
		if (!Codec<builtin_interfaces::msg::Time>::read(r, m.stamp)) {
			return false;
		}
		if (!Codec<std::string>::read(r, m.frame_id)) {
			return false;
		}
		return true;
	}
};

} // namespace cdr
} // namespace mros_z

#endif /* STD_MSGS_MSG_HEADER_HPP_ */
