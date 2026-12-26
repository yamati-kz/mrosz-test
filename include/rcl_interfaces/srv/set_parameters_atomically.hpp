// 自動生成: tools/mros_z_gen.py（interfaces/srvs/rcl_interfaces/srv/SetParametersAtomically.srv）。手で編集しない
#ifndef RCL_INTERFACES_SRV_SET_PARAMETERS_ATOMICALLY_HPP_
#define RCL_INTERFACES_SRV_SET_PARAMETERS_ATOMICALLY_HPP_

#include <cstdint>
#include <string>
#include <vector>

#include "mros_z/cdr.hpp"
#include "mros_z/message_info.hpp"
#include "rcl_interfaces/msg/parameter.hpp"
#include "rcl_interfaces/msg/set_parameters_result.hpp"

namespace rcl_interfaces {
namespace srv {

struct SetParametersAtomically {
	struct Request {
		std::vector<rcl_interfaces::msg::Parameter> parameters{};
	};
	struct Response {
		rcl_interfaces::msg::SetParametersResult result{};
	};
};

} // namespace srv
} // namespace rcl_interfaces

namespace mros_z {

template <>
struct ServiceInfo<rcl_interfaces::srv::SetParametersAtomically> {
	static constexpr const char *type_name = "rcl_interfaces::srv::dds_::SetParametersAtomically_";
	static constexpr const char *type_hash = "RIHS01_0e192ef259c07fc3c07a13191d27002222e65e00ccec653ca05e856f79285fcd";
};

namespace cdr {

template <>
struct Codec<rcl_interfaces::srv::SetParametersAtomically::Request, void> {
	static void write(Writer &w, const rcl_interfaces::srv::SetParametersAtomically::Request &m)
	{
		Codec<std::vector<rcl_interfaces::msg::Parameter>>::write(w, m.parameters);
	}

	static bool read(Reader &r, rcl_interfaces::srv::SetParametersAtomically::Request &m)
	{
		if (!Codec<std::vector<rcl_interfaces::msg::Parameter>>::read(r, m.parameters)) {
			return false;
		}
		return true;
	}
};

template <>
struct Codec<rcl_interfaces::srv::SetParametersAtomically::Response, void> {
	static void write(Writer &w, const rcl_interfaces::srv::SetParametersAtomically::Response &m)
	{
		Codec<rcl_interfaces::msg::SetParametersResult>::write(w, m.result);
	}

	static bool read(Reader &r, rcl_interfaces::srv::SetParametersAtomically::Response &m)
	{
		if (!Codec<rcl_interfaces::msg::SetParametersResult>::read(r, m.result)) {
			return false;
		}
		return true;
	}
};

} // namespace cdr
} // namespace mros_z

#endif /* RCL_INTERFACES_SRV_SET_PARAMETERS_ATOMICALLY_HPP_ */
