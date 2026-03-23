/* proc/scheduler.h - ラウンドロビンスケジューラ
 *
 * スケジューラは「どのプロセスにCPUを使わせるか」を決める。
 * ラウンドロビン = 順番に一定時間ずつ実行権を渡す方式。
 */
#ifndef SCHEDULER_H
#define SCHEDULER_H

#include "process.h"

void scheduler_init(void);
void scheduler_add(process_t *proc);
void schedule(void);                    /* 次のプロセスに切り替え */
process_t *process_get_current(void);   /* 現在実行中のプロセスを取得 */

extern int scheduler_initialized;       /* timer.c から参照されるフラグ */

#endif
