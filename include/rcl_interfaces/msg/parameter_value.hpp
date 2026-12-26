// 自動生成: tools/mros_z_gen.py（interfaces/msgs/rcl_interfaces/msg/ParameterValue.msg）。手で編集しない
#ifndef RCL_INTERFACES_MSG_PARAMETER_VALUE_HPP_
#define RCL_INTERFACES_MSG_PARAMETER_VALUE_HPP_

#include <cstdint>
#include <string>
#include <vector>

#include "mros_z/cdr.hpp"
#include "mros_z/message_info.hpp"

namespace rcl_interfaces {
namespace msg {

struct ParameterValue {
	uint8_t type{};
	bool bool_value{};
	int64_t integer_value{};
	double double_value{};
	std::string string_value{};
	std::vector<uint8_t> byte_array_value{};
	std::vector<bool> bool_array_value{};
	std::vector<int64_t> integer_array_value{};
	std::vector<double> double_array_value{};
	std::vector<std::string> string_array_value{};
};

} // namespace msg
} // namespace rcl_interfaces

namespace mros_z {

template <>
struct Info<rcl_interfaces::msg::ParameterValue> {
	static constexpr const char *type_name = "rcl_interfaces::msg::dds_::ParameterValue_";
	static constexpr const char *type_hash = "RIHS01_115fc089a387e23c7ecd3525c9189c379109119d6ab82e8dfbde0fdf6a7f9b68";
};

namespace cdr {

template <>
struct Codec<rcl_interfaces::msg::ParameterValue, void> {
	static void write(Writer &w, const rcl_interfaces::msg::ParameterValue &m)
	{
		Codec<uint8_t>::write(w, m.type);
		Codec<bool>::write(w, m.bool_value);
		Codec<int64_t>::write(w, m.integer_value);
		Codec<double>::write(w, m.double_value);
		Codec<std::string>::write(w, m.string_value);
		Codec<std::vector<uint8_t>>::write(w, m.byte_array_value);
		Codec<std::vector<bool>>::write(w, m.bool_array_value);
		Codec<std::vector<int64_t>>::write(w, m.integer_array_value);
		Codec<std::vector<double>>::write(w, m.double_array_value);
		Codec<std::vector<std::string>>::write(w, m.string_array_value);
	}

	static bool read(Reader &r, rcl_interfaces::msg::ParameterValue &m)
	{
		if (!Codec<uint8_t>::read(r, m.type)) {
			return false;
		}
		if (!Codec<bool>::read(r, m.bool_value)) {
			return false;
		}
		if (!Codec<int64_t>::read(r, m.integer_value)) {
			return false;
		}
		if (!Codec<double>::read(r, m.double_value)) {
			return false;
		}
		if (!Codec<std::string>::read(r, m.string_value)) {
			return false;
		}
		if (!Codec<std::vector<uint8_t>>::read(r, m.byte_array_value)) {
			return false;
		}
		if (!Codec<std::vector<bool>>::read(r, m.bool_array_value)) {
			return false;
		}
		if (!Codec<std::vector<int64_t>>::read(r, m.integer_array_value)) {
			return false;
		}
		if (!Codec<std::vector<double>>::read(r, m.double_array_value)) {
			return false;
		}
		if (!Codec<std::vector<std::string>>::read(r, m.string_array_value)) {
			return false;
		}
		return true;
	}
};

} // namespace cdr
} // namespace mros_z

#endif /* RCL_INTERFACES_MSG_PARAMETER_VALUE_HPP_ */
