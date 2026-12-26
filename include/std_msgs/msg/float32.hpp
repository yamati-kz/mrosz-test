// 自動生成: tools/mros_z_gen.py（interfaces/msgs/std_msgs/msg/Float32.msg）。手で編集しない
#ifndef STD_MSGS_MSG_FLOAT32_HPP_
#define STD_MSGS_MSG_FLOAT32_HPP_

#include <cstdint>
#include <string>
#include <vector>

#include "mros_z/cdr.hpp"
#include "mros_z/message_info.hpp"

namespace std_msgs {
namespace msg {

struct Float32 {
	float data{};
};

} // namespace msg
} // namespace std_msgs

namespace mros_z {

template <>
struct Info<std_msgs::msg::Float32> {
	static constexpr const char *type_name = "std_msgs::msg::dds_::Float32_";
	static constexpr const char *type_hash = "RIHS01_7170d3d8f841f7be3172ce5f4f59f3a4d7f63b0447e8b33327601ad64d83d6e2";
};

namespace cdr {

template <>
struct Codec<std_msgs::msg::Float32, void> {
	static void write(Writer &w, const std_msgs::msg::Float32 &m)
	{
		Codec<float>::write(w, m.data);
	}

	static bool read(Reader &r, std_msgs::msg::Float32 &m)
	{
		if (!Codec<float>::read(r, m.data)) {
			return false;
		}
		return true;
	}
};

} // namespace cdr
} // namespace mros_z

#endif /* STD_MSGS_MSG_FLOAT32_HPP_ */
