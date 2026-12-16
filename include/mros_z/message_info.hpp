/*
 * メッセージ型の情報 (#msg-types)
 * 生成されたヘッダ（tools/mros_z_gen.py）が、型ごとに Info<T> を特殊化する。
 */
#ifndef MROS_Z_MESSAGE_INFO_HPP_
#define MROS_Z_MESSAGE_INFO_HPP_

#include <type_traits>

namespace mros_z {

template <typename T>
struct always_false : std::false_type {};

/* type_name: "std_msgs::msg::dds_::String_"、type_hash: "RIHS01_..." */
template <typename MessageT>
struct Info {
	static_assert(always_false<MessageT>::value,
		      "mros-z: このメッセージ型にはまだ対応していません"
		      "（tools/mros_z_gen.py で生成してください）");
};

/* Service 版。type_name: "example_interfaces::srv::dds_::AddTwoInts_"、type_hash: Service の "RIHS01_..." */
template <typename ServiceT>
struct ServiceInfo {
	static_assert(always_false<ServiceT>::value,
		      "mros-z: このサービス型にはまだ対応していません"
		      "（tools/mros_z_gen.py で .srv から生成してください）");
};

/* Action 版 (#17)。send_goal / get_result / feedback の型名と型ハッシュを持つ */
template <typename ActionT>
struct ActionInfo {
	static_assert(always_false<ActionT>::value,
		      "mros-z: このアクション型にはまだ対応していません"
		      "（tools/mros_z_gen.py で .action から生成してください）");
};

} // namespace mros_z

#endif /* MROS_Z_MESSAGE_INFO_HPP_ */
