/* rclcpp 互換: Parameter (#18) */
#ifndef RCLCPP_PARAMETER_HPP_
#define RCLCPP_PARAMETER_HPP_

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "rcl_interfaces/msg/parameter.hpp"
#include "rclcpp/parameter_value.hpp"

namespace rclcpp {

class Parameter {
public:
	Parameter() = default;

	Parameter(const std::string &name, const ParameterValue &value) : name_(name), value_(value) {}

	template <typename ValueT>
	Parameter(const std::string &name, ValueT value) : name_(name), value_(ParameterValue(value))
	{
	}

	const std::string &get_name() const { return name_; }

	ParameterType get_type() const { return value_.get_type(); }

	std::string get_type_name() const { return to_string(value_.get_type()); }

	const ParameterValue &get_parameter_value() const { return value_; }

	rcl_interfaces::msg::ParameterValue get_value_message() const { return value_.to_value_msg(); }

	template <typename T>
	const T &get_value() const
	{
		return value_.get<T>();
	}

	/* 型が違うときは、既定値（rclcpp は例外を投げる） */
	bool as_bool() const { return value_.get<bool>(); }
	int64_t as_int() const { return value_.get<int64_t>(); }
	double as_double() const { return value_.get<double>(); }
	const std::string &as_string() const { return value_.get<std::string>(); }
	const std::vector<uint8_t> &as_byte_array() const { return value_.get<std::vector<uint8_t>>(); }
	const std::vector<bool> &as_bool_array() const { return value_.get<std::vector<bool>>(); }
	const std::vector<int64_t> &as_integer_array() const
	{
		return value_.get<std::vector<int64_t>>();
	}
	const std::vector<double> &as_double_array() const { return value_.get<std::vector<double>>(); }
	const std::vector<std::string> &as_string_array() const
	{
		return value_.get<std::vector<std::string>>();
	}

	rcl_interfaces::msg::Parameter to_parameter_msg() const
	{
		rcl_interfaces::msg::Parameter msg;

		msg.name = name_;
		msg.value = value_.to_value_msg();
		return msg;
	}

	static Parameter from_parameter_msg(const rcl_interfaces::msg::Parameter &msg)
	{
		return Parameter(msg.name, ParameterValue(msg.value));
	}

private:
	std::string name_;
	ParameterValue value_;
};

} // namespace rclcpp

#endif /* RCLCPP_PARAMETER_HPP_ */
