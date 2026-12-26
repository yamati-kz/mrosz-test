// 自動生成: tools/mros_z_gen.py（interfaces/msgs/rcl_interfaces/msg/ParameterEvent.msg）。手で編集しない
#ifndef RCL_INTERFACES_MSG_PARAMETER_EVENT_HPP_
#define RCL_INTERFACES_MSG_PARAMETER_EVENT_HPP_

#include <cstdint>
#include <string>
#include <vector>

#include "mros_z/cdr.hpp"
#include "mros_z/message_info.hpp"
#include "builtin_interfaces/msg/time.hpp"
#include "rcl_interfaces/msg/parameter.hpp"

namespace rcl_interfaces {
namespace msg {

struct ParameterEvent {
	builtin_interfaces::msg::Time stamp{};
	std::string node{};
	std::vector<rcl_interfaces::msg::Parameter> new_parameters{};
	std::vector<rcl_interfaces::msg::Parameter> changed_parameters{};
	std::vector<rcl_interfaces::msg::Parameter> deleted_parameters{};
};

} // namespace msg
} // namespace rcl_interfaces

namespace mros_z {

template <>
struct Info<rcl_interfaces::msg::ParameterEvent> {
	static constexpr const char *type_name = "rcl_interfaces::msg::dds_::ParameterEvent_";
	static constexpr const char *type_hash = "RIHS01_043e627780fcad87a22d225bc2a037361dba713fca6a6b9f4b869a5aa0393204";
};

namespace cdr {

template <>
struct Codec<rcl_interfaces::msg::ParameterEvent, void> {
	static void write(Writer &w, const rcl_interfaces::msg::ParameterEvent &m)
	{
		Codec<builtin_interfaces::msg::Time>::write(w, m.stamp);
		Codec<std::string>::write(w, m.node);
		Codec<std::vector<rcl_interfaces::msg::Parameter>>::write(w, m.new_parameters);
		Codec<std::vector<rcl_interfaces::msg::Parameter>>::write(w, m.changed_parameters);
		Codec<std::vector<rcl_interfaces::msg::Parameter>>::write(w, m.deleted_parameters);
	}

	static bool read(Reader &r, rcl_interfaces::msg::ParameterEvent &m)
	{
		if (!Codec<builtin_interfaces::msg::Time>::read(r, m.stamp)) {
			return false;
		}
		if (!Codec<std::string>::read(r, m.node)) {
			return false;
		}
		if (!Codec<std::vector<rcl_interfaces::msg::Parameter>>::read(r, m.new_parameters)) {
			return false;
		}
		if (!Codec<std::vector<rcl_interfaces::msg::Parameter>>::read(r, m.changed_parameters)) {
			return false;
		}
		if (!Codec<std::vector<rcl_interfaces::msg::Parameter>>::read(r, m.deleted_parameters)) {
			return false;
		}
		return true;
	}
};

} // namespace cdr
} // namespace mros_z

#endif /* RCL_INTERFACES_MSG_PARAMETER_EVENT_HPP_ */
