// 自動生成: tools/mros_z_gen.py（interfaces/msgs/builtin_interfaces/msg/Time.msg）。手で編集しない
#ifndef BUILTIN_INTERFACES_MSG_TIME_HPP_
#define BUILTIN_INTERFACES_MSG_TIME_HPP_

#include <cstdint>
#include <string>
#include <vector>

#include "mros_z/cdr.hpp"
#include "mros_z/message_info.hpp"

namespace builtin_interfaces {
namespace msg {

struct Time {
	int32_t sec{};
	uint32_t nanosec{};
};

} // namespace msg
} // namespace builtin_interfaces

namespace mros_z {

template <>
struct Info<builtin_interfaces::msg::Time> {
	static constexpr const char *type_name = "builtin_interfaces::msg::dds_::Time_";
	static constexpr const char *type_hash = "RIHS01_b106235e25a4c5ed35098aa0a61a3ee9c9b18d197f398b0e4206cea9acf9c197";
};

namespace cdr {

template <>
struct Codec<builtin_interfaces::msg::Time, void> {
	static void write(Writer &w, const builtin_interfaces::msg::Time &m)
	{
		Codec<int32_t>::write(w, m.sec);
		Codec<uint32_t>::write(w, m.nanosec);
	}

	static bool read(Reader &r, builtin_interfaces::msg::Time &m)
	{
		if (!Codec<int32_t>::read(r, m.sec)) {
			return false;
		}
		if (!Codec<uint32_t>::read(r, m.nanosec)) {
			return false;
		}
		return true;
	}
};

} // namespace cdr
} // namespace mros_z

#endif /* BUILTIN_INTERFACES_MSG_TIME_HPP_ */
