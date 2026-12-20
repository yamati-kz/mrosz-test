/*
 * mros-z の機能の有無（Kconfig の CONFIG_MROS_Z_PUBLISHER など）を、C++ のヘッダから確かめる。
 *
 * 機能を無効にしたまま使うと、リンクのエラー（undefined reference）ではなく、
 * どの設定が要るかを書いたコンパイルのエラーにする。テンプレートの中でだけ評価するので、
 * 使わない機能のヘッダを include しても、エラーにはならない。
 */
#ifndef MROS_Z_FEATURES_HPP_
#define MROS_Z_FEATURES_HPP_

namespace mros_z {
namespace feature {

#if defined(CONFIG_MROS_Z_PUBLISHER)
inline constexpr bool publisher = true;
#else
inline constexpr bool publisher = false;
#endif
#if defined(CONFIG_MROS_Z_SUBSCRIPTION)
inline constexpr bool subscription = true;
#else
inline constexpr bool subscription = false;
#endif
#if defined(CONFIG_MROS_Z_SERVICE)
inline constexpr bool service = true;
#else
inline constexpr bool service = false;
#endif
#if defined(CONFIG_MROS_Z_CLIENT)
inline constexpr bool client = true;
#else
inline constexpr bool client = false;
#endif

/* T に依存させて、テンプレートを使ったときにだけ static_assert を評価させる */
template <typename T>
constexpr bool enabled(bool value)
{
	return value;
}

} // namespace feature
} // namespace mros_z

#endif /* MROS_Z_FEATURES_HPP_ */
