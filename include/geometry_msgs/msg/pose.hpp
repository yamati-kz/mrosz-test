// 自動生成: tools/mros_z_gen.py（interfaces/msgs/geometry_msgs/msg/Pose.msg）。手で編集しない
#ifndef GEOMETRY_MSGS_MSG_POSE_HPP_
#define GEOMETRY_MSGS_MSG_POSE_HPP_

#include <cstdint>
#include <string>
#include <vector>

#include "mros_z/cdr.hpp"
#include "mros_z/message_info.hpp"
#include "geometry_msgs/msg/point.hpp"
#include "geometry_msgs/msg/quaternion.hpp"

namespace geometry_msgs {
namespace msg {

struct Pose {
	geometry_msgs::msg::Point position{};
	geometry_msgs::msg::Quaternion orientation{};
};

} // namespace msg
} // namespace geometry_msgs

namespace mros_z {

template <>
struct Info<geometry_msgs::msg::Pose> {
	static constexpr const char *type_name = "geometry_msgs::msg::dds_::Pose_";
	static constexpr const char *type_hash = "RIHS01_d501954e9476cea2996984e812054b68026ae0bfae789d9a10b23daf35cc90fa";
};

namespace cdr {

template <>
struct Codec<geometry_msgs::msg::Pose, void> {
	static void write(Writer &w, const geometry_msgs::msg::Pose &m)
	{
		Codec<geometry_msgs::msg::Point>::write(w, m.position);
		Codec<geometry_msgs::msg::Quaternion>::write(w, m.orientation);
	}

	static bool read(Reader &r, geometry_msgs::msg::Pose &m)
	{
		if (!Codec<geometry_msgs::msg::Point>::read(r, m.position)) {
			return false;
		}
		if (!Codec<geometry_msgs::msg::Quaternion>::read(r, m.orientation)) {
			return false;
		}
		return true;
	}
};

} // namespace cdr
} // namespace mros_z

#endif /* GEOMETRY_MSGS_MSG_POSE_HPP_ */
