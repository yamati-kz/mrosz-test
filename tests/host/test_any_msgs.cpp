/*
 * PC 上のテスト: 任意の .msg からの生成 (#10)
 *   全プリミティブ型、定数、既定値、string<=N、固定長・上限つき・可変長の配列、入れ子の配列
 * 実行: tests/host/run.sh（テスト用の .msg は tests/host/msgs/ にあり、実行時に生成する）
 */
#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>

#include "example_interfaces/msg/w_string.hpp"
#include "mrosz_test_msgs/msg/arrays.hpp"
#include "mrosz_test_msgs/msg/primitives.hpp"
#include "mrosz_test_msgs/msg/wide.hpp"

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

using mrosz_test_msgs::msg::Arrays;
using mrosz_test_msgs::msg::Primitives;

/* 定数は、コンパイル時の値として使える */
static_assert(Primitives::KIND_A == 1 && Primitives::KIND_B == 2, "uint8 constants");
static_assert(Primitives::NEG == -5, "negative constant");
static_assert(Primitives::FLAG, "bool constant");
static_assert(Primitives::BIG == 18446744073709551615ULL, "uint64 constant");

int main()
{
	/* 定数と既定値 */
	{
		assert(std::string(Primitives::NAME) == "hello # not a comment");
		assert(Primitives::PI > 3.14 && Primitives::PI < 3.15);
		Primitives p;
		assert(p.u8 == 7 && p.f64 == 1.5 && p.i64 == 0 && p.s.empty());
	}
	/* 全プリミティブ型: アラインメントの詰め物と、リトルエンディアン */
	{
		Primitives p;
		p.b = true; p.by = 0xAA; p.c = 'x'; p.i8 = -1; p.u8 = 0x55;
		p.i16 = -2; p.u16 = 0x1234; p.i32 = -3; p.u32 = 0xDEADBEEF;
		p.i64 = -4; p.u64 = 0x0102030405060708ULL; p.f32 = 1.0f; p.f64 = 2.0;
		p.s = "ab"; p.label = "xyz";
		Bytes e = {0, 1, 0, 0,
			   0x01, 0xAA, 'x', 0xFF, 0x55,   /* b, by, c, i8, u8 */
			   0x00,                          /* i16 を 2 バイト境界へ */
			   0xFE, 0xFF,                    /* i16 */
			   0x34, 0x12,                    /* u16 */
			   0x00, 0x00,                    /* i32 を 4 バイト境界へ */
			   0xFD, 0xFF, 0xFF, 0xFF,        /* i32 */
			   0xEF, 0xBE, 0xAD, 0xDE,        /* u32 */
			   0x00, 0x00, 0x00, 0x00,        /* i64 を 8 バイト境界へ */
			   0xFC, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, /* i64 */
			   8, 7, 6, 5, 4, 3, 2, 1,        /* u64 */
			   0x00, 0x00, 0x80, 0x3F,        /* f32 */
			   0x00, 0x00, 0x00, 0x00,        /* f64 を 8 バイト境界へ */
			   0, 0, 0, 0, 0, 0, 0, 0x40,     /* f64 = 2.0 */
			   3, 0, 0, 0, 'a', 'b', 0,       /* s */
			   0,                             /* label の長さを 4 バイト境界へ */
			   4, 0, 0, 0, 'x', 'y', 'z', 0}; /* label (string<=8) */
		assert(encode(p) == e);
		Primitives d;
		assert(decode(e, d));
		assert(d.b && d.by == 0xAA && d.c == 'x' && d.i8 == -1 && d.u8 == 0x55);
		assert(d.i16 == -2 && d.u16 == 0x1234 && d.i32 == -3 && d.u32 == 0xDEADBEEF);
		assert(d.i64 == -4 && d.u64 == 0x0102030405060708ULL && d.f32 == 1.0f && d.f64 == 2.0);
		assert(d.s == "ab" && d.label == "xyz");
	}
	/* bool は 0 / 1 以外を true とみなす */
	{
		Primitives p;
		Bytes b = encode(p);
		b[4] = 2;
		Primitives d;
		assert(decode(b, d) && d.b == true);
	}
	/* 配列: 既定値の大きさ（手計算: 本体 122 バイト + ヘッダ 4 バイト） */
	{
		Arrays a;
		assert(encode(a).size() == 126);
	}
	/* 配列: 往復 */
	{
		Arrays a;
		a.fixed_u8 = {1, 2, 3, 4};
		a.fixed_f64 = {1.0, 2.0, 3.0};
		a.bounded_i32 = {10, -20};
		a.flags = {true, false, true};
		a.names = {"a", "bc"};
		a.two_names = {"x", "yz"};
		a.vecs[1].z = 9.0;
		a.headers.resize(1);
		a.headers[0].stamp.sec = 5;
		a.headers[0].frame_id = "f";
		a.short_names = {"ab"};
		a.tail = 0xBEEF;
		Bytes b = encode(a);
		/* 先頭: fixed_u8 の 4 バイト、詰め物 4 バイト、fixed_f64 の最初の 1.0 */
		assert((Bytes(b.begin(), b.begin() + 12) == Bytes{0, 1, 0, 0, 1, 2, 3, 4, 0, 0, 0, 0}));
		const uint8_t one[8] = {0, 0, 0, 0, 0, 0, 0xf0, 0x3f};
		assert(std::memcmp(&b[12], one, 8) == 0);
		Arrays d;
		assert(decode(b, d));
		assert(d.fixed_u8 == a.fixed_u8 && d.fixed_f64 == a.fixed_f64);
		assert(d.bounded_i32 == a.bounded_i32 && d.flags == a.flags);
		assert(d.names == a.names && d.two_names == a.two_names);
		assert(d.vecs[0].z == 0.0 && d.vecs[1].z == 9.0);
		assert(d.headers.size() == 1 && d.headers[0].stamp.sec == 5 && d.headers[0].frame_id == "f");
		assert(d.short_names == a.short_names && d.tail == 0xBEEF);
		assert(encode(d) == b);
		/* どこで切れても、false を返して、クラッシュしない */
		for (size_t n = 0; n < b.size(); n++) {
			Arrays t;
			assert(!decode(Bytes(b.begin(), b.begin() + n), t));
		}
	}
	/* 要素数が巨大な配列は、確保せずに拒否する */
	{
		Arrays a;
		Bytes b = encode(a);
		/* flags の要素数は、本体の 36 バイト目（ヘッダ込みで 40） */
		b[40] = 0xff; b[41] = 0xff; b[42] = 0xff; b[43] = 0x7f;
		Arrays d;
		assert(!decode(b, d));
	}
	/* 型ハッシュ: 定数は含まれず、形式は RIHS01_ + 64 桁 */
	{
		std::string h = mros_z::Info<Primitives>::type_hash;
		assert(h.size() == 7 + 64 && h.compare(0, 7, "RIHS01_") == 0);
		assert(std::string(mros_z::Info<Arrays>::type_name) == "mrosz_test_msgs::msg::dds_::Arrays_");
	}
	/* wstring: ROS 2 Jazzy の serialize_message の結果と同じバイト列（UTF-16 の 1 単位が 4 バイト） */
	{
		using example_interfaces::msg::WString;
		WString m, d;

		assert(encode(m) == (Bytes{0, 1, 0, 0, 0, 0, 0, 0}));
		m.data = u"あい";
		assert(encode(m) == (Bytes{0, 1, 0, 0, 2, 0, 0, 0, 0x42, 0x30, 0, 0, 0x44, 0x30, 0, 0}));
		m.data = u"a\U0001F600"; /* サロゲートペアは 2 単位 */
		Bytes b = encode(m);
		assert(b == (Bytes{0, 1, 0, 0, 3, 0, 0, 0, 'a', 0, 0, 0, 0x3d, 0xd8, 0, 0, 0, 0xde, 0, 0}));
		assert(decode(b, d) && d.data == m.data);
		/* ROS 2 は後ろに詰め物を付けることがある */
		b.insert(b.end(), 4, 0x3a);
		assert(decode(b, d) && d.data == m.data);
		/* 巨大な長さは、確保せずに拒否する */
		b[7] = 0x7f;
		assert(!decode(b, d));
		/* ROS 2 の WString.json の値 */
		assert(std::string(mros_z::Info<WString>::type_hash) ==
		       "RIHS01_32033e06d9dfe5468c5d6e1dc8b7a23c8910bad071cfd4e151a951d580e68dd8");
	}
	{
		mrosz_test_msgs::msg::Wide m, d;

		assert(std::u16string(m.GREETING) == u"こんにちは");
		m.head = 1;
		m.w = u"x";
		m.label = u"表示";
		m.names = {u"", u"ab"};
		m.tail = 0xEE;
		Bytes b = encode(m);
		assert(decode(b, d) && encode(d) == b);
		assert(d.w == m.w && d.label == m.label && d.names == m.names && d.tail == 0xEE);
		for (size_t n = 0; n < b.size(); n++) {
			mrosz_test_msgs::msg::Wide t;
			assert(!decode(Bytes(b.begin(), b.begin() + n), t));
		}
	}
	std::puts("TEST_ANY_MSGS_OK");
	return 0;
}
