/*
 * CDR (PLAIN_CDR, リトルエンディアン) の書き込みと読み込み (#msg-types)
 *
 * rmw_zenoh が使う形式: 先頭に 4 バイトのカプセル化ヘッダ (00 01 00 00)、
 * そのあとに本体。アラインメントは、ヘッダの直後を 0 として数える。
 *   - プリミティブ: 自分のサイズに揃える（1/2/4/8）
 *   - 文字列: uint32 の長さ（終端の NUL を含む）+ 本体 + NUL
 *   - wstring: uint32 の長さ（UTF-16 の単位の数。NUL は含まない）+ 1 単位ごとに uint32
 *   - シーケンス: uint32 の要素数 + 要素
 *
 * 生成されたメッセージ型（tools/mros_z_gen.py）は、Codec<T> を特殊化して使う。
 */
#ifndef MROS_Z_CDR_HPP_
#define MROS_Z_CDR_HPP_

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <type_traits>
#include <vector>

namespace mros_z {
namespace cdr {

class Writer {
public:
	Writer() : buf_{0x00, 0x01, 0x00, 0x00} {}

	const uint8_t *data() const { return buf_.data(); }

	size_t size() const { return buf_.size(); }

	void align(size_t n)
	{
		while (((buf_.size() - kHeader) % n) != 0) {
			buf_.push_back(0);
		}
	}

	void write_bytes(const void *p, size_t n)
	{
		const uint8_t *b = static_cast<const uint8_t *>(p);

		buf_.insert(buf_.end(), b, b + n);
	}

	/* 算術型（リトルエンディアンの CPU を前提とする。Cortex-M はリトルエンディアン） */
	template <typename T>
	void write_scalar(T v)
	{
		static_assert(std::is_arithmetic<T>::value, "arithmetic type only");
		write_aligned(&v, sizeof(T));
	}

	/* n バイトに揃えてから n バイト書く。型ごとに展開しないよう、1 か所にまとめる */
	__attribute__((noinline)) void write_aligned(const void *p, size_t n)
	{
		align(n);
		write_bytes(p, n);
	}

private:
	static constexpr size_t kHeader = 4;
	std::vector<uint8_t> buf_;
};

class Reader {
public:
	/* data は、カプセル化ヘッダを含む CDR のバイト列 */
	Reader(const uint8_t *data, size_t len) : data_(data), len_(len)
	{
		/* 00 01 = CDR_LE のみ受け付ける */
		if (len < kHeader || data[0] != 0x00 || data[1] != 0x01) {
			ok_ = false;
		}
		pos_ = kHeader;
	}

	bool ok() const { return ok_; }

	size_t remaining() const { return ok_ ? len_ - pos_ : 0; }

	void align(size_t n)
	{
		while (ok_ && ((pos_ - kHeader) % n) != 0) {
			if (pos_ >= len_) {
				ok_ = false;
				return;
			}
			pos_++;
		}
	}

	bool read_bytes(void *p, size_t n)
	{
		if (!ok_ || n > len_ - pos_) {
			ok_ = false;
			return false;
		}
		std::memcpy(p, data_ + pos_, n);
		pos_ += n;
		return true;
	}

	template <typename T>
	bool read_scalar(T &v)
	{
		static_assert(std::is_arithmetic<T>::value, "arithmetic type only");
		return read_aligned(&v, sizeof(T));
	}

	/* n バイトに揃えてから n バイト読む。型ごとに展開しないよう、1 か所にまとめる */
	__attribute__((noinline)) bool read_aligned(void *p, size_t n)
	{
		align(n);
		return read_bytes(p, n);
	}

	void fail() { ok_ = false; }

private:
	static constexpr size_t kHeader = 4;
	const uint8_t *data_;
	size_t len_;
	size_t pos_ = 0;
	bool ok_ = true;
};

/* 型ごとの変換。メッセージ型は、生成されたヘッダで特殊化する */
template <typename T, typename Enable = void>
struct Codec;

template <typename T>
struct Codec<T, typename std::enable_if<std::is_arithmetic<T>::value>::type> {
	static void write(Writer &w, const T &v) { w.write_scalar(v); }

