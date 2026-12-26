// 自動生成: tools/mros_z_gen.py（interfaces/msgs/geometry_msgs/msg/Point.msg）。手で編集しない
#ifndef GEOMETRY_MSGS_MSG_POINT_HPP_
#define GEOMETRY_MSGS_MSG_POINT_HPP_

#include <cstdint>
#include <string>
#include <vector>

#include "mros_z/cdr.hpp"
#include "mros_z/message_info.hpp"

namespace geometry_msgs {
namespace msg {

struct Point {
	double x{};
	double y{};
	double z{};
};

} // namespace msg
} // namespace geometry_msgs

namespace mros_z {

template <>
struct Info<geometry_msgs::msg::Point> {
	static constexpr const char *type_name = "geometry_msgs::msg::dds_::Point_";
	static constexpr const char *type_hash = "RIHS01_6963084842a9b04494d6b2941d11444708d892da2f4b09843b9c43f42a7f6881";
};

namespace cdr {

template <>
struct Codec<geometry_msgs::msg::Point, void> {
	static void write(Writer &w, const geometry_msgs::msg::Point &m)
	{
		Codec<double>::write(w, m.x);
		Codec<double>::write(w, m.y);
		Codec<double>::write(w, m.z);
	}

	static bool read(Reader &r, geometry_msgs::msg::Point &m)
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

#endif /* GEOMETRY_MSGS_MSG_POINT_HPP_ */
