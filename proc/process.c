/* ==========================================================================
 * proc/process.c - プロセス管理
 * ==========================================================================
 *
 * ■ プロセス生成の仕組み:
 *   1. PCB構造体を確保 (kmalloc)
 *   2. カーネルスタックを確保
 *   3. スタック上にiret/コンテキストスイッチ用のレジスタフレームを構築
 *   4. ESPをフレームの先頭に設定
 *
 *   スケジューラがこのプロセスに切り替えると、switch_context がESPを復元し、
 *   ret で構築したEIPに飛ぶことで、あたかもその関数が自然に呼ばれたように実行される。
 *
 * ■ 関数ポインタ void (*entry)(void):
 *   C/C++共通の概念。「引数なし、戻り値なしの関数へのポインタ」。
 *   C++では std::function<void()> やラムダに置き換えられることが多いが、
 *   Cでは生の関数ポインタが標準的。
 */
#include "process.h"
#include "scheduler.h"
#include "../mm/kheap.h"
#include "../mm/vmm.h"
#include "../kernel/gdt.h"
#include "../lib/string.h"
#include "../lib/printf.h"

static uint32_t next_pid = 1;  /* 次に割り当てるPID */

/* ==========================================================================
 * process_create - 新しいプロセスを作成
 *
 * entry:   プロセスのエントリポイント関数
 * is_user: 1ならユーザモード(Ring 3)、0ならカーネルモード(Ring 0)
 *
 * ★核心: スタック上にレジスタフレームを手動で構築する
 *   コンテキストスイッチ時に switch_context → (pop レジスタ) → ret の流れで
 *   entryに飛ぶように、スタックの内容を「あたかも途中で中断された」ように作り上げる。
 * ========================================================================== */
process_t *process_create(void (*entry)(void), int is_user) {
    /* PCB(Process Control Block)を確保。C++の new process_t に相当 */
    process_t *proc = (process_t *)kmalloc(sizeof(process_t));
    memset(proc, 0, sizeof(process_t));

    proc->pid = next_pid++;
    proc->state = PROCESS_READY;

    /* カーネルスタックを確保（4KiB、ページ境界アライン） */
    uint32_t stack = (uint32_t)kmalloc_aligned(KERNEL_STACK_SIZE);
    proc->kernel_stack = stack + KERNEL_STACK_SIZE;  /* スタックは上から下に伸びる */

    /* ページディレクトリはカーネルのものを共有（全プロセスが同じアドレス空間） */
    proc->page_directory = vmm_get_kernel_directory();

    if (is_user) {
        /* --- ユーザモードプロセス ---
         * iretで Ring 0→3 に遷移するためのスタックフレームを構築。
         * iret はスタックから EIP, CS, EFLAGS, ESP, SS を pop する。
         */
        uint32_t *sp = (uint32_t *)proc->kernel_stack;

        /* iretが期待するスタックレイアウト（上がスタックトップ）:
         *   SS      ← Ring変更時のみ
         *   ESP     ← Ring変更時のみ
         *   EFLAGS
         *   CS
         *   EIP     ← ここに entry を設定 → iret で entry に飛ぶ
         */
        *(--sp) = 0x23;            /* SS: ユーザデータセグメント (0x20 | RPL=3) */
        *(--sp) = stack + KERNEL_STACK_SIZE - 16; /* ESP: ユーザスタック */
        *(--sp) = 0x202;           /* EFLAGS: IF=1 (割り込み有効) */
        *(--sp) = 0x1B;            /* CS: ユーザコードセグメント (0x18 | RPL=3) */
        *(--sp) = (uint32_t)entry; /* EIP: エントリポイント ★ */

        /* pusha相当のレジスタ（初期値は全て0） */
        *(--sp) = 0; /* EAX */ *(--sp) = 0; /* ECX */
        *(--sp) = 0; /* EDX */ *(--sp) = 0; /* EBX */
        *(--sp) = 0; /* ESP */ *(--sp) = 0; /* EBP */
        *(--sp) = 0; /* ESI */ *(--sp) = 0; /* EDI */

        *(--sp) = 0x23; /* DS: ユーザデータセグメント */

        proc->esp = (uint32_t)sp;
    } else {
        /* --- カーネルモードタスク ---
         * 同一特権レベルでの iret（SS/ESPは不要）
         */
        uint32_t *sp = (uint32_t *)proc->kernel_stack;

        *(--sp) = 0x202;           /* EFLAGS: IF=1 */
        *(--sp) = 0x08;            /* CS: カーネルコードセグメント */
        *(--sp) = (uint32_t)entry; /* EIP: エントリポイント ★ */

        *(--sp) = 0; /* EAX */ *(--sp) = 0; /* ECX */
        *(--sp) = 0; /* EDX */ *(--sp) = 0; /* EBX */
        *(--sp) = 0; /* ESP */ *(--sp) = 0; /* EBP */
        *(--sp) = 0; /* ESI */ *(--sp) = 0; /* EDI */

        *(--sp) = 0x10; /* DS: カーネルデータセグメント */

        proc->esp = (uint32_t)sp;
    }

    kprintf("[process] Created PID %d (entry=0x%x, %s)\n",
            proc->pid, (uint32_t)entry, is_user ? "user" : "kernel");

    return proc;
}

/* --- プロセス終了 --- */
void process_exit(int status) {
    (void)status;  /* (void)キャスト: 「使わない引数」の警告を抑制するCのイディオム */
    process_t *current = process_get_current();
    if (current) {
        current->state = PROCESS_ZOMBIE;
        kprintf("[process] PID %d exited\n", current->pid);
    }
    schedule();    /* スケジューラに制御を渡す */
    for (;;) __asm__ volatile("hlt");  /* ここには到達しない */
}
