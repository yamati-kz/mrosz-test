// 自動生成: tools/mros_z_gen.py（interfaces/msgs/std_msgs/msg/Float64.msg）。手で編集しない
#ifndef STD_MSGS_MSG_FLOAT64_HPP_
#define STD_MSGS_MSG_FLOAT64_HPP_

#include <cstdint>
#include <string>
#include <vector>

#include "mros_z/cdr.hpp"
#include "mros_z/message_info.hpp"

namespace std_msgs {
namespace msg {

struct Float64 {
	double data{};
};

} // namespace msg
} // namespace std_msgs

namespace mros_z {

template <>
struct Info<std_msgs::msg::Float64> {
	static constexpr const char *type_name = "std_msgs::msg::dds_::Float64_";
	static constexpr const char *type_hash = "RIHS01_705ba9c3d1a09df43737eb67095534de36fd426c0587779bda2bc51fe790182a";
};

namespace cdr {

template <>
struct Codec<std_msgs::msg::Float64, void> {
	static void write(Writer &w, const std_msgs::msg::Float64 &m)
	{
		Codec<double>::write(w, m.data);
	}

	static bool read(Reader &r, std_msgs::msg::Float64 &m)
	{
		if (!Codec<double>::read(r, m.data)) {
			return false;
		}
		return true;
	}
};

} // namespace cdr
} // namespace mros_z

#endif /* STD_MSGS_MSG_FLOAT64_HPP_ */
