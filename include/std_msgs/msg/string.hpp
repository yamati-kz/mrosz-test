// 自動生成: tools/mros_z_gen.py（interfaces/msgs/std_msgs/msg/String.msg）。手で編集しない
#ifndef STD_MSGS_MSG_STRING_HPP_
#define STD_MSGS_MSG_STRING_HPP_

#include <cstdint>
#include <string>
#include <vector>

#include "mros_z/cdr.hpp"
#include "mros_z/message_info.hpp"

namespace std_msgs {
namespace msg {

struct String {
	std::string data{};
};

} // namespace msg
} // namespace std_msgs

namespace mros_z {

template <>
struct Info<std_msgs::msg::String> {
	static constexpr const char *type_name = "std_msgs::msg::dds_::String_";
	static constexpr const char *type_hash = "RIHS01_df668c740482bbd48fb39d76a70dfd4bd59db1288021743503259e948f6b1a18";
};

namespace cdr {

template <>
struct Codec<std_msgs::msg::String, void> {
	static void write(Writer &w, const std_msgs::msg::String &m)
	{
		Codec<std::string>::write(w, m.data);
	}

	static bool read(Reader &r, std_msgs::msg::String &m)
	{
		if (!Codec<std::string>::read(r, m.data)) {
			return false;
		}
		return true;
	}
};

} // namespace cdr
} // namespace mros_z

#endif /* STD_MSGS_MSG_STRING_HPP_ */
