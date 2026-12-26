// 自動生成: tools/mros_z_gen.py（interfaces/msgs/rcl_interfaces/msg/FloatingPointRange.msg）。手で編集しない
#ifndef RCL_INTERFACES_MSG_FLOATING_POINT_RANGE_HPP_
#define RCL_INTERFACES_MSG_FLOATING_POINT_RANGE_HPP_

#include <cstdint>
#include <string>
#include <vector>

#include "mros_z/cdr.hpp"
#include "mros_z/message_info.hpp"

namespace rcl_interfaces {
namespace msg {

struct FloatingPointRange {
	double from_value{};
	double to_value{};
	double step{};
};

} // namespace msg
} // namespace rcl_interfaces

namespace mros_z {

template <>
struct Info<rcl_interfaces::msg::FloatingPointRange> {
	static constexpr const char *type_name = "rcl_interfaces::msg::dds_::FloatingPointRange_";
	static constexpr const char *type_hash = "RIHS01_e6af23a23c177fee5f3075c8b1e435162a9b63c863d78c06017460b49684262d";
};

namespace cdr {

template <>
struct Codec<rcl_interfaces::msg::FloatingPointRange, void> {
	static void write(Writer &w, const rcl_interfaces::msg::FloatingPointRange &m)
	{
		Codec<double>::write(w, m.from_value);
		Codec<double>::write(w, m.to_value);
		Codec<double>::write(w, m.step);
	}

	static bool read(Reader &r, rcl_interfaces::msg::FloatingPointRange &m)
	{
		if (!Codec<double>::read(r, m.from_value)) {
			return false;
		}
		if (!Codec<double>::read(r, m.to_value)) {
			return false;
		}
		if (!Codec<double>::read(r, m.step)) {
			return false;
		}
		return true;
	}
};

} // namespace cdr
} // namespace mros_z

#endif /* RCL_INTERFACES_MSG_FLOATING_POINT_RANGE_HPP_ */
