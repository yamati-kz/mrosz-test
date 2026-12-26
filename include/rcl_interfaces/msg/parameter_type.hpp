// 自動生成: tools/mros_z_gen.py（interfaces/msgs/rcl_interfaces/msg/ParameterType.msg）。手で編集しない
#ifndef RCL_INTERFACES_MSG_PARAMETER_TYPE_HPP_
#define RCL_INTERFACES_MSG_PARAMETER_TYPE_HPP_

#include <cstdint>
#include <string>
#include <vector>

#include "mros_z/cdr.hpp"
#include "mros_z/message_info.hpp"

namespace rcl_interfaces {
namespace msg {

struct ParameterType {
	static constexpr uint8_t PARAMETER_NOT_SET = 0;
	static constexpr uint8_t PARAMETER_BOOL = 1;
	static constexpr uint8_t PARAMETER_INTEGER = 2;
	static constexpr uint8_t PARAMETER_DOUBLE = 3;
	static constexpr uint8_t PARAMETER_STRING = 4;
	static constexpr uint8_t PARAMETER_BYTE_ARRAY = 5;
	static constexpr uint8_t PARAMETER_BOOL_ARRAY = 6;
	static constexpr uint8_t PARAMETER_INTEGER_ARRAY = 7;
	static constexpr uint8_t PARAMETER_DOUBLE_ARRAY = 8;
	static constexpr uint8_t PARAMETER_STRING_ARRAY = 9;
};

} // namespace msg
} // namespace rcl_interfaces

namespace mros_z {

template <>
struct Info<rcl_interfaces::msg::ParameterType> {
	static constexpr const char *type_name = "rcl_interfaces::msg::dds_::ParameterType_";
	static constexpr const char *type_hash = "RIHS01_3cf1e9cc6aa2bc73ecdcbd37bd507a33bb45e892d603767f93a6edea0f4c13f3";
};

namespace cdr {

template <>
struct Codec<rcl_interfaces::msg::ParameterType, void> {
	static void write(Writer &w, const rcl_interfaces::msg::ParameterType &m)
	{
		(void)w;
		(void)m;
	}

	static bool read(Reader &r, rcl_interfaces::msg::ParameterType &m)
	{
		(void)r;
		(void)m;
		return true;
	}
};

} // namespace cdr
} // namespace mros_z

#endif /* RCL_INTERFACES_MSG_PARAMETER_TYPE_HPP_ */
