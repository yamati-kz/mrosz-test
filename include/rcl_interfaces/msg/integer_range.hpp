// 自動生成: tools/mros_z_gen.py（interfaces/msgs/rcl_interfaces/msg/IntegerRange.msg）。手で編集しない
#ifndef RCL_INTERFACES_MSG_INTEGER_RANGE_HPP_
#define RCL_INTERFACES_MSG_INTEGER_RANGE_HPP_

#include <cstdint>
#include <string>
#include <vector>

#include "mros_z/cdr.hpp"
#include "mros_z/message_info.hpp"

namespace rcl_interfaces {
namespace msg {

struct IntegerRange {
	int64_t from_value{};
	int64_t to_value{};
	uint64_t step{};
};

} // namespace msg
} // namespace rcl_interfaces

namespace mros_z {

template <>
struct Info<rcl_interfaces::msg::IntegerRange> {
	static constexpr const char *type_name = "rcl_interfaces::msg::dds_::IntegerRange_";
	static constexpr const char *type_hash = "RIHS01_f7b7fdc0f65f07702e099218e13288c3963bcb9345bde78b560e6cd19800fc5a";
};

namespace cdr {

template <>
struct Codec<rcl_interfaces::msg::IntegerRange, void> {
	static void write(Writer &w, const rcl_interfaces::msg::IntegerRange &m)
	{
		Codec<int64_t>::write(w, m.from_value);
		Codec<int64_t>::write(w, m.to_value);
		Codec<uint64_t>::write(w, m.step);
	}

	static bool read(Reader &r, rcl_interfaces::msg::IntegerRange &m)
	{
		if (!Codec<int64_t>::read(r, m.from_value)) {
			return false;
		}
		if (!Codec<int64_t>::read(r, m.to_value)) {
			return false;
		}
		if (!Codec<uint64_t>::read(r, m.step)) {
			return false;
		}
		return true;
	}
};

} // namespace cdr
} // namespace mros_z

#endif /* RCL_INTERFACES_MSG_INTEGER_RANGE_HPP_ */
