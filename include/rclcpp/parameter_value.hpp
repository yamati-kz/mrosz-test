/*
 * rclcpp 互換: ParameterType と ParameterValue (#18)
 * 中身は rcl_interfaces/msg/ParameterValue（Parameter Services でそのまま送る形）。
 */
#ifndef RCLCPP_PARAMETER_VALUE_HPP_
#define RCLCPP_PARAMETER_VALUE_HPP_

#include <cstdint>
#include <string>
#include <type_traits>
#include <vector>

#include "rcl_interfaces/msg/parameter_type.hpp"
#include "rcl_interfaces/msg/parameter_value.hpp"

namespace rclcpp {

enum class ParameterType : uint8_t {
	PARAMETER_NOT_SET = rcl_interfaces::msg::ParameterType::PARAMETER_NOT_SET,
	PARAMETER_BOOL = rcl_interfaces::msg::ParameterType::PARAMETER_BOOL,
	PARAMETER_INTEGER = rcl_interfaces::msg::ParameterType::PARAMETER_INTEGER,
	PARAMETER_DOUBLE = rcl_interfaces::msg::ParameterType::PARAMETER_DOUBLE,
	PARAMETER_STRING = rcl_interfaces::msg::ParameterType::PARAMETER_STRING,
	PARAMETER_BYTE_ARRAY = rcl_interfaces::msg::ParameterType::PARAMETER_BYTE_ARRAY,
	PARAMETER_BOOL_ARRAY = rcl_interfaces::msg::ParameterType::PARAMETER_BOOL_ARRAY,
	PARAMETER_INTEGER_ARRAY = rcl_interfaces::msg::ParameterType::PARAMETER_INTEGER_ARRAY,
	PARAMETER_DOUBLE_ARRAY = rcl_interfaces::msg::ParameterType::PARAMETER_DOUBLE_ARRAY,
	PARAMETER_STRING_ARRAY = rcl_interfaces::msg::ParameterType::PARAMETER_STRING_ARRAY,
};

inline const char *to_string(ParameterType type)
{
	switch (type) {
	case ParameterType::PARAMETER_NOT_SET:
		return "not set";
	case ParameterType::PARAMETER_BOOL:
		return "bool";
	case ParameterType::PARAMETER_INTEGER:
		return "integer";
	case ParameterType::PARAMETER_DOUBLE:
		return "double";
	case ParameterType::PARAMETER_STRING:
		return "string";
	case ParameterType::PARAMETER_BYTE_ARRAY:
		return "byte_array";
	case ParameterType::PARAMETER_BOOL_ARRAY:
		return "bool_array";
	case ParameterType::PARAMETER_INTEGER_ARRAY:
		return "integer_array";
	case ParameterType::PARAMETER_DOUBLE_ARRAY:
		return "double_array";
	case ParameterType::PARAMETER_STRING_ARRAY:
		return "string_array";
	}
	return "unknown";
}

class ParameterValue {
public:
	ParameterValue() = default;

	explicit ParameterValue(const rcl_interfaces::msg::ParameterValue &msg) : value_(msg) {}

	explicit ParameterValue(bool v) { set(ParameterType::PARAMETER_BOOL); value_.bool_value = v; }

	explicit ParameterValue(int v) : ParameterValue(static_cast<int64_t>(v)) {}

	explicit ParameterValue(int64_t v)
	{
		set(ParameterType::PARAMETER_INTEGER);
		value_.integer_value = v;
	}

	explicit ParameterValue(float v) : ParameterValue(static_cast<double>(v)) {}

	explicit ParameterValue(double v)
	{
		set(ParameterType::PARAMETER_DOUBLE);
		value_.double_value = v;
	}

	explicit ParameterValue(const char *v) : ParameterValue(std::string(v)) {}

	explicit ParameterValue(const std::string &v)
	{
		set(ParameterType::PARAMETER_STRING);
		value_.string_value = v;
	}

