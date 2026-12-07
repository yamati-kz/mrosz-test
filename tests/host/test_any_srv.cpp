/* PC 上のテスト: 任意の .srv から生成した Service の型（入れ子の型、定数）(#11) */
#include <cassert>
#include <cstdio>
#include <string>

#include "mrosz_test_msgs/srv/echo.hpp"

using Srv = mrosz_test_msgs::srv::Echo;

int main()
{
	assert(std::string(mros_z::ServiceInfo<Srv>::type_name) == "mrosz_test_msgs::srv::dds_::Echo_");
	assert(std::string(mros_z::ServiceInfo<Srv>::type_hash).rfind("RIHS01_", 0) == 0);
	assert(Srv::Response::OK == 1);

	Srv::Request q;
	q.p.i32 = -7;
	q.text = "hi";
	mros_z::cdr::Writer w;
	mros_z::cdr::Codec<Srv::Request>::write(w, q);
	mros_z::cdr::Reader r(w.data(), w.size());
	Srv::Request d;
	assert(r.ok() && mros_z::cdr::Codec<Srv::Request>::read(r, d) && r.ok());
	assert(d.p.i32 == -7 && d.text == "hi");
	std::puts("TEST_ANY_SRV_OK");
	return 0;
}
