// 自動生成: tools/mros_z_gen.py（interfaces/srvs/action_msgs/srv/CancelGoal.srv）。手で編集しない
#ifndef ACTION_MSGS_SRV_CANCEL_GOAL_HPP_
#define ACTION_MSGS_SRV_CANCEL_GOAL_HPP_

#include <cstdint>
#include <string>
#include <vector>

#include "mros_z/cdr.hpp"
#include "mros_z/message_info.hpp"
#include "action_msgs/msg/goal_info.hpp"

namespace action_msgs {
namespace srv {

struct CancelGoal {
	struct Request {
		action_msgs::msg::GoalInfo goal_info{};
	};
	struct Response {
		int8_t return_code{};
		std::vector<action_msgs::msg::GoalInfo> goals_canceling{};
		static constexpr int8_t ERROR_NONE = 0;
		static constexpr int8_t ERROR_REJECTED = 1;
		static constexpr int8_t ERROR_UNKNOWN_GOAL_ID = 2;
		static constexpr int8_t ERROR_GOAL_TERMINATED = 3;
	};
};

} // namespace srv
} // namespace action_msgs

namespace mros_z {

template <>
struct ServiceInfo<action_msgs::srv::CancelGoal> {
	static constexpr const char *type_name = "action_msgs::srv::dds_::CancelGoal_";
	static constexpr const char *type_hash = "RIHS01_573d8b0a534451d7bc2ac8c5ffde8ac14b8593b7001175d0cd6516dcbeb8689a";
};

namespace cdr {

template <>
struct Codec<action_msgs::srv::CancelGoal::Request, void> {
	static void write(Writer &w, const action_msgs::srv::CancelGoal::Request &m)
	{
		Codec<action_msgs::msg::GoalInfo>::write(w, m.goal_info);
	}

	static bool read(Reader &r, action_msgs::srv::CancelGoal::Request &m)
	{
		if (!Codec<action_msgs::msg::GoalInfo>::read(r, m.goal_info)) {
			return false;
		}
		return true;
	}
};

template <>
struct Codec<action_msgs::srv::CancelGoal::Response, void> {
	static void write(Writer &w, const action_msgs::srv::CancelGoal::Response &m)
	{
		Codec<int8_t>::write(w, m.return_code);
		Codec<std::vector<action_msgs::msg::GoalInfo>>::write(w, m.goals_canceling);
	}

	static bool read(Reader &r, action_msgs::srv::CancelGoal::Response &m)
	{
		if (!Codec<int8_t>::read(r, m.return_code)) {
			return false;
		}
		if (!Codec<std::vector<action_msgs::msg::GoalInfo>>::read(r, m.goals_canceling)) {
			return false;
		}
		return true;
	}
};

} // namespace cdr
} // namespace mros_z

#endif /* ACTION_MSGS_SRV_CANCEL_GOAL_HPP_ */