	explicit ParameterValue(const std::vector<uint8_t> &v)
	{
		set(ParameterType::PARAMETER_BYTE_ARRAY);
		value_.byte_array_value = v;
	}

	explicit ParameterValue(const std::vector<bool> &v)
	{
		set(ParameterType::PARAMETER_BOOL_ARRAY);
		value_.bool_array_value = v;
	}

	explicit ParameterValue(const std::vector<int64_t> &v)
	{
		set(ParameterType::PARAMETER_INTEGER_ARRAY);
		value_.integer_array_value = v;
	}

	explicit ParameterValue(const std::vector<double> &v)
	{
		set(ParameterType::PARAMETER_DOUBLE_ARRAY);
		value_.double_array_value = v;
	}

	explicit ParameterValue(const std::vector<std::string> &v)
	{
		set(ParameterType::PARAMETER_STRING_ARRAY);
		value_.string_array_value = v;
	}

	ParameterType get_type() const { return static_cast<ParameterType>(value_.type); }

	const rcl_interfaces::msg::ParameterValue &to_value_msg() const { return value_; }

	/*
	 * 型が合わないときの値は、既定値（rclcpp は例外を投げるが、例外は使わない）。
	 * 型は get_type() で先に確かめること。
	 */
	template <typename T>
	const T &get() const
	{
		if constexpr (std::is_same_v<T, bool>) {
			return value_.bool_value;
		} else if constexpr (std::is_same_v<T, int64_t>) {
			return value_.integer_value;
		} else if constexpr (std::is_same_v<T, double>) {
			return value_.double_value;
		} else if constexpr (std::is_same_v<T, std::string>) {
			return value_.string_value;
		} else if constexpr (std::is_same_v<T, std::vector<uint8_t>>) {
			return value_.byte_array_value;
		} else if constexpr (std::is_same_v<T, std::vector<bool>>) {
			return value_.bool_array_value;
		} else if constexpr (std::is_same_v<T, std::vector<int64_t>>) {
			return value_.integer_array_value;
		} else if constexpr (std::is_same_v<T, std::vector<double>>) {
			return value_.double_array_value;
		} else if constexpr (std::is_same_v<T, std::vector<std::string>>) {
			return value_.string_array_value;
		} else {
			static_assert(!sizeof(T *), "mros-z: このパラメータの型には対応していません");
		}
	}

	bool operator==(const ParameterValue &o) const
	{
		return value_.type == o.value_.type && value_.bool_value == o.value_.bool_value &&
		       value_.integer_value == o.value_.integer_value &&
		       value_.double_value == o.value_.double_value &&
		       value_.string_value == o.value_.string_value &&
		       value_.byte_array_value == o.value_.byte_array_value &&
		       value_.bool_array_value == o.value_.bool_array_value &&
		       value_.integer_array_value == o.value_.integer_array_value &&
		       value_.double_array_value == o.value_.double_array_value &&
		       value_.string_array_value == o.value_.string_array_value;
	}

	bool operator!=(const ParameterValue &o) const { return !(*this == o); }

private:
	void set(ParameterType t) { value_.type = static_cast<uint8_t>(t); }

	rcl_interfaces::msg::ParameterValue value_;
};

namespace detail {

/* int や float など、rclcpp が受け付ける型に変換して取り出す（保持しているのは int64_t と double） */
template <typename T>
T value_as(const ParameterValue &v)
{
	if constexpr (std::is_same_v<T, bool>) {
		return v.get<bool>();
	} else if constexpr (std::is_integral_v<T>) {
		return static_cast<T>(v.get<int64_t>());
	} else if constexpr (std::is_floating_point_v<T>) {
		return static_cast<T>(v.get<double>());
	} else {
		return v.get<T>();
	}
}

} // namespace detail
} // namespace rclcpp

#endif /* RCLCPP_PARAMETER_VALUE_HPP_ */
