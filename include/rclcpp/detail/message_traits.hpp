/*
 * メッセージ型ごとの対応表 (#13 B、#msg-types で CDR に一般化)
 *
 * 型の情報（型名、型ハッシュ）は mros_z::Info<T>、CDR の変換は mros_z::cdr::Codec<T> から取る。
 * どちらも、tools/mros_z_gen.py が生成するヘッダで定義される。
 * 未対応の型は、mros_z::Info の static_assert でコンパイルエラーになる。
 */
#ifndef RCLCPP_DETAIL_MESSAGE_TRAITS_HPP_
#define RCLCPP_DETAIL_MESSAGE_TRAITS_HPP_

#include <cstddef>
#include <cstdint>
#include <memory>
#include <type_traits>

#include <mros_z/mros_z.h>

#include "mros_z/cdr.hpp"
#include "mros_z/message_info.hpp"

namespace rclcpp {
namespace detail {

template <typename T>
struct always_false : std::false_type {};

template <typename MessageT>
struct MessageTraits {
	using Info = mros_z::Info<MessageT>;

	static void *create_publisher(const char *topic, const mros_z_qos_t &qos)
	{
		return mros_z_create_publisher_qos(topic, Info::type_name, Info::type_hash, &qos);
	}

	static int publish(void *handle, const MessageT &msg)
	{
		mros_z::cdr::Writer w;

		mros_z::cdr::Codec<MessageT>::write(w, msg);
		return mros_z_publish_raw(static_cast<mros_z_publisher_t *>(handle), w.data(),
					  w.size());
	}

	/* raw_cb は zenoh の受信スレッドから呼ばれる */
	static void *create_subscription(const char *topic, const mros_z_qos_t &qos,
					 void (*raw_cb)(const uint8_t *, size_t, void *),
					 void *user_data)
	{
		return mros_z_create_subscription_qos(topic, Info::type_name, Info::type_hash,
						      &qos, raw_cb, user_data);
	}

	/* 変換に失敗したら nullptr */
	static std::shared_ptr<MessageT> from_raw(const uint8_t *data, size_t len)
	{
		mros_z::cdr::Reader r(data, len);

		if (!r.ok()) {
			return nullptr;
		}
		auto msg = std::make_shared<MessageT>();

		if (!mros_z::cdr::Codec<MessageT>::read(r, *msg) || !r.ok()) {
			return nullptr;
		}
		return msg;
	}
};

} // namespace detail
} // namespace rclcpp

#endif /* RCLCPP_DETAIL_MESSAGE_TRAITS_HPP_ */
