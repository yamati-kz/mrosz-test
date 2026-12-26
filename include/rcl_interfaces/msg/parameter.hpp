// 自動生成: tools/mros_z_gen.py（interfaces/msgs/rcl_interfaces/msg/Parameter.msg）。手で編集しない
#ifndef RCL_INTERFACES_MSG_PARAMETER_HPP_
#define RCL_INTERFACES_MSG_PARAMETER_HPP_

#include <cstdint>
#include <string>
#include <vector>

#include "mros_z/cdr.hpp"
#include "mros_z/message_info.hpp"
#include "rcl_interfaces/msg/parameter_value.hpp"

namespace rcl_interfaces {
namespace msg {

struct Parameter {
	std::string name{};
	rcl_interfaces::msg::ParameterValue value{};
};

} // namespace msg
} // namespace rcl_interfaces

namespace mros_z {

template <>
struct Info<rcl_interfaces::msg::Parameter> {
	static constexpr const char *type_name = "rcl_interfaces::msg::dds_::Parameter_";
	static constexpr const char *type_hash = "RIHS01_ddfe6442cffc462317adb5c92536a7b6dd55858c5c3e1e328165a6b73c2831af";
};

namespace cdr {

template <>
struct Codec<rcl_interfaces::msg::Parameter, void> {
	static void write(Writer &w, const rcl_interfaces::msg::Parameter &m)
	{
		Codec<std::string>::write(w, m.name);
		Codec<rcl_interfaces::msg::ParameterValue>::write(w, m.value);
	}

	static bool read(Reader &r, rcl_interfaces::msg::Parameter &m)
	{
		if (!Codec<std::string>::read(r, m.name)) {
			return false;
		}
		if (!Codec<rcl_interfaces::msg::ParameterValue>::read(r, m.value)) {
			return false;
		}
		return true;
	}
};

} // namespace cdr
} // namespace mros_z

#endif /* RCL_INTERFACES_MSG_PARAMETER_HPP_ */
