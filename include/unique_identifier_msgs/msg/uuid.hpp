// 自動生成: tools/mros_z_gen.py（interfaces/msgs/unique_identifier_msgs/msg/UUID.msg）。手で編集しない
#ifndef UNIQUE_IDENTIFIER_MSGS_MSG_UUID_HPP_
#define UNIQUE_IDENTIFIER_MSGS_MSG_UUID_HPP_

#include <cstdint>
#include <string>
#include <vector>
#include <array>

#include "mros_z/cdr.hpp"
#include "mros_z/message_info.hpp"

namespace unique_identifier_msgs {
namespace msg {

struct UUID {
	std::array<uint8_t, 16> uuid{};
};

} // namespace msg
} // namespace unique_identifier_msgs

namespace mros_z {

template <>
struct Info<unique_identifier_msgs::msg::UUID> {
	static constexpr const char *type_name = "unique_identifier_msgs::msg::dds_::UUID_";
	static constexpr const char *type_hash = "RIHS01_1b8e8aca958cbea28fe6ef60bf6c19b683c97a9ef60bb34752067d0f2f7ab437";
};

namespace cdr {

template <>
struct Codec<unique_identifier_msgs::msg::UUID, void> {
	static void write(Writer &w, const unique_identifier_msgs::msg::UUID &m)
	{
		for (const auto &e : m.uuid) {
			Codec<std::decay_t<decltype(e)>>::write(w, e);
		}
	}

	static bool read(Reader &r, unique_identifier_msgs::msg::UUID &m)
	{
		for (auto &e : m.uuid) {
			if (!Codec<std::decay_t<decltype(e)>>::read(r, e)) {
				return false;
			}
		}
		return true;
	}
};

} // namespace cdr
} // namespace mros_z

#endif /* UNIQUE_IDENTIFIER_MSGS_MSG_UUID_HPP_ */
