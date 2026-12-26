// 自動生成: tools/mros_z_gen.py（interfaces/srvs/rcl_interfaces/srv/DescribeParameters.srv）。手で編集しない
#ifndef RCL_INTERFACES_SRV_DESCRIBE_PARAMETERS_HPP_
#define RCL_INTERFACES_SRV_DESCRIBE_PARAMETERS_HPP_

#include <cstdint>
#include <string>
#include <vector>

#include "mros_z/cdr.hpp"
#include "mros_z/message_info.hpp"
#include "rcl_interfaces/msg/parameter_descriptor.hpp"

namespace rcl_interfaces {
namespace srv {

struct DescribeParameters {
	struct Request {
		std::vector<std::string> names{};
	};
	struct Response {
		std::vector<rcl_interfaces::msg::ParameterDescriptor> descriptors{};
	};
};

} // namespace srv
} // namespace rcl_interfaces

namespace mros_z {

template <>
struct ServiceInfo<rcl_interfaces::srv::DescribeParameters> {
	static constexpr const char *type_name = "rcl_interfaces::srv::dds_::DescribeParameters_";
	static constexpr const char *type_hash = "RIHS01_845b484d71eb0673dae682f2e3ba3c4851a65a3dcfb97bddd82c5b57e91e4cff";
};

namespace cdr {

template <>
struct Codec<rcl_interfaces::srv::DescribeParameters::Request, void> {
	static void write(Writer &w, const rcl_interfaces::srv::DescribeParameters::Request &m)
	{
		Codec<std::vector<std::string>>::write(w, m.names);
	}

	static bool read(Reader &r, rcl_interfaces::srv::DescribeParameters::Request &m)
	{
		if (!Codec<std::vector<std::string>>::read(r, m.names)) {
			return false;
		}
		return true;
	}
};

template <>
struct Codec<rcl_interfaces::srv::DescribeParameters::Response, void> {
	static void write(Writer &w, const rcl_interfaces::srv::DescribeParameters::Response &m)
	{
		Codec<std::vector<rcl_interfaces::msg::ParameterDescriptor>>::write(w, m.descriptors);
	}

	static bool read(Reader &r, rcl_interfaces::srv::DescribeParameters::Response &m)
	{
		if (!Codec<std::vector<rcl_interfaces::msg::ParameterDescriptor>>::read(r, m.descriptors)) {
			return false;
		}
		return true;
	}
};

} // namespace cdr
} // namespace mros_z

#endif /* RCL_INTERFACES_SRV_DESCRIBE_PARAMETERS_HPP_ */
