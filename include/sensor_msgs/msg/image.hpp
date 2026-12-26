// 自動生成: tools/mros_z_gen.py（interfaces/msgs/sensor_msgs/msg/Image.msg）。手で編集しない
#ifndef SENSOR_MSGS_MSG_IMAGE_HPP_
#define SENSOR_MSGS_MSG_IMAGE_HPP_

#include <cstdint>
#include <string>
#include <vector>

#include "mros_z/cdr.hpp"
#include "mros_z/message_info.hpp"
#include "std_msgs/msg/header.hpp"

namespace sensor_msgs {
namespace msg {

struct Image {
	std_msgs::msg::Header header{};
	uint32_t height{};
	uint32_t width{};
	std::string encoding{};
	uint8_t is_bigendian{};
	uint32_t step{};
	std::vector<uint8_t> data{};
};

} // namespace msg
} // namespace sensor_msgs

namespace mros_z {

template <>
struct Info<sensor_msgs::msg::Image> {
	static constexpr const char *type_name = "sensor_msgs::msg::dds_::Image_";
	static constexpr const char *type_hash = "RIHS01_d31d41a9a4c4bc8eae9be757b0beed306564f7526c88ea6a4588fb9582527d47";
};

namespace cdr {

template <>
struct Codec<sensor_msgs::msg::Image, void> {
	static void write(Writer &w, const sensor_msgs::msg::Image &m)
	{
		Codec<std_msgs::msg::Header>::write(w, m.header);
		Codec<uint32_t>::write(w, m.height);
		Codec<uint32_t>::write(w, m.width);
		Codec<std::string>::write(w, m.encoding);
		Codec<uint8_t>::write(w, m.is_bigendian);
		Codec<uint32_t>::write(w, m.step);
		Codec<std::vector<uint8_t>>::write(w, m.data);
	}

	static bool read(Reader &r, sensor_msgs::msg::Image &m)
	{
		if (!Codec<std_msgs::msg::Header>::read(r, m.header)) {
			return false;
		}
		if (!Codec<uint32_t>::read(r, m.height)) {
			return false;
		}
		if (!Codec<uint32_t>::read(r, m.width)) {
			return false;
		}
		if (!Codec<std::string>::read(r, m.encoding)) {
			return false;
		}
		if (!Codec<uint8_t>::read(r, m.is_bigendian)) {
			return false;
		}
		if (!Codec<uint32_t>::read(r, m.step)) {
			return false;
		}
		if (!Codec<std::vector<uint8_t>>::read(r, m.data)) {
			return false;
		}
		return true;
	}
};

} // namespace cdr
} // namespace mros_z

#endif /* SENSOR_MSGS_MSG_IMAGE_HPP_ */
