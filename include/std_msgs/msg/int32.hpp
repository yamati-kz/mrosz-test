// 自動生成: tools/mros_z_gen.py（interfaces/msgs/std_msgs/msg/Int32.msg）。手で編集しない
#ifndef STD_MSGS_MSG_INT32_HPP_
#define STD_MSGS_MSG_INT32_HPP_

#include <cstdint>
#include <string>
#include <vector>

#include "mros_z/cdr.hpp"
#include "mros_z/message_info.hpp"

namespace std_msgs {
namespace msg {

struct Int32 {
	int32_t data{};
};

} // namespace msg
} // namespace std_msgs

namespace mros_z {

template <>
struct Info<std_msgs::msg::Int32> {
	static constexpr const char *type_name = "std_msgs::msg::dds_::Int32_";
	static constexpr const char *type_hash = "RIHS01_b6578ded3c58c626cfe8d1a6fb6e04f706f97e9f03d2727c9ff4e74b1cef0deb";
};

namespace cdr {

template <>
struct Codec<std_msgs::msg::Int32, void> {
	static void write(Writer &w, const std_msgs::msg::Int32 &m)
	{
		Codec<int32_t>::write(w, m.data);
	}

	static bool read(Reader &r, std_msgs::msg::Int32 &m)
	{
		if (!Codec<int32_t>::read(r, m.data)) {
			return false;
		}
		return true;
	}
};

} // namespace cdr
} // namespace mros_z

#endif /* STD_MSGS_MSG_INT32_HPP_ */
