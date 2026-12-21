/* scouting への返事 (#63)。mros_z_core.c から呼ぶ内部の関数 */
#ifndef MROS_Z_SCOUT_H_
#define MROS_Z_SCOUT_H_

#include <zenoh-pico.h>

/* session の zid で、Scout に Hello を返すスレッドを始める（2 回目以降は zid だけ入れ替える） */
int mros_z_scout_answer_start(const z_loaned_session_t *session);

#endif /* MROS_Z_SCOUT_H_ */
