// 自動生成: tools/mros_z_gen.py（interfaces/srvs/rcl_interfaces/srv/GetParameters.srv）。手で編集しない
#ifndef RCL_INTERFACES_SRV_GET_PARAMETERS_HPP_
#define RCL_INTERFACES_SRV_GET_PARAMETERS_HPP_

#include <cstdint>
#include <string>
#include <vector>

#include "mros_z/cdr.hpp"
#include "mros_z/message_info.hpp"
#include "rcl_interfaces/msg/parameter_value.hpp"

namespace rcl_interfaces {
namespace srv {

struct GetParameters {
	struct Request {
		std::vector<std::string> names{};
	};
	struct Response {
		std::vector<rcl_interfaces::msg::ParameterValue> values{};
	};
};

} // namespace srv
} // namespace rcl_interfaces

namespace mros_z {

template <>
struct ServiceInfo<rcl_interfaces::srv::GetParameters> {
	static constexpr const char *type_name = "rcl_interfaces::srv::dds_::GetParameters_";
	static constexpr const char *type_hash = "RIHS01_bf9803d5c74cf989a5de3e0c2e99444599a627c7ff75f97b8c05b01003675cbc";
};

namespace cdr {

template <>
struct Codec<rcl_interfaces::srv::GetParameters::Request, void> {
	static void write(Writer &w, const rcl_interfaces::srv::GetParameters::Request &m)
	{
		Codec<std::vector<std::string>>::write(w, m.names);
	}

	static bool read(Reader &r, rcl_interfaces::srv::GetParameters::Request &m)
	{
		if (!Codec<std::vector<std::string>>::read(r, m.names)) {
			return false;
		}
		return true;
	}
};

template <>
struct Codec<rcl_interfaces::srv::GetParameters::Response, void> {
	static void write(Writer &w, const rcl_interfaces::srv::GetParameters::Response &m)
	{
		Codec<std::vector<rcl_interfaces::msg::ParameterValue>>::write(w, m.values);
	}

	static bool read(Reader &r, rcl_interfaces::srv::GetParameters::Response &m)
	{
		if (!Codec<std::vector<rcl_interfaces::msg::ParameterValue>>::read(r, m.values)) {
			return false;
		}
		return true;
	}
};

} // namespace cdr
} // namespace mros_z

#endif /* RCL_INTERFACES_SRV_GET_PARAMETERS_HPP_ */
