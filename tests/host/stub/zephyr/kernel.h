#pragma once
#include <limits.h>
typedef struct { long t; } k_timeout_t;
#define K_SECONDS(s) ((k_timeout_t){(s)*1000L})
#define K_MSEC(s) ((k_timeout_t){(s)})
#define K_FOREVER ((k_timeout_t){-1})
struct k_sem { unsigned c, lim; };
struct k_mutex { int x; };
static inline void k_sem_init(k_sem*s,unsigned c,unsigned l){s->c=c;s->lim=l;}
static inline void k_sem_give(k_sem*s){ if(s->c<s->lim) s->c++; }
static inline int k_sem_take(k_sem*s,k_timeout_t){ if(s->c){s->c--;return 0;} return -11; }
static inline void k_mutex_init(k_mutex*){}
static inline int k_mutex_lock(k_mutex*,k_timeout_t){return 0;}
static inline int k_mutex_unlock(k_mutex*){return 0;}
static inline int k_sleep(k_timeout_t){return 0;}
static long long g_now_ms = 0;
static inline long long k_uptime_get(void){ return g_now_ms; }
