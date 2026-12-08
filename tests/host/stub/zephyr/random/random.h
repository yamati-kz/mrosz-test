#pragma once
#include <stddef.h>
#include <stdint.h>
/* PC テスト用: 呼ぶたびに違う値になればよい */
static inline void sys_rand_get(void *dst, size_t len)
{
	static uint8_t n = 0;
	for (size_t i = 0; i < len; i++) {
		((uint8_t *)dst)[i] = ++n;
	}
}
