// 自動生成: tools/mros_z_gen.py（interfaces/actions/example_interfaces/action/Fibonacci.action）。手で編集しない
#ifndef EXAMPLE_INTERFACES_ACTION_FIBONACCI_HPP_
#define EXAMPLE_INTERFACES_ACTION_FIBONACCI_HPP_

#include <cstdint>
#include <string>
#include <vector>

#include "mros_z/cdr.hpp"
#include "mros_z/message_info.hpp"

namespace example_interfaces {
namespace action {

struct Fibonacci {
	struct Goal {
		int32_t order{};
	};
	struct Result {
		std::vector<int32_t> sequence{};
	};
	struct Feedback {
		std::vector<int32_t> sequence{};
	};
};

} // namespace action
} // namespace example_interfaces

namespace mros_z {

template <>
struct ActionInfo<example_interfaces::action::Fibonacci> {
	static constexpr const char *send_goal_type_name = "example_interfaces::action::dds_::Fibonacci_SendGoal_";
	static constexpr const char *send_goal_type_hash = "RIHS01_d1a57fb2a4afe8c21e34fb10db206f16ce6729b28531141472df92277c55b557";
	static constexpr const char *get_result_type_name = "example_interfaces::action::dds_::Fibonacci_GetResult_";
	static constexpr const char *get_result_type_hash = "RIHS01_1b0de0d5d29dc955d92f546706568428632771db13ec84c15ec1c1a59f424a57";
	static constexpr const char *feedback_type_name = "example_interfaces::action::dds_::Fibonacci_FeedbackMessage_";
	static constexpr const char *feedback_type_hash = "RIHS01_c1de71afd52e49a89c53d8262366884185bc0a02f78ce051c4e46b0a7fe59bb2";
};

namespace cdr {

template <>
struct Codec<example_interfaces::action::Fibonacci::Goal, void> {
	static void write(Writer &w, const example_interfaces::action::Fibonacci::Goal &m)
	{
		Codec<int32_t>::write(w, m.order);
	}

	static bool read(Reader &r, example_interfaces::action::Fibonacci::Goal &m)
	{
		if (!Codec<int32_t>::read(r, m.order)) {
			return false;
		}
		return true;
	}
};

template <>
struct Codec<example_interfaces::action::Fibonacci::Result, void> {
	static void write(Writer &w, const example_interfaces::action::Fibonacci::Result &m)
	{
		Codec<std::vector<int32_t>>::write(w, m.sequence);
	}

	static bool read(Reader &r, example_interfaces::action::Fibonacci::Result &m)
	{
		if (!Codec<std::vector<int32_t>>::read(r, m.sequence)) {
			return false;
		}
		return true;
	}
};

template <>
struct Codec<example_interfaces::action::Fibonacci::Feedback, void> {
	static void write(Writer &w, const example_interfaces::action::Fibonacci::Feedback &m)
	{
		Codec<std::vector<int32_t>>::write(w, m.sequence);
	}

	static bool read(Reader &r, example_interfaces::action::Fibonacci::Feedback &m)
	{
		if (!Codec<std::vector<int32_t>>::read(r, m.sequence)) {
			return false;
		}
		return true;
	}
};

} // namespace cdr
} // namespace mros_z

#endif /* EXAMPLE_INTERFACES_ACTION_FIBONACCI_HPP_ */
