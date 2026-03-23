/* kernel/timer.h - PIT（Programmable Interval Timer）
 *
 * PITはPCに内蔵されたハードウェアタイマー。
 * 指定した周波数でIRQ0を発生させ、OS内部の時間管理の基盤となる。
 */
#ifndef TIMER_H
#define TIMER_H

#include <stdint.h>

void timer_init(uint32_t frequency);  /* frequency Hz で初期化 */
uint32_t timer_get_ticks(void);       /* 起動からの累積tick数を返す */

#endif
