/*
 * デバッグ用: abort() の呼び出し元を表示する（-DABORT_TRACE=ON のときだけ入る）。
 * 例外を使わない (-fno-exceptions) ので、libstdc++ の失敗は abort() になる。どこから来たかを調べる。
 * スタックにある「コード領域のアドレスらしい値」を並べる。addr2line で関数名にできる:
 *   arm-zephyr-eabi-addr2line -e build/zephyr/zephyr.elf -f -C <アドレス...>
 */
#include <stdint.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

void __wrap_abort(void)
{
	const uint32_t *sp = (const uint32_t *)__builtin_frame_address(0);
	int found = 0;

	printk("abort() called from %p\n", __builtin_return_address(0));
	printk("code addresses on the stack:\n");
	for (int i = 0; i < 400 && found < 24; i++) {
		uint32_t v = sp[i];

		if (v >= 0x08000000U && v < 0x08200000U && (v & 1U)) {
			printk("  %08x\n", (unsigned int)v);
			found++;
		}
	}
	k_panic();
	for (;;) {
	}
}
