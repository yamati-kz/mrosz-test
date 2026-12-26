// 自動生成: tools/mros_z_gen.py（interfaces/srvs/rcl_interfaces/srv/GetParameterTypes.srv）。手で編集しない
#ifndef RCL_INTERFACES_SRV_GET_PARAMETER_TYPES_HPP_
#define RCL_INTERFACES_SRV_GET_PARAMETER_TYPES_HPP_

#include <cstdint>
#include <string>
#include <vector>

#include "mros_z/cdr.hpp"
#include "mros_z/message_info.hpp"

namespace rcl_interfaces {
namespace srv {

struct GetParameterTypes {
	struct Request {
		std::vector<std::string> names{};
	};
	struct Response {
		std::vector<uint8_t> types{};
	};
};

} // namespace srv
} // namespace rcl_interfaces

namespace mros_z {

template <>
struct ServiceInfo<rcl_interfaces::srv::GetParameterTypes> {
	static constexpr const char *type_name = "rcl_interfaces::srv::dds_::GetParameterTypes_";
	static constexpr const char *type_hash = "RIHS01_da199c878688b3e530bdfe3ca8f74cb9fa0c303101e980a9e8f260e25e1c80ca";
};

namespace cdr {

template <>
struct Codec<rcl_interfaces::srv::GetParameterTypes::Request, void> {
	static void write(Writer &w, const rcl_interfaces::srv::GetParameterTypes::Request &m)
	{
		Codec<std::vector<std::string>>::write(w, m.names);
	}

	static bool read(Reader &r, rcl_interfaces::srv::GetParameterTypes::Request &m)
	{
		if (!Codec<std::vector<std::string>>::read(r, m.names)) {
			return false;
		}
		return true;
	}
};

template <>
struct Codec<rcl_interfaces::srv::GetParameterTypes::Response, void> {
	static void write(Writer &w, const rcl_interfaces::srv::GetParameterTypes::Response &m)
	{
		Codec<std::vector<uint8_t>>::write(w, m.types);
	}

	static bool read(Reader &r, rcl_interfaces::srv::GetParameterTypes::Response &m)
	{
		if (!Codec<std::vector<uint8_t>>::read(r, m.types)) {
			return false;
		}
		return true;
	}
};

} // namespace cdr
} // namespace mros_z

#endif /* RCL_INTERFACES_SRV_GET_PARAMETER_TYPES_HPP_ */
