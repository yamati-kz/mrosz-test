// 自動生成: tools/mros_z_gen.py（interfaces/msgs/rcl_interfaces/msg/ListParametersResult.msg）。手で編集しない
#ifndef RCL_INTERFACES_MSG_LIST_PARAMETERS_RESULT_HPP_
#define RCL_INTERFACES_MSG_LIST_PARAMETERS_RESULT_HPP_

#include <cstdint>
#include <string>
#include <vector>

#include "mros_z/cdr.hpp"
#include "mros_z/message_info.hpp"

namespace rcl_interfaces {
namespace msg {

struct ListParametersResult {
	std::vector<std::string> names{};
	std::vector<std::string> prefixes{};
};

} // namespace msg
} // namespace rcl_interfaces

namespace mros_z {

template <>
struct Info<rcl_interfaces::msg::ListParametersResult> {
	static constexpr const char *type_name = "rcl_interfaces::msg::dds_::ListParametersResult_";
	static constexpr const char *type_hash = "RIHS01_237ae3428413dcbcfb452b510c42355f3a2b021dc091afa3e18526d57022f1cd";
};

namespace cdr {

template <>
struct Codec<rcl_interfaces::msg::ListParametersResult, void> {
	static void write(Writer &w, const rcl_interfaces::msg::ListParametersResult &m)
	{
		Codec<std::vector<std::string>>::write(w, m.names);
		Codec<std::vector<std::string>>::write(w, m.prefixes);
	}

	static bool read(Reader &r, rcl_interfaces::msg::ListParametersResult &m)
	{
		if (!Codec<std::vector<std::string>>::read(r, m.names)) {
			return false;
		}
		if (!Codec<std::vector<std::string>>::read(r, m.prefixes)) {
			return false;
		}
		return true;
	}
};

} // namespace cdr
} // namespace mros_z

#endif /* RCL_INTERFACES_MSG_LIST_PARAMETERS_RESULT_HPP_ */
