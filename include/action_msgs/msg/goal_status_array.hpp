// 自動生成: tools/mros_z_gen.py（interfaces/msgs/action_msgs/msg/GoalStatusArray.msg）。手で編集しない
#ifndef ACTION_MSGS_MSG_GOAL_STATUS_ARRAY_HPP_
#define ACTION_MSGS_MSG_GOAL_STATUS_ARRAY_HPP_

#include <cstdint>
#include <string>
#include <vector>

#include "mros_z/cdr.hpp"
#include "mros_z/message_info.hpp"
#include "action_msgs/msg/goal_status.hpp"

namespace action_msgs {
namespace msg {

struct GoalStatusArray {
	std::vector<action_msgs::msg::GoalStatus> status_list{};
};

} // namespace msg
} // namespace action_msgs

namespace mros_z {

template <>
struct Info<action_msgs::msg::GoalStatusArray> {
	static constexpr const char *type_name = "action_msgs::msg::dds_::GoalStatusArray_";
	static constexpr const char *type_hash = "RIHS01_6c1684b00f177d37438febe6e709fc4e2b0d4248dca4854946f9ed8b30cda83e";
};

namespace cdr {

template <>
struct Codec<action_msgs::msg::GoalStatusArray, void> {
	static void write(Writer &w, const action_msgs::msg::GoalStatusArray &m)
	{
		Codec<std::vector<action_msgs::msg::GoalStatus>>::write(w, m.status_list);
	}

	static bool read(Reader &r, action_msgs::msg::GoalStatusArray &m)
	{
		if (!Codec<std::vector<action_msgs::msg::GoalStatus>>::read(r, m.status_list)) {
			return false;
		}
		return true;
	}
};

} // namespace cdr
} // namespace mros_z

#endif /* ACTION_MSGS_MSG_GOAL_STATUS_ARRAY_HPP_ */
