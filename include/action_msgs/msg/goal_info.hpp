// 自動生成: tools/mros_z_gen.py（interfaces/msgs/action_msgs/msg/GoalInfo.msg）。手で編集しない
#ifndef ACTION_MSGS_MSG_GOAL_INFO_HPP_
#define ACTION_MSGS_MSG_GOAL_INFO_HPP_

#include <cstdint>
#include <string>
#include <vector>

#include "mros_z/cdr.hpp"
#include "mros_z/message_info.hpp"
#include "unique_identifier_msgs/msg/uuid.hpp"
#include "builtin_interfaces/msg/time.hpp"

namespace action_msgs {
namespace msg {

struct GoalInfo {
	unique_identifier_msgs::msg::UUID goal_id{};
	builtin_interfaces::msg::Time stamp{};
};

} // namespace msg
} // namespace action_msgs

namespace mros_z {

template <>
struct Info<action_msgs::msg::GoalInfo> {
	static constexpr const char *type_name = "action_msgs::msg::dds_::GoalInfo_";
	static constexpr const char *type_hash = "RIHS01_6398fe763154554353930716b225947f93b672f0fb2e49fdd01bb7a7e37933e9";
};

namespace cdr {

template <>
struct Codec<action_msgs::msg::GoalInfo, void> {
	static void write(Writer &w, const action_msgs::msg::GoalInfo &m)
	{
		Codec<unique_identifier_msgs::msg::UUID>::write(w, m.goal_id);
		Codec<builtin_interfaces::msg::Time>::write(w, m.stamp);
	}

	static bool read(Reader &r, action_msgs::msg::GoalInfo &m)
	{
		if (!Codec<unique_identifier_msgs::msg::UUID>::read(r, m.goal_id)) {
			return false;
		}
		if (!Codec<builtin_interfaces::msg::Time>::read(r, m.stamp)) {
			return false;
		}
		return true;
	}
};

} // namespace cdr
} // namespace mros_z

#endif /* ACTION_MSGS_MSG_GOAL_INFO_HPP_ */
