// 自動生成: tools/mros_z_gen.py（interfaces/msgs/example_interfaces/msg/WString.msg）。手で編集しない
#ifndef EXAMPLE_INTERFACES_MSG_W_STRING_HPP_
#define EXAMPLE_INTERFACES_MSG_W_STRING_HPP_

#include <cstdint>
#include <string>
#include <vector>

#include "mros_z/cdr.hpp"
#include "mros_z/message_info.hpp"

namespace example_interfaces {
namespace msg {

struct WString {
	std::u16string data{};
};

} // namespace msg
} // namespace example_interfaces

namespace mros_z {

template <>
struct Info<example_interfaces::msg::WString> {
	static constexpr const char *type_name = "example_interfaces::msg::dds_::WString_";
	static constexpr const char *type_hash = "RIHS01_32033e06d9dfe5468c5d6e1dc8b7a23c8910bad071cfd4e151a951d580e68dd8";
};

namespace cdr {

template <>
struct Codec<example_interfaces::msg::WString, void> {
	static void write(Writer &w, const example_interfaces::msg::WString &m)
	{
		Codec<std::u16string>::write(w, m.data);
	}

	static bool read(Reader &r, example_interfaces::msg::WString &m)
	{
		if (!Codec<std::u16string>::read(r, m.data)) {
			return false;
		}
		return true;
	}
};

} // namespace cdr
} // namespace mros_z

#endif /* EXAMPLE_INTERFACES_MSG_W_STRING_HPP_ */
