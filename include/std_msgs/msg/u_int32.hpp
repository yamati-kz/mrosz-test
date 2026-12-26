// 自動生成: tools/mros_z_gen.py（interfaces/msgs/std_msgs/msg/UInt32.msg）。手で編集しない
#ifndef STD_MSGS_MSG_U_INT32_HPP_
#define STD_MSGS_MSG_U_INT32_HPP_

#include <cstdint>
#include <string>
#include <vector>

#include "mros_z/cdr.hpp"
#include "mros_z/message_info.hpp"

namespace std_msgs {
namespace msg {

struct UInt32 {
	uint32_t data{};
};

} // namespace msg
} // namespace std_msgs

namespace mros_z {

template <>
struct Info<std_msgs::msg::UInt32> {
	static constexpr const char *type_name = "std_msgs::msg::dds_::UInt32_";
	static constexpr const char *type_hash = "RIHS01_a5c874829b752bc5fa190024b0ad76f578cc278271e855c7d02a818b3516fb4a";
};

namespace cdr {

template <>
struct Codec<std_msgs::msg::UInt32, void> {
	static void write(Writer &w, const std_msgs::msg::UInt32 &m)
	{
		Codec<uint32_t>::write(w, m.data);
	}

	static bool read(Reader &r, std_msgs::msg::UInt32 &m)
	{
		if (!Codec<uint32_t>::read(r, m.data)) {
			return false;
		}
		return true;
	}
};

} // namespace cdr
} // namespace mros_z

#endif /* STD_MSGS_MSG_U_INT32_HPP_ */
