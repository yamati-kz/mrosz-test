// 自動生成: tools/mros_z_gen.py（interfaces/msgs/rcl_interfaces/msg/SetParametersResult.msg）。手で編集しない
#ifndef RCL_INTERFACES_MSG_SET_PARAMETERS_RESULT_HPP_
#define RCL_INTERFACES_MSG_SET_PARAMETERS_RESULT_HPP_

#include <cstdint>
#include <string>
#include <vector>

#include "mros_z/cdr.hpp"
#include "mros_z/message_info.hpp"

namespace rcl_interfaces {
namespace msg {

struct SetParametersResult {
	bool successful{};
	std::string reason{};
};

} // namespace msg
} // namespace rcl_interfaces

namespace mros_z {

template <>
struct Info<rcl_interfaces::msg::SetParametersResult> {
	static constexpr const char *type_name = "rcl_interfaces::msg::dds_::SetParametersResult_";
	static constexpr const char *type_hash = "RIHS01_cfcc0fb0371ee5159b403960ef4300f8f9d2f1fd6117c8666b7f9654d528a9b1";
};

namespace cdr {

template <>
struct Codec<rcl_interfaces::msg::SetParametersResult, void> {
	static void write(Writer &w, const rcl_interfaces::msg::SetParametersResult &m)
	{
		Codec<bool>::write(w, m.successful);
		Codec<std::string>::write(w, m.reason);
	}

	static bool read(Reader &r, rcl_interfaces::msg::SetParametersResult &m)
	{
		if (!Codec<bool>::read(r, m.successful)) {
			return false;
		}
		if (!Codec<std::string>::read(r, m.reason)) {
			return false;
		}
		return true;
	}
};

} // namespace cdr
} // namespace mros_z

#endif /* RCL_INTERFACES_MSG_SET_PARAMETERS_RESULT_HPP_ */
