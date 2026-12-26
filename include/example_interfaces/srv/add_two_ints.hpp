// 自動生成: tools/mros_z_gen.py（interfaces/srvs/example_interfaces/srv/AddTwoInts.srv）。手で編集しない
#ifndef EXAMPLE_INTERFACES_SRV_ADD_TWO_INTS_HPP_
#define EXAMPLE_INTERFACES_SRV_ADD_TWO_INTS_HPP_

#include <cstdint>
#include <string>
#include <vector>

#include "mros_z/cdr.hpp"
#include "mros_z/message_info.hpp"

namespace example_interfaces {
namespace srv {

struct AddTwoInts {
	struct Request {
		int64_t a{};
		int64_t b{};
	};
	struct Response {
		int64_t sum{};
	};
};

} // namespace srv
} // namespace example_interfaces

namespace mros_z {

template <>
struct ServiceInfo<example_interfaces::srv::AddTwoInts> {
	static constexpr const char *type_name = "example_interfaces::srv::dds_::AddTwoInts_";
	static constexpr const char *type_hash = "RIHS01_e118de6bf5eeb66a2491b5bda11202e7b68f198d6f67922cf30364858239c81a";
};

namespace cdr {

template <>
struct Codec<example_interfaces::srv::AddTwoInts::Request, void> {
	static void write(Writer &w, const example_interfaces::srv::AddTwoInts::Request &m)
	{
		Codec<int64_t>::write(w, m.a);
		Codec<int64_t>::write(w, m.b);
	}

	static bool read(Reader &r, example_interfaces::srv::AddTwoInts::Request &m)
	{
		if (!Codec<int64_t>::read(r, m.a)) {
			return false;
		}
		if (!Codec<int64_t>::read(r, m.b)) {
			return false;
		}
		return true;
	}
};

template <>
struct Codec<example_interfaces::srv::AddTwoInts::Response, void> {
	static void write(Writer &w, const example_interfaces::srv::AddTwoInts::Response &m)
	{
		Codec<int64_t>::write(w, m.sum);
	}

	static bool read(Reader &r, example_interfaces::srv::AddTwoInts::Response &m)
	{
		if (!Codec<int64_t>::read(r, m.sum)) {
			return false;
		}
		return true;
	}
};

} // namespace cdr
} // namespace mros_z

#endif /* EXAMPLE_INTERFACES_SRV_ADD_TWO_INTS_HPP_ */
