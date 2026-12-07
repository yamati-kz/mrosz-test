/*
 * Service 型ごとの対応表 (#11)
 *
 * 型の情報（型名、型ハッシュ）は mros_z::ServiceInfo<T>、Request / Response の CDR の変換は
 * mros_z::cdr::Codec から取る。どれも tools/mros_z_gen.py が .srv から生成するヘッダで定義される。
 */
#ifndef RCLCPP_DETAIL_SERVICE_TRAITS_HPP_
#define RCLCPP_DETAIL_SERVICE_TRAITS_HPP_

#include <cstddef>
#include <cstdint>
#include <memory>

#include <mros_z/mros_z.h>

#include "mros_z/cdr.hpp"
#include "mros_z/message_info.hpp"

namespace rclcpp {
namespace detail {

template <typename ServiceT>
struct ServiceTraits {
	using Info = mros_z::ServiceInfo<ServiceT>;
	using Request = typename ServiceT::Request;
	using Response = typename ServiceT::Response;

	/* cb は zenoh の受信スレッドから呼ばれる */
	static void *create_service(const char *name,
				    void (*cb)(mros_z_request_t *, const uint8_t *, size_t, void *),
				    void *user_data)
	{
		return mros_z_create_service_raw(name, Info::type_name, Info::type_hash, cb,
						 user_data);
	}

	/* 変換に失敗したら nullptr */
	static std::shared_ptr<Request> request_from_raw(const uint8_t *data, size_t len)
	{
		mros_z::cdr::Reader r(data, len);

		if (!r.ok()) {
			return nullptr;
		}
		auto req = std::make_shared<Request>();

		if (!mros_z::cdr::Codec<Request>::read(r, *req) || !r.ok()) {
			return nullptr;
		}
		return req;
	}

	static int respond(mros_z_request_t *handle, const Response &res)
	{
		mros_z::cdr::Writer w;

		mros_z::cdr::Codec<Response>::write(w, res);
		return mros_z_service_respond_raw(handle, w.data(), w.size());
	}
};

} // namespace detail
} // namespace rclcpp

#endif /* RCLCPP_DETAIL_SERVICE_TRAITS_HPP_ */
