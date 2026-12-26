// 自動生成: tools/mros_z_gen.py（interfaces/msgs/action_msgs/msg/GoalStatus.msg）。手で編集しない
#ifndef ACTION_MSGS_MSG_GOAL_STATUS_HPP_
#define ACTION_MSGS_MSG_GOAL_STATUS_HPP_

#include <cstdint>
#include <string>
#include <vector>

#include "mros_z/cdr.hpp"
#include "mros_z/message_info.hpp"
#include "action_msgs/msg/goal_info.hpp"

namespace action_msgs {
namespace msg {

struct GoalStatus {
	action_msgs::msg::GoalInfo goal_info{};
	int8_t status{};
	static constexpr int8_t STATUS_UNKNOWN = 0;
	static constexpr int8_t STATUS_ACCEPTED = 1;
	static constexpr int8_t STATUS_EXECUTING = 2;
	static constexpr int8_t STATUS_CANCELING = 3;
	static constexpr int8_t STATUS_SUCCEEDED = 4;
	static constexpr int8_t STATUS_CANCELED = 5;
	static constexpr int8_t STATUS_ABORTED = 6;
};

} // namespace msg
} // namespace action_msgs

namespace mros_z {

template <>
struct Info<action_msgs::msg::GoalStatus> {
	static constexpr const char *type_name = "action_msgs::msg::dds_::GoalStatus_";
	static constexpr const char *type_hash = "RIHS01_32f4cfd717735d17657e1178f24431c1ce996c878c515230f6c5b3476819dbb9";
};

namespace cdr {

template <>
struct Codec<action_msgs::msg::GoalStatus, void> {
	static void write(Writer &w, const action_msgs::msg::GoalStatus &m)
	{
		Codec<action_msgs::msg::GoalInfo>::write(w, m.goal_info);
		Codec<int8_t>::write(w, m.status);
	}

	static bool read(Reader &r, action_msgs::msg::GoalStatus &m)
	{
		if (!Codec<action_msgs::msg::GoalInfo>::read(r, m.goal_info)) {
			return false;
		}
		if (!Codec<int8_t>::read(r, m.status)) {
			return false;
		}
		return true;
	}
};

} // namespace cdr
} // namespace mros_z

#endif /* ACTION_MSGS_MSG_GOAL_STATUS_HPP_ */
