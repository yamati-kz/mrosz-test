/*
 * PC 上のテスト: Service Client
 * wait_for_service、Request の CDR、返事 → spin → future / コールバック、失敗の扱い
 * 実行: tests/host/run.sh
 */
#include <cassert>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "rclcpp/rclcpp.hpp"
#include "example_interfaces/srv/add_two_ints.hpp"

using namespace std::chrono_literals;
using Srv = example_interfaces::srv::AddTwoInts;
using Bytes = std::vector<uint8_t>;

/* ---- C 層の代わり ---- */
enum class Mode { kHold, kReply, kNoReply, kBusy };

static std::string g_name, g_type, g_hash;
static mros_z_response_cb_t g_cb;
static void *g_user;
static Mode g_mode = Mode::kHold;
static int g_ready_after; /* この回数の問い合わせの後で、Server が見つかる */
static int g_probes;
static std::vector<std::pair<int64_t, Bytes>> g_calls;

static Bytes encode_response(int64_t sum)
{
	Srv::Response res;
	mros_z::cdr::Writer w;

	res.sum = sum;
	mros_z::cdr::Codec<Srv::Response>::write(w, res);
	return Bytes(w.data(), w.data() + w.size());
}

static void reply(int64_t seq, const Bytes &cdr) { g_cb(seq, cdr.data(), cdr.size(), g_user); }

extern "C" {
int mros_z_init(const char *) { return 0; }
void mros_z_fini(void) {}
mros_z_client_t *mros_z_create_client_raw(const char *name, const char *t, const char *h,
					  mros_z_response_cb_t cb, void *u)
{
	g_name = name;
	g_type = t;
	g_hash = h;
	g_cb = cb;
	g_user = u;
	return reinterpret_cast<mros_z_client_t *>(0x1);
}
int mros_z_client_call_raw(mros_z_client_t *, int64_t seq, const uint8_t *d, size_t n, uint32_t)
{
	if (g_mode == Mode::kBusy) {
		return -EBUSY;
	}
	g_calls.push_back({seq, Bytes(d, d + n)});
	/* 送信の中で、すぐに結果が届く場合 */
	if (g_mode == Mode::kReply) {
		reply(seq, encode_response(5));
	} else if (g_mode == Mode::kNoReply) {
		g_cb(seq, nullptr, 0, g_user);
	}
	return 0;
}
int mros_z_client_server_is_ready(mros_z_client_t *, uint32_t)
{
	return ++g_probes > g_ready_after ? 1 : 0;
}
}

int main()
{
	rclcpp::init(0, nullptr);
	auto node = rclcpp::Node::make_shared("mros_z_node");
	auto client = node->create_client<Srv>("add_two_ints");

	assert(client);
	assert(g_name == "add_two_ints");
	assert(g_type == "example_interfaces::srv::dds_::AddTwoInts_");
	assert(g_hash == mros_z::ServiceInfo<Srv>::type_hash);

	/* wait_for_service: 3 回目で見つかる / 見つからなければ時間切れ */
	g_ready_after = 2;
	assert(client->wait_for_service(1s) && g_probes == 3);
	g_probes = 0;
	g_ready_after = 1000000;
	assert(!client->wait_for_service(1s) && g_probes > 1 && g_probes <= 11);
	g_probes = 0;
	assert(!client->wait_for_service(0s) && g_probes == 1);
	g_probes = 0;
	g_ready_after = 5;
	assert(client->wait_for_service() && g_probes == 6);

	auto request = std::make_shared<Srv::Request>();
	request->a = 2;
	request->b = 3;

	/* 返事は spin するまで future に反映されない。コールバックは 1 回 */
	{
		g_mode = Mode::kHold;
		int calls = 0;
		int64_t got = 0;
		auto f = client->async_send_request(request, [&](rclcpp::Client<Srv>::SharedFuture r) {
			calls++;
			got = r.get()->sum;
		});
		Bytes expected = {0, 1, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 0, 0, 0};

		assert(f.valid() && !f.is_ready() && !f.failed() && !f.get());
		assert(g_calls.size() == 1 && g_calls[0].second == expected);
		reply(g_calls[0].first, encode_response(5));
		assert(!f.is_ready() && calls == 0);
		rclcpp::spin_some(node);
		assert(f.is_ready() && !f.failed() && f.get()->sum == 5 && calls == 1 && got == 5);
		/* 同じ番号の返事がもう一度来ても、無視する */
		reply(g_calls[0].first, encode_response(9));
		rclcpp::spin_some(node);
		assert(f.get()->sum == 5 && calls == 1);
	}

	/* 2 つの呼び出しの返事が逆順に届いても、取り違えない */
	{
		g_calls.clear();
		auto f1 = client->async_send_request(request);
		auto f2 = client->async_send_request(request);
		assert(g_calls.size() == 2 && g_calls[0].first != g_calls[1].first);
		reply(g_calls[1].first, encode_response(22));
		reply(g_calls[0].first, encode_response(11));
		rclcpp::spin_some(node);
		assert(f1.get()->sum == 11 && f2.get()->sum == 22);
	}

	/* spin_until_future_complete: 成功 / 返事なし / 送れない / 時間切れ */
	{
		g_mode = Mode::kReply;
		auto ok = client->async_send_request(request);
		assert(rclcpp::spin_until_future_complete(node, ok) ==
		       rclcpp::FutureReturnCode::SUCCESS);
		assert(ok.get()->sum == 5);

		g_mode = Mode::kNoReply;
		auto none = client->async_send_request(request);
		assert(rclcpp::spin_until_future_complete(node, none) ==
		       rclcpp::FutureReturnCode::TIMEOUT);
		assert(none.failed() && !none.get());

		g_mode = Mode::kBusy;
		auto busy = client->async_send_request(request);
		assert(busy.failed());

		g_mode = Mode::kHold;
		auto hold = client->async_send_request(request);
		assert(rclcpp::spin_until_future_complete(node, hold, 50ms) ==
		       rclcpp::FutureReturnCode::TIMEOUT);
		assert(!hold.failed());
	}

	/* 壊れた Response は失敗にする */
	{
		g_calls.clear();
		auto f = client->async_send_request(request);
		reply(g_calls[0].first, Bytes{0, 1, 0, 0, 1, 2});
		rclcpp::spin_some(node);
		assert(f.failed());
	}

	rclcpp::shutdown();
	std::puts("TEST_CLIENT_OK");
	return 0;
}
