/*
 * PC 上のテスト: メッセージ型の CDR 変換と、rclcpp 互換 API (#msg-types)
 * 実行: tests/host/run.sh
 */
#include <cassert>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

#include "rclcpp/rclcpp.hpp"
#include "builtin_interfaces/msg/time.hpp"
#include "geometry_msgs/msg/pose.hpp"
#include "geometry_msgs/msg/twist.hpp"
#include "sensor_msgs/msg/image.hpp"
#include "std_msgs/msg/bool.hpp"
#include "std_msgs/msg/float32.hpp"
#include "std_msgs/msg/header.hpp"
#include "std_msgs/msg/string.hpp"
#include "std_msgs/msg/u_int16.hpp"
#include "std_msgs/msg/u_int32.hpp"

/* ---- C 層の代わり: publish されたバイト列を保存し、受信コールバックを保持する ---- */
static std::vector<uint8_t> g_last;
static std::string g_pub_type, g_pub_hash;
static std::vector<std::pair<mros_z_raw_cb_t, void *>> g_subs;

extern "C" {
int mros_z_init(const char *) { return 0; }
void mros_z_fini(void) {}
mros_z_publisher_t *mros_z_create_publisher_string(const char *) { return nullptr; }
int mros_z_publish_string(mros_z_publisher_t *, const char *) { return 0; }
mros_z_subscription_t *mros_z_create_subscription_string(const char *, mros_z_string_cb_t, void *)
{
	return nullptr;
}
mros_z_publisher_t *mros_z_create_publisher_qos(const char *, const char *t, const char *h,
						const mros_z_qos_t *)
{
	g_pub_type = t;
	g_pub_hash = h;
	return reinterpret_cast<mros_z_publisher_t *>(0x1);
}
int mros_z_publish_raw(mros_z_publisher_t *, const uint8_t *d, size_t n)
{
	g_last.assign(d, d + n);
	return 0;
}
mros_z_subscription_t *mros_z_create_subscription_qos(const char *, const char *, const char *,
						      const mros_z_qos_t *,
						      mros_z_raw_cb_t cb, void *u)
{
	g_subs.push_back({cb, u});
	return reinterpret_cast<mros_z_subscription_t *>(0x1);
}
}

using Bytes = std::vector<uint8_t>;

template <typename T>
static Bytes encode(const T &m)
{
	mros_z::cdr::Writer w;

	mros_z::cdr::Codec<T>::write(w, m);
	return Bytes(w.data(), w.data() + w.size());
}

template <typename T>
static bool decode(const Bytes &b, T &m)
{
	mros_z::cdr::Reader r(b.data(), b.size());

	return r.ok() && mros_z::cdr::Codec<T>::read(r, m) && r.ok();
}

