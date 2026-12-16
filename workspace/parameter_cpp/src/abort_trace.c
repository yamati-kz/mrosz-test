/*
 * デバッグ用: 致命的エラー（abort() など）のとき、スタックにあるコード領域のアドレスを表示する。
 * （-DABORT_TRACE=ON のときだけ入る）
 * 例外を使わない (-fno-exceptions) ので、libstdc++ の失敗は abort() になる。どこから来たかを調べる。
 * 表示されたアドレスは、addr2line で関数名にできる:
 *   arm-zephyr-eabi-addr2line -e build/zephyr/zephyr.elf -f -C <アドレス...>
 */
#include <stdint.h>
#include <zephyr/kernel.h>
#include <zephyr/fatal.h>
#include <zephyr/sys/printk.h>

void k_sys_fatal_error_handler(unsigned int reason, const struct arch_esf *esf)
{
	const uint32_t *sp = (const uint32_t *)esf;
	int found = 0;

	printk("fatal error %u, esf=%p\n", reason, (const void *)esf);
	printk("code addresses on the stack (nearest first):\n");
	if (sp != NULL) {
		for (int i = 0; i < 600 && found < 40; i++) {
			uint32_t v = sp[i];

			if (v >= 0x08000000U && v < 0x08200000U && (v & 1U)) {
				printk("  %08x\n", (unsigned int)v);
				found++;
			}
		}
	}
	k_fatal_halt(reason);
}
