// 自動生成: tools/mros_z_gen.py（interfaces/msgs/geometry_msgs/msg/Twist.msg）。手で編集しない
#ifndef GEOMETRY_MSGS_MSG_TWIST_HPP_
#define GEOMETRY_MSGS_MSG_TWIST_HPP_

#include <cstdint>
#include <string>
#include <vector>

#include "mros_z/cdr.hpp"
#include "mros_z/message_info.hpp"
#include "geometry_msgs/msg/vector3.hpp"

namespace geometry_msgs {
namespace msg {

struct Twist {
	geometry_msgs::msg::Vector3 linear{};
	geometry_msgs::msg::Vector3 angular{};
};

} // namespace msg
} // namespace geometry_msgs

namespace mros_z {

template <>
struct Info<geometry_msgs::msg::Twist> {
	static constexpr const char *type_name = "geometry_msgs::msg::dds_::Twist_";
	static constexpr const char *type_hash = "RIHS01_9c45bf16fe0983d80e3cfe750d6835843d265a9a6c46bd2e609fcddde6fb8d2a";
};

namespace cdr {

template <>
struct Codec<geometry_msgs::msg::Twist, void> {
	static void write(Writer &w, const geometry_msgs::msg::Twist &m)
	{
		Codec<geometry_msgs::msg::Vector3>::write(w, m.linear);
		Codec<geometry_msgs::msg::Vector3>::write(w, m.angular);
	}

	static bool read(Reader &r, geometry_msgs::msg::Twist &m)
	{
		if (!Codec<geometry_msgs::msg::Vector3>::read(r, m.linear)) {
			return false;
		}
		if (!Codec<geometry_msgs::msg::Vector3>::read(r, m.angular)) {
			return false;
		}
		return true;
	}
};

} // namespace cdr
} // namespace mros_z

#endif /* GEOMETRY_MSGS_MSG_TWIST_HPP_ */
