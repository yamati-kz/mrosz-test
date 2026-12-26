// 自動生成: tools/mros_z_gen.py（interfaces/msgs/std_msgs/msg/Bool.msg）。手で編集しない
#ifndef STD_MSGS_MSG_BOOL_HPP_
#define STD_MSGS_MSG_BOOL_HPP_

#include <cstdint>
#include <string>
#include <vector>

#include "mros_z/cdr.hpp"
#include "mros_z/message_info.hpp"

namespace std_msgs {
namespace msg {

struct Bool {
	bool data{};
};

} // namespace msg
} // namespace std_msgs

namespace mros_z {

template <>
struct Info<std_msgs::msg::Bool> {
	static constexpr const char *type_name = "std_msgs::msg::dds_::Bool_";
	static constexpr const char *type_hash = "RIHS01_feb91e995ff9ebd09c0cb3d2aed18b11077585839fb5db80193b62d74528f6c9";
};

namespace cdr {

template <>
struct Codec<std_msgs::msg::Bool, void> {
	static void write(Writer &w, const std_msgs::msg::Bool &m)
	{
		Codec<bool>::write(w, m.data);
	}

	static bool read(Reader &r, std_msgs::msg::Bool &m)
	{
		if (!Codec<bool>::read(r, m.data)) {
			return false;
		}
		return true;
	}
};

} // namespace cdr
} // namespace mros_z

#endif /* STD_MSGS_MSG_BOOL_HPP_ */