	static bool read(Reader &r, T &v) { return r.read_scalar(v); }
};

/* bool は 1 バイト。0 / 1 以外の値は true とみなす（bool に任意のバイトを直接入れない） */
template <>
struct Codec<bool, void> {
	static void write(Writer &w, const bool &v) { w.write_scalar(static_cast<uint8_t>(v ? 1 : 0)); }

	static bool read(Reader &r, bool &v)
	{
		uint8_t b = 0;

		if (!r.read_scalar(b)) {
			return false;
		}
		v = (b != 0);
		return true;
	}
};

template <>
struct Codec<std::string, void> {
	__attribute__((noinline)) static void write(Writer &w, const std::string &s)
	{
		w.write_scalar(static_cast<uint32_t>(s.size() + 1));
		w.write_bytes(s.c_str(), s.size() + 1);
	}

	__attribute__((noinline)) static bool read(Reader &r, std::string &s)
	{
		uint32_t n = 0;

		if (!r.read_scalar(n) || n == 0 || n > r.remaining()) {
			r.fail();
			return false;
		}
		s.resize(n - 1);
		if (n > 1 && !r.read_bytes(&s[0], n - 1)) {
			return false;
		}
		char nul = 0;

		return r.read_bytes(&nul, 1);
	}
};

/*
 * wstring。C++ の型は ROS 2 と同じ std::u16string（UTF-16）。
 * rmw_zenoh（rosidl_typesupport_fastrtps）は、UTF-16 の 1 単位を 4 バイトで送る。
 */
template <>
struct Codec<std::u16string, void> {
	static void write(Writer &w, const std::u16string &s)
	{
		w.write_scalar(static_cast<uint32_t>(s.size()));
		for (char16_t c : s) {
			w.write_scalar(static_cast<uint32_t>(c));
		}
	}

	static bool read(Reader &r, std::u16string &s)
	{
		uint32_t n = 0;

		if (!r.read_scalar(n) || n > r.remaining() / sizeof(uint32_t)) {
			r.fail();
			return false;
		}
		s.resize(n);
		for (auto &c : s) {
			uint32_t v = 0;

			if (!r.read_scalar(v)) {
				return false;
			}
			c = static_cast<char16_t>(v);
		}
		return true;
	}
};

/* 可変長シーケンス (T[]、T[<=N]) */
template <typename T>
struct Codec<std::vector<T>, void> {
	static void write(Writer &w, const std::vector<T> &v)
	{
		w.write_scalar(static_cast<uint32_t>(v.size()));
		if constexpr (std::is_same<T, uint8_t>::value) {
			if (!v.empty()) {
				w.write_bytes(v.data(), v.size());
			}
		} else {
			for (const auto &e : v) {
				Codec<T>::write(w, e);
			}
		}
	}

	static bool read(Reader &r, std::vector<T> &v)
	{
		uint32_t n = 0;

		/* 1 要素は最低 1 バイトなので、残りより多い要素数は不正（巨大な確保を防ぐ） */
		if (!r.read_scalar(n) || n > r.remaining()) {
			r.fail();
			return false;
		}
		v.clear();
		if constexpr (std::is_same<T, uint8_t>::value) {
			v.resize(n);
			return n == 0 || r.read_bytes(v.data(), n);
		} else if constexpr (std::is_same<T, bool>::value) {
			/* std::vector<bool> の要素は参照で取れないので、1 つずつ読んで入れる */
			v.resize(n);
			for (uint32_t i = 0; i < n; i++) {
				bool b = false;

				if (!Codec<bool>::read(r, b)) {
					return false;
				}
				v[i] = b;
			}
			return true;
		} else {
			v.resize(n);
			for (auto &e : v) {
				if (!Codec<T>::read(r, e)) {
					return false;
				}
			}
			return true;
		}
	}
};

} // namespace cdr
} // namespace mros_z

#endif /* MROS_Z_CDR_HPP_ */
