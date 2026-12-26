// 自動生成: tools/mros_z_gen.py（interfaces/srvs/rcl_interfaces/srv/ListParameters.srv）。手で編集しない
#ifndef RCL_INTERFACES_SRV_LIST_PARAMETERS_HPP_
#define RCL_INTERFACES_SRV_LIST_PARAMETERS_HPP_

#include <cstdint>
#include <string>
#include <vector>

#include "mros_z/cdr.hpp"
#include "mros_z/message_info.hpp"
#include "rcl_interfaces/msg/list_parameters_result.hpp"

namespace rcl_interfaces {
namespace srv {

struct ListParameters {
	struct Request {
		std::vector<std::string> prefixes{};
		uint64_t depth{};
		static constexpr uint64_t DEPTH_RECURSIVE = 0ULL;
	};
	struct Response {
		rcl_interfaces::msg::ListParametersResult result{};
	};
};

} // namespace srv
} // namespace rcl_interfaces

namespace mros_z {

template <>
struct ServiceInfo<rcl_interfaces::srv::ListParameters> {
	static constexpr const char *type_name = "rcl_interfaces::srv::dds_::ListParameters_";
	static constexpr const char *type_hash = "RIHS01_3e6062bfbb27bfb8730d4cef2558221f51a11646d78e7bb30a1e83afac3aad9d";
};

namespace cdr {

template <>
struct Codec<rcl_interfaces::srv::ListParameters::Request, void> {
	static void write(Writer &w, const rcl_interfaces::srv::ListParameters::Request &m)
	{
		Codec<std::vector<std::string>>::write(w, m.prefixes);
		Codec<uint64_t>::write(w, m.depth);
	}

	static bool read(Reader &r, rcl_interfaces::srv::ListParameters::Request &m)
	{
		if (!Codec<std::vector<std::string>>::read(r, m.prefixes)) {
			return false;
		}
		if (!Codec<uint64_t>::read(r, m.depth)) {
			return false;
		}
		return true;
	}
};

template <>
struct Codec<rcl_interfaces::srv::ListParameters::Response, void> {
	static void write(Writer &w, const rcl_interfaces::srv::ListParameters::Response &m)
	{
		Codec<rcl_interfaces::msg::ListParametersResult>::write(w, m.result);
	}

	static bool read(Reader &r, rcl_interfaces::srv::ListParameters::Response &m)
	{
		if (!Codec<rcl_interfaces::msg::ListParametersResult>::read(r, m.result)) {
			return false;
		}
		return true;
	}
};

} // namespace cdr
} // namespace mros_z

#endif /* RCL_INTERFACES_SRV_LIST_PARAMETERS_HPP_ */