int main()
{
	/* String: 00 01 00 00 | 06 00 00 00 | h e l l o NUL */
	{
		std_msgs::msg::String m;
		m.data = "hello";
		Bytes e = {0, 1, 0, 0, 6, 0, 0, 0, 'h', 'e', 'l', 'l', 'o', 0};
		assert(encode(m) == e);
		std_msgs::msg::String d;
		assert(decode(e, d) && d.data == "hello");
		/* 空文字列 */
		m.data = "";
		assert(encode(m) == (Bytes{0, 1, 0, 0, 1, 0, 0, 0, 0}));
	}
	/* 基本型 */
	{
		std_msgs::msg::UInt16 m; m.data = 0x1234;
		assert(encode(m) == (Bytes{0, 1, 0, 0, 0x34, 0x12}));
		std_msgs::msg::UInt32 u; u.data = 0x01020304;
		assert(encode(u) == (Bytes{0, 1, 0, 0, 4, 3, 2, 1}));
		std_msgs::msg::Bool b; b.data = true;
		assert(encode(b) == (Bytes{0, 1, 0, 0, 1}));
		std_msgs::msg::Float32 f; f.data = 1.0f;
		assert(encode(f) == (Bytes{0, 1, 0, 0, 0, 0, 0x80, 0x3f}));
	}
	/* Time: int32 sec, uint32 nanosec */
	{
		builtin_interfaces::msg::Time t; t.sec = -1; t.nanosec = 2;
		assert(encode(t) == (Bytes{0, 1, 0, 0, 0xff, 0xff, 0xff, 0xff, 2, 0, 0, 0}));
	}
	/* Twist: float64 が 6 個。ヘッダの直後から 8 バイト境界 */
	{
		geometry_msgs::msg::Twist t;
		t.linear.x = 1.0; t.angular.z = -2.0;
		Bytes b = encode(t);
		assert(b.size() == 4 + 6 * 8);
		const uint8_t one[8] = {0, 0, 0, 0, 0, 0, 0xf0, 0x3f};
		assert(std::memcmp(&b[4], one, 8) == 0);
		geometry_msgs::msg::Twist d;
		assert(decode(b, d) && d.linear.x == 1.0 && d.angular.z == -2.0 && d.angular.x == 0.0);
	}
	/* Pose: Quaternion の w の既定値は 1 */
	{
		geometry_msgs::msg::Pose p;
		assert(p.orientation.w == 1.0 && p.orientation.x == 0.0);
		p.position.y = 3.5;
		Bytes b = encode(p);
		assert(b.size() == 4 + 7 * 8);
		geometry_msgs::msg::Pose d;
		assert(decode(b, d) && d.position.y == 3.5 && d.orientation.w == 1.0);
	}
	/* Header: stamp(8) + string。frame_id の長さは 4 バイト境界 */
	{
		std_msgs::msg::Header h; h.stamp.sec = 1; h.stamp.nanosec = 2; h.frame_id = "a";
		Bytes e = {0, 1, 0, 0, 1, 0, 0, 0, 2, 0, 0, 0, 2, 0, 0, 0, 'a', 0};
		assert(encode(h) == e);
	}
	/* Image: Header の後の uint32 は、frame_id (2 バイト) の後で 4 バイト境界に揃う */
	{
		sensor_msgs::msg::Image im;
		im.header.frame_id = "a"; im.height = 2; im.width = 3; im.encoding = "mono8";
		im.is_bigendian = 0; im.step = 3; im.data = {1, 2, 3, 4, 5, 6};
		Bytes b = encode(im);
		Bytes e = {0, 1, 0, 0,
			   0, 0, 0, 0, 0, 0, 0, 0,        /* stamp */
			   2, 0, 0, 0, 'a', 0, 0, 0,      /* frame_id + 2 バイトの詰め物 */
			   2, 0, 0, 0,                    /* height */
			   3, 0, 0, 0,                    /* width */
			   6, 0, 0, 0, 'm', 'o', 'n', 'o', '8', 0, /* encoding（offset 28〜34） */
			   0,                             /* is_bigendian（1 バイト、揃え不要） */
			   0,                             /* step を 4 バイト境界に揃える詰め物 1 */
			   3, 0, 0, 0,                    /* step */
			   6, 0, 0, 0, 1, 2, 3, 4, 5, 6}; /* data */
		assert(b == e);
		sensor_msgs::msg::Image d;
		assert(decode(b, d) && d.width == 3 && d.encoding == "mono8" && d.data == im.data);
	}
	/* 壊れたデータは、false を返して、クラッシュしない */
	{
		std_msgs::msg::String s;
		assert(!decode(Bytes{0, 1, 0, 0, 0xff, 0xff, 0xff, 0x7f, 'x'}, s));  /* 長さが残りより大きい */
		assert(!decode(Bytes{0, 1, 0, 0, 0, 0, 0, 0}, s));                   /* 長さ 0 は不正 */
		assert(!decode(Bytes{0, 1, 0, 0, 3, 0, 0, 0, 'a', 'b'}, s));         /* 切れている */
		assert(!decode(Bytes{0, 0, 0, 0, 1, 0, 0, 0, 0}, s));                /* ビッグエンディアン */
		assert(!decode(Bytes{0, 1}, s));                                       /* ヘッダだけ足りない */
		/* 正しい Image を作り、data の要素数だけを巨大な値に書き換える */
		sensor_msgs::msg::Image im;
		im.data = {1, 2, 3};
		Bytes b = encode(im);
		size_t count_pos = b.size() - 3 - 4;
		b[count_pos] = 0xff; b[count_pos + 1] = 0xff; b[count_pos + 2] = 0xff; b[count_pos + 3] = 0x7f;
		assert(!decode(b, im));
		/* 末尾が欠けている */
		Bytes cut = encode(im);
		cut.resize(cut.size() - 2);
		assert(!decode(cut, im));
		geometry_msgs::msg::Twist t;
		assert(!decode(Bytes{0, 1, 0, 0, 1, 2, 3}, t));
	}
	/* 型名と型ハッシュ */
	assert(std::string(mros_z::Info<std_msgs::msg::String>::type_name) == "std_msgs::msg::dds_::String_");
	assert(std::string(mros_z::Info<std_msgs::msg::String>::type_hash) ==
	       "RIHS01_df668c740482bbd48fb39d76a70dfd4bd59db1288021743503259e948f6b1a18");

	/* rclcpp 互換 API: Twist の publish（型名とハッシュが C 層に渡る） */
	{
		rclcpp::init(0, nullptr);
		auto node = std::make_shared<rclcpp::Node>("mros_z_node");
		auto pub = node->create_publisher<geometry_msgs::msg::Twist>("cmd_vel", 10);
		assert(pub);
		assert(g_pub_type == "geometry_msgs::msg::dds_::Twist_");
		assert(g_pub_hash == mros_z::Info<geometry_msgs::msg::Twist>::type_hash);
		geometry_msgs::msg::Twist t; t.linear.x = 0.5;
		pub->publish(t);
		geometry_msgs::msg::Twist d;
		assert(decode(g_last, d) && d.linear.x == 0.5);

		/* 受信: Pose。壊れたメッセージは捨てられ、次の正常なメッセージは届く */
		int n = 0; double y = 0;
		auto sub = node->create_subscription<geometry_msgs::msg::Pose>(
			"pose", 10, [&](const geometry_msgs::msg::Pose &p) { n++; y = p.position.y; });
		assert(sub && g_subs.size() == 1);
		Bytes bad = {0, 1, 0, 0, 1, 2, 3};
		g_subs[0].first(bad.data(), bad.size(), g_subs[0].second);
		geometry_msgs::msg::Pose p; p.position.y = 7.25;
		Bytes good = encode(p);
		g_subs[0].first(good.data(), good.size(), g_subs[0].second);
		rclcpp::spin_some(node);
		assert(n == 1 && y == 7.25);
		rclcpp::shutdown();
	}
	std::puts("TEST_MSGS_OK");
	return 0;
}
