// 自動生成: tools/mros_z_gen.py（interfaces/msgs/sensor_msgs/msg/Imu.msg）。手で編集しない
#ifndef SENSOR_MSGS_MSG_IMU_HPP_
#define SENSOR_MSGS_MSG_IMU_HPP_

#include <cstdint>
#include <string>
#include <vector>
#include <array>

#include "mros_z/cdr.hpp"
#include "mros_z/message_info.hpp"
#include "std_msgs/msg/header.hpp"
#include "geometry_msgs/msg/quaternion.hpp"
#include "geometry_msgs/msg/vector3.hpp"

namespace sensor_msgs {
namespace msg {

struct Imu {
	std_msgs::msg::Header header{};
	geometry_msgs::msg::Quaternion orientation{};
	std::array<double, 9> orientation_covariance{};
	geometry_msgs::msg::Vector3 angular_velocity{};
	std::array<double, 9> angular_velocity_covariance{};
	geometry_msgs::msg::Vector3 linear_acceleration{};
	std::array<double, 9> linear_acceleration_covariance{};
};

} // namespace msg
} // namespace sensor_msgs

namespace mros_z {

template <>
struct Info<sensor_msgs::msg::Imu> {
	static constexpr const char *type_name = "sensor_msgs::msg::dds_::Imu_";
	static constexpr const char *type_hash = "RIHS01_7d9a00ff131080897a5ec7e26e315954b8eae3353c3f995c55faf71574000b5b";
};

namespace cdr {

template <>
struct Codec<sensor_msgs::msg::Imu, void> {
	static void write(Writer &w, const sensor_msgs::msg::Imu &m)
	{
		Codec<std_msgs::msg::Header>::write(w, m.header);
		Codec<geometry_msgs::msg::Quaternion>::write(w, m.orientation);
		for (const auto &e : m.orientation_covariance) {
			Codec<std::decay_t<decltype(e)>>::write(w, e);
		}
		Codec<geometry_msgs::msg::Vector3>::write(w, m.angular_velocity);
		for (const auto &e : m.angular_velocity_covariance) {
			Codec<std::decay_t<decltype(e)>>::write(w, e);
		}
		Codec<geometry_msgs::msg::Vector3>::write(w, m.linear_acceleration);
		for (const auto &e : m.linear_acceleration_covariance) {
			Codec<std::decay_t<decltype(e)>>::write(w, e);
		}
	}

	static bool read(Reader &r, sensor_msgs::msg::Imu &m)
	{
		if (!Codec<std_msgs::msg::Header>::read(r, m.header)) {
			return false;
		}
		if (!Codec<geometry_msgs::msg::Quaternion>::read(r, m.orientation)) {
			return false;
		}
		for (auto &e : m.orientation_covariance) {
			if (!Codec<std::decay_t<decltype(e)>>::read(r, e)) {
				return false;
			}
		}
		if (!Codec<geometry_msgs::msg::Vector3>::read(r, m.angular_velocity)) {
			return false;
		}
		for (auto &e : m.angular_velocity_covariance) {
			if (!Codec<std::decay_t<decltype(e)>>::read(r, e)) {
				return false;
			}
		}
		if (!Codec<geometry_msgs::msg::Vector3>::read(r, m.linear_acceleration)) {
			return false;
		}
		for (auto &e : m.linear_acceleration_covariance) {
			if (!Codec<std::decay_t<decltype(e)>>::read(r, e)) {
				return false;
			}
		}
		return true;
	}
};

} // namespace cdr
} // namespace mros_z

#endif /* SENSOR_MSGS_MSG_IMU_HPP_ */
