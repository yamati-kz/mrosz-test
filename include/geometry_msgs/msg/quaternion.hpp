// 自動生成: tools/mros_z_gen.py（interfaces/msgs/geometry_msgs/msg/Quaternion.msg）。手で編集しない
#ifndef GEOMETRY_MSGS_MSG_QUATERNION_HPP_
#define GEOMETRY_MSGS_MSG_QUATERNION_HPP_

#include <cstdint>
#include <string>
#include <vector>

#include "mros_z/cdr.hpp"
#include "mros_z/message_info.hpp"

namespace geometry_msgs {
namespace msg {

struct Quaternion {
	double x{0};
	double y{0};
	double z{0};
	double w{1};
};

} // namespace msg
} // namespace geometry_msgs

namespace mros_z {

template <>
struct Info<geometry_msgs::msg::Quaternion> {
	static constexpr const char *type_name = "geometry_msgs::msg::dds_::Quaternion_";
	static constexpr const char *type_hash = "RIHS01_8a765f66778c8ff7c8ab94afcc590a2ed5325a1d9a076ffff38fbce36f458684";
};

namespace cdr {

template <>
struct Codec<geometry_msgs::msg::Quaternion, void> {
	static void write(Writer &w, const geometry_msgs::msg::Quaternion &m)
	{
		Codec<double>::write(w, m.x);
		Codec<double>::write(w, m.y);
		Codec<double>::write(w, m.z);
		Codec<double>::write(w, m.w);
	}

	static bool read(Reader &r, geometry_msgs::msg::Quaternion &m)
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
		if (!Codec<double>::read(r, m.w)) {
			return false;
		}
		return true;
	}
};

} // namespace cdr
} // namespace mros_z

#endif /* GEOMETRY_MSGS_MSG_QUATERNION_HPP_ */
