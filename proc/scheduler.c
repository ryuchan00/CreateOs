/* ==========================================================================
 * proc/scheduler.c - ラウンドロビンスケジューラ
 * ==========================================================================
 *
 * ■ スケジューラの動作:
 *   タイマー割り込み(100Hz = 10msごと)の度にschedule()が呼ばれ、
 *   現在のプロセスを中断して次のREADYプロセスに切り替える。
 *
 *   プロセスA実行中 → タイマーIRQ → schedule() → プロセスBに切替
 *     → Bが10ms実行 → タイマーIRQ → schedule() → プロセスAに切替
 *     → 以下繰り返し（ラウンドロビン = 順番に回す）
 *
 * ■ 循環リンクリスト:
 *   プロセスリストは循環リンクリストで管理:
 *     procA → procB → procC → procA → ...（最後が最初を指す）
 *   C++の std::list は双方向リストだが、ここでは単方向の循環リスト。
 *
 * ■ extern キーワード:
 *   switch_context は proc/switch.asm で定義されたアセンブリ関数。
 *   extern で「他のファイルにある」と宣言する。C++と同じ。
 */
#include "scheduler.h"
#include "process.h"
#include "../kernel/gdt.h"
#include "../lib/printf.h"
#include "../lib/string.h"

/* アセンブリ関数: レジスタ保存→ESP切替→レジスタ復元 */
extern void switch_context(uint32_t *old_esp, uint32_t new_esp);

int scheduler_initialized = 0;       /* スケジューラが動作可能か */
static process_t *current_process = 0; /* 現在実行中のプロセス */
static process_t *process_list = 0;   /* 循環リストの先頭 */

/* --- スケジューラ初期化 --- */
void scheduler_init(void) {
    scheduler_initialized = 0;
    current_process = 0;
    process_list = 0;
    kprintf("[scheduler] Initialized\n");
}

/* --- プロセスをスケジューラに追加 ---
 * 循環リンクリストに挿入する。
 */
void scheduler_add(process_t *proc) {
    if (!process_list) {
        /* 最初のプロセス: 自分自身を指す（1要素の循環リスト） */
        process_list = proc;
        proc->next = proc;
    } else {
        /* リストの末尾に追加
         * last→next = process_list となっている要素（末尾）を探す */
        process_t *last = process_list;
        while (last->next != process_list) {
            last = last->next;
        }
        last->next = proc;          /* 旧末尾の次を新プロセスに */
        proc->next = process_list;  /* 新プロセスの次を先頭に（循環を維持） */
    }
}

/* --- 現在のプロセスを取得 --- */
process_t *process_get_current(void) {
    return current_process;
}

/* ==========================================================================
 * schedule - 次のREADYプロセスに切り替え
 *
 * タイマー割り込みハンドラ(timer_callback)から呼ばれる。
 *
 * 処理の流れ:
 *   1. 循環リストを辿って次のREADYプロセスを探す
 *   2. 現在のプロセスの状態を RUNNING → READY に変更
 *   3. 次のプロセスの状態を READY → RUNNING に変更
 *   4. TSSのカーネルスタックを更新（Ring 3→0遷移用）
 *   5. switch_context で実際にレジスタとスタックを切り替え
 * ========================================================================== */
void schedule(void) {
    if (!scheduler_initialized || !process_list) return;

    process_t *prev = current_process;
    process_t *next = current_process->next;

    /* 循環リストを辿って READYなプロセスを探す */
    while (next->state != PROCESS_READY && next != current_process) {
        next = next->next;
    }

    /* 自分しかREADYでなければ切り替えない */
    if (next == current_process && current_process->state == PROCESS_RUNNING) {
        return;
    }

    /* ZOMBIEしかいない場合もスキップ */
    if (next->state != PROCESS_READY) {
        return;
    }

    /* 状態を更新 */
    if (prev->state == PROCESS_RUNNING) {
        prev->state = PROCESS_READY;   /* 前のプロセスをREADYに戻す */
    }
    next->state = PROCESS_RUNNING;     /* 次のプロセスをRUNNINGに */
    current_process = next;

    /* TSSのカーネルスタックを更新
     * ユーザモードプロセスがsyscallや割り込みでRing 0に遷移する時、
     * CPUはTSSのesp0フィールドからカーネルスタックのアドレスを取得する */
    tss_set_kernel_stack(next->kernel_stack);

    /* ★コンテキストスイッチ★
     * prevのレジスタ状態をスタックに保存し、nextのスタックからレジスタを復元。
     * switch_context が return すると、nextプロセスの文脈で実行が再開される。 */
    switch_context(&prev->esp, next->esp);
}
