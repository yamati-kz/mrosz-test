// 自動生成: tools/mros_z_gen.py（interfaces/msgs/std_msgs/msg/UInt16.msg）。手で編集しない
#ifndef STD_MSGS_MSG_U_INT16_HPP_
#define STD_MSGS_MSG_U_INT16_HPP_

#include <cstdint>
#include <string>
#include <vector>

#include "mros_z/cdr.hpp"
#include "mros_z/message_info.hpp"

namespace std_msgs {
namespace msg {

struct UInt16 {
	uint16_t data{};
};

} // namespace msg
} // namespace std_msgs

namespace mros_z {

template <>
struct Info<std_msgs::msg::UInt16> {
	static constexpr const char *type_name = "std_msgs::msg::dds_::UInt16_";
	static constexpr const char *type_hash = "RIHS01_08a406e4b022bc22e907f985d6a9e9dd1d4fbecae573549cf49350113e7757b1";
};

namespace cdr {

template <>
struct Codec<std_msgs::msg::UInt16, void> {
	static void write(Writer &w, const std_msgs::msg::UInt16 &m)
	{
		Codec<uint16_t>::write(w, m.data);
	}

	static bool read(Reader &r, std_msgs::msg::UInt16 &m)
	{
		if (!Codec<uint16_t>::read(r, m.data)) {
			return false;
		}
		return true;
	}
};

} // namespace cdr
} // namespace mros_z

#endif /* STD_MSGS_MSG_U_INT16_HPP_ */
