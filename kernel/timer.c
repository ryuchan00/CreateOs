/* ==========================================================================
 * kernel/timer.c - PIT（Programmable Interval Timer）ドライバ
 * ==========================================================================
 *
 * ■ PITとは:
 *   Intel 8253/8254 互換のハードウェアタイマー。基本周波数 1,193,182 Hz。
 *   分周比を設定することで任意の周波数でIRQ0割り込みを発生させる。
 *
 *   例: 100Hz にしたい場合 → 1,193,182 / 100 = 11,931 (分周比)
 *       → 約10msごとにIRQ0が発生する
 *
 * ■ タイマーの用途:
 *   - スケジューラのトリガー（10msごとにプロセスを切り替え）
 *   - 時間計測（tick_count × 10ms = 経過時間）
 *   - sleep系関数の基盤
 *
 * ■ volatile キーワード:
 *   C++と同じ意味。「この変数は割り込みハンドラ等から非同期に変更される可能性がある」
 *   とコンパイラに伝える。volatileがないと、コンパイラが最適化で
 *   「この変数は変わらないからレジスタにキャッシュしよう」としてしまい、
 *   割り込みハンドラでの変更が反映されなくなる。
 *
 *   C++の std::atomic とは異なり、アトミック性は保証しない。
 *   OS開発のシングルCPU環境では volatile で十分。
 */
#include "timer.h"
#include "idt.h"
#include "irq.h"
#include "io.h"
#include "../lib/printf.h"

/* scheduler.c で定義。スケジューラが準備完了かどうか */
extern void schedule(void);
extern int scheduler_initialized;

/* PITのI/Oポート */
#define PIT_CHANNEL0    0x40    /* チャネル0 データポート */
#define PIT_CMD         0x43    /* コマンドレジスタ */
#define PIT_BASE_FREQ   1193182 /* PITの基本周波数 (Hz) */

static volatile uint32_t tick_count = 0;  /* 起動からの累積tick数 */

/* --- タイマー割り込みハンドラ（IRQ0 = INT 32）---
 * 10msごとに呼ばれる（100Hzの場合）。
 */
static void timer_callback(registers_t *regs) {
    tick_count++;

    /* PICにEOI（End of Interrupt）を送信。これを忘れると次のIRQが来ない！ */
    irq_handler(regs);

    /* スケジューラが初期化済みなら、プロセス切り替えを試みる */
    if (scheduler_initialized) {
        schedule();
    }
}

/* --- PITを指定周波数で初期化 --- */
void timer_init(uint32_t frequency) {
    uint32_t divisor = PIT_BASE_FREQ / frequency;

    /* コマンドレジスタに設定:
     * 0x36 = チャネル0(00) | アクセスモード:LoHi(11) | モード3:矩形波(011) | バイナリ(0)
     * モード3は連続的にパルスを生成する（タイマー向き） */
    outb(PIT_CMD, 0x36);

    /* 分周比を設定（下位バイト→上位バイトの順で送信） */
    outb(PIT_CHANNEL0, (uint8_t)(divisor & 0xFF));
    outb(PIT_CHANNEL0, (uint8_t)((divisor >> 8) & 0xFF));

    /* タイマー割り込みハンドラを登録（INT 32 = IRQ 0） */
    register_interrupt_handler(32, timer_callback);

    kprintf("[timer] Initialized at %d Hz (divisor=%d)\n", frequency, divisor);
}

/* --- 現在のtick数を取得 --- */
uint32_t timer_get_ticks(void) {
    return tick_count;
}
