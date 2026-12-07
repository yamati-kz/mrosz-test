/*
 * PC 上のテスト: Service Server (#11)
 * 型ハッシュ（ROS 2 のドキュメントの値）、CDR、rclcpp::Service の流れ（受信 → spin → 返信）
 * 実行: tests/host/run.sh
 */
#include <cassert>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "rclcpp/rclcpp.hpp"
#include "example_interfaces/srv/add_two_ints.hpp"

/* ---- C 層の代わり ---- */
struct mros_z_request {
	int id;
};

static std::string g_type, g_hash, g_name;
static mros_z_request_cb_t g_cb;
static void *g_user;
static std::vector<int> g_released;
static std::vector<std::pair<int, std::vector<uint8_t>>> g_responses;

extern "C" {
int mros_z_init(const char *) { return 0; }
void mros_z_fini(void) {}
mros_z_service_t *mros_z_create_service_raw(const char *name, const char *t, const char *h,
					    mros_z_request_cb_t cb, void *u)
{
	g_name = name;
	g_type = t;
	g_hash = h;
	g_cb = cb;
	g_user = u;
	return reinterpret_cast<mros_z_service_t *>(0x1);
}
int mros_z_service_respond_raw(mros_z_request_t *r, const uint8_t *d, size_t n)
{
	g_responses.push_back({r->id, std::vector<uint8_t>(d, d + n)});
	return 0;
}
void mros_z_request_release(mros_z_request_t *r) { g_released.push_back(r->id); }
}

using Srv = example_interfaces::srv::AddTwoInts;
using Bytes = std::vector<uint8_t>;

static Bytes encode_request(int64_t a, int64_t b)
{
	Srv::Request q;
	mros_z::cdr::Writer w;

	q.a = a;
	q.b = b;
	mros_z::cdr::Codec<Srv::Request>::write(w, q);
	return Bytes(w.data(), w.data() + w.size());
}

/* zenoh のスレッドの代わりに、テストから Request を届ける */
static void deliver(mros_z_request_t *h, const Bytes &cdr)
{
	g_cb(h, cdr.data(), cdr.size(), g_user);
}

int main()
{
	/* 型名と型ハッシュ。ハッシュは ROS 2 rmw_zenoh のドキュメントにある AddTwoInts の値 */
	assert(std::string(mros_z::ServiceInfo<Srv>::type_name) ==
	       "example_interfaces::srv::dds_::AddTwoInts_");
	assert(std::string(mros_z::ServiceInfo<Srv>::type_hash) ==
	       "RIHS01_e118de6bf5eeb66a2491b5bda11202e7b68f198d6f67922cf30364858239c81a");

	/* CDR: 00 01 00 00 | a (int64) | b (int64) */
	{
		Bytes e = {0, 1, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 0, 0, 0};
		assert(encode_request(2, 3) == e);
		Srv::Response res;
		res.sum = -1;
		mros_z::cdr::Writer w;
		mros_z::cdr::Codec<Srv::Response>::write(w, res);
		Bytes r(w.data(), w.data() + w.size());
		Bytes er = {0, 1, 0, 0, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
		assert(r == er);
	}

	/* rclcpp::Service: 受信 -> spin_some（コールバック）-> 返信 */
	{
		rclcpp::init(0, nullptr);
		auto node = rclcpp::Node::make_shared("mros_z_node");
		int calls = 0;
		auto svc = node->create_service<Srv>(
			"add_two_ints",
			[&](const std::shared_ptr<Srv::Request> q, std::shared_ptr<Srv::Response> r) {
				calls++;
				r->sum = q->a + q->b;
			});
		assert(svc);
		assert(g_name == "add_two_ints");
		assert(g_type == "example_interfaces::srv::dds_::AddTwoInts_");
		assert(g_hash == mros_z::ServiceInfo<Srv>::type_hash);

		/* コールバックは spin_some の中で呼ばれる（受信した時点では呼ばれない） */
		mros_z_request r1{1};
		deliver(&r1, encode_request(2, 3));
		assert(calls == 0 && g_responses.empty());
		rclcpp::spin_some(node);
		assert(calls == 1 && g_responses.size() == 1 && g_responses[0].first == 1);
		Srv::Response res;
		mros_z::cdr::Reader rd(g_responses[0].second.data(), g_responses[0].second.size());
		assert(rd.ok() && mros_z::cdr::Codec<Srv::Response>::read(rd, res) && res.sum == 5);

		/* 壊れた Request は、コールバックを呼ばず、返信せずに解放する */
		mros_z_request bad{2};
		Bytes broken = {0, 1, 0, 0, 1, 2, 3};
		deliver(&bad, broken);
		rclcpp::spin_some(node);
		assert(calls == 1 && g_responses.size() == 1);
		assert(g_released.size() == 1 && g_released[0] == 2);

		/* 溜まりすぎたら、古い Request から解放する（上限は CONFIG_MROS_Z_MAX_PENDING_REQUESTS=4） */
		g_released.clear();
		mros_z_request q[6] = {{10}, {11}, {12}, {13}, {14}, {15}};
		for (auto &h : q) {
			deliver(&h, encode_request(h.id, 1));
		}
		assert(g_released.size() == 2 && g_released[0] == 10 && g_released[1] == 11);
		g_responses.clear();
		rclcpp::spin_some(node);
		assert(calls == 5 && g_responses.size() == 4);
		assert(g_responses[0].first == 12 && g_responses[3].first == 15);
		rclcpp::shutdown();
	}

	std::puts("TEST_SERVICE_OK");
	return 0;
}
