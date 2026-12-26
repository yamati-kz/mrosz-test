// 自動生成: tools/mros_z_gen.py（interfaces/msgs/geometry_msgs/msg/Vector3.msg）。手で編集しない
#ifndef GEOMETRY_MSGS_MSG_VECTOR3_HPP_
#define GEOMETRY_MSGS_MSG_VECTOR3_HPP_

#include <cstdint>
#include <string>
#include <vector>

#include "mros_z/cdr.hpp"
#include "mros_z/message_info.hpp"

namespace geometry_msgs {
namespace msg {

struct Vector3 {
	double x{};
	double y{};
	double z{};
};

} // namespace msg
} // namespace geometry_msgs

namespace mros_z {

template <>
struct Info<geometry_msgs::msg::Vector3> {
	static constexpr const char *type_name = "geometry_msgs::msg::dds_::Vector3_";
	static constexpr const char *type_hash = "RIHS01_cc12fe83e4c02719f1ce8070bfd14aecd40f75a96696a67a2a1f37f7dbb0765d";
};

namespace cdr {

template <>
struct Codec<geometry_msgs::msg::Vector3, void> {
	static void write(Writer &w, const geometry_msgs::msg::Vector3 &m)
	{
		Codec<double>::write(w, m.x);
		Codec<double>::write(w, m.y);
		Codec<double>::write(w, m.z);
	}

	static bool read(Reader &r, geometry_msgs::msg::Vector3 &m)
	{
		if (!Codec<double>::read(r, m.x)) {
			return false;
		}
		if (!Codec<double>::read(r, m.y)) {
			return false;
		}
		if (!Codec<double>::read(r, m.z)) {
			return false;
		}
		return true;
	}
};

} // namespace cdr
} // namespace mros_z

#endif /* GEOMETRY_MSGS_MSG_VECTOR3_HPP_ */
