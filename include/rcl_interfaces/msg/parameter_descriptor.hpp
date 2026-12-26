// 自動生成: tools/mros_z_gen.py（interfaces/msgs/rcl_interfaces/msg/ParameterDescriptor.msg）。手で編集しない
#ifndef RCL_INTERFACES_MSG_PARAMETER_DESCRIPTOR_HPP_
#define RCL_INTERFACES_MSG_PARAMETER_DESCRIPTOR_HPP_

#include <cstdint>
#include <string>
#include <vector>

#include "mros_z/cdr.hpp"
#include "mros_z/message_info.hpp"
#include "rcl_interfaces/msg/floating_point_range.hpp"
#include "rcl_interfaces/msg/integer_range.hpp"

namespace rcl_interfaces {
namespace msg {

struct ParameterDescriptor {
	std::string name{};
	uint8_t type{};
	std::string description{};
	std::string additional_constraints{};
	bool read_only{false};
	bool dynamic_typing{false};
	std::vector<rcl_interfaces::msg::FloatingPointRange> floating_point_range{};
	std::vector<rcl_interfaces::msg::IntegerRange> integer_range{};
};

} // namespace msg
} // namespace rcl_interfaces

namespace mros_z {

template <>
struct Info<rcl_interfaces::msg::ParameterDescriptor> {
	static constexpr const char *type_name = "rcl_interfaces::msg::dds_::ParameterDescriptor_";
	static constexpr const char *type_hash = "RIHS01_52175dbfda6c51153101d33d2a9da05743f66f02d5ab2ca9ec4709b46b73d704";
};

namespace cdr {

template <>
struct Codec<rcl_interfaces::msg::ParameterDescriptor, void> {
	static void write(Writer &w, const rcl_interfaces::msg::ParameterDescriptor &m)
	{
		Codec<std::string>::write(w, m.name);
		Codec<uint8_t>::write(w, m.type);
		Codec<std::string>::write(w, m.description);
		Codec<std::string>::write(w, m.additional_constraints);
		Codec<bool>::write(w, m.read_only);
		Codec<bool>::write(w, m.dynamic_typing);
		Codec<std::vector<rcl_interfaces::msg::FloatingPointRange>>::write(w, m.floating_point_range);
		Codec<std::vector<rcl_interfaces::msg::IntegerRange>>::write(w, m.integer_range);
	}

	static bool read(Reader &r, rcl_interfaces::msg::ParameterDescriptor &m)
	{
		if (!Codec<std::string>::read(r, m.name)) {
			return false;
		}
		if (!Codec<uint8_t>::read(r, m.type)) {
			return false;
		}
		if (!Codec<std::string>::read(r, m.description)) {
			return false;
		}
		if (!Codec<std::string>::read(r, m.additional_constraints)) {
			return false;
		}
		if (!Codec<bool>::read(r, m.read_only)) {
			return false;
		}
		if (!Codec<bool>::read(r, m.dynamic_typing)) {
			return false;
		}
		if (!Codec<std::vector<rcl_interfaces::msg::FloatingPointRange>>::read(r, m.floating_point_range)) {
			return false;
		}
		if (!Codec<std::vector<rcl_interfaces::msg::IntegerRange>>::read(r, m.integer_range)) {
			return false;
		}
		return true;
	}
};

} // namespace cdr
} // namespace mros_z

#endif /* RCL_INTERFACES_MSG_PARAMETER_DESCRIPTOR_HPP_ */
