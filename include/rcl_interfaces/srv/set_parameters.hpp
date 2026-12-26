// 自動生成: tools/mros_z_gen.py（interfaces/srvs/rcl_interfaces/srv/SetParameters.srv）。手で編集しない
#ifndef RCL_INTERFACES_SRV_SET_PARAMETERS_HPP_
#define RCL_INTERFACES_SRV_SET_PARAMETERS_HPP_

#include <cstdint>
#include <string>
#include <vector>

#include "mros_z/cdr.hpp"
#include "mros_z/message_info.hpp"
#include "rcl_interfaces/msg/parameter.hpp"
#include "rcl_interfaces/msg/set_parameters_result.hpp"

namespace rcl_interfaces {
namespace srv {

struct SetParameters {
	struct Request {
		std::vector<rcl_interfaces::msg::Parameter> parameters{};
	};
	struct Response {
		std::vector<rcl_interfaces::msg::SetParametersResult> results{};
	};
};

} // namespace srv
} // namespace rcl_interfaces

namespace mros_z {

template <>
struct ServiceInfo<rcl_interfaces::srv::SetParameters> {
	static constexpr const char *type_name = "rcl_interfaces::srv::dds_::SetParameters_";
	static constexpr const char *type_hash = "RIHS01_56eed9a67e169f9cb6c1f987bc88f868c14a8fc9f743a263bc734c154015d7e0";
};

namespace cdr {

template <>
struct Codec<rcl_interfaces::srv::SetParameters::Request, void> {
	static void write(Writer &w, const rcl_interfaces::srv::SetParameters::Request &m)
	{
		Codec<std::vector<rcl_interfaces::msg::Parameter>>::write(w, m.parameters);
	}

	static bool read(Reader &r, rcl_interfaces::srv::SetParameters::Request &m)
	{
		if (!Codec<std::vector<rcl_interfaces::msg::Parameter>>::read(r, m.parameters)) {
			return false;
		}
		return true;
	}
};

template <>
struct Codec<rcl_interfaces::srv::SetParameters::Response, void> {
	static void write(Writer &w, const rcl_interfaces::srv::SetParameters::Response &m)
	{
		Codec<std::vector<rcl_interfaces::msg::SetParametersResult>>::write(w, m.results);
	}

	static bool read(Reader &r, rcl_interfaces::srv::SetParameters::Response &m)
	{
		if (!Codec<std::vector<rcl_interfaces::msg::SetParametersResult>>::read(r, m.results)) {
			return false;
		}
		return true;
	}
};

} // namespace cdr
} // namespace mros_z

#endif /* RCL_INTERFACES_SRV_SET_PARAMETERS_HPP_ */
