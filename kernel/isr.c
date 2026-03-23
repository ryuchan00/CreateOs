/* ==========================================================================
 * kernel/isr.c - CPU例外ハンドラ
 * ==========================================================================
 *
 * ■ CPU例外とは:
 *   プログラムの実行中にCPUが検出するエラー。C++の例外(throw/catch)と似ているが、
 *   ハードウェアレベルで発生する。
 *
 *   よく遭遇する例外:
 *   - #DE (0): ゼロ除算
 *   - #UD (6): 無効な命令（壊れたポインタにジャンプした等）
 *   - #GP (13): 一般保護例外（権限違反、不正なメモリアクセス等）
 *              → Linuxの "Segmentation fault" の正体
 *   - #PF (14): ページフォルト（存在しないページへのアクセス）
 *              → 仮想メモリ管理の核心。正常なページフォルトもある
 *
 * ■ C言語の配列初期化:
 *   static const char *arr[] = { "a", "b", "c" };
 *   C++と同じ。const char* は C文字列リテラルへのポインタ。
 *   C++の std::array<std::string_view, N> に近い。
 */
#include "isr.h"
#include "idt.h"
#include "panic.h"
#include "../lib/printf.h"

/* 例外名のテーブル（Intel SDMの例外一覧に対応） */
static const char *exception_messages[] = {
    "Division By Zero",             /* 0: #DE */
    "Debug",                        /* 1: #DB */
    "Non Maskable Interrupt",       /* 2: NMI */
    "Breakpoint",                   /* 3: #BP */
    "Overflow",                     /* 4: #OF */
    "Bound Range Exceeded",         /* 5: #BR */
    "Invalid Opcode",               /* 6: #UD */
    "Device Not Available",         /* 7: #NM */
    "Double Fault",                 /* 8: #DF */
    "Coprocessor Segment Overrun",  /* 9: （古い） */
    "Invalid TSS",                  /* 10: #TS */
    "Segment Not Present",          /* 11: #NP */
    "Stack-Segment Fault",          /* 12: #SS */
    "General Protection Fault",     /* 13: #GP ★最もよく見る */
    "Page Fault",                   /* 14: #PF ★ページング関連 */
    "Reserved",                     /* 15 */
    "x87 Floating-Point Exception", /* 16: #MF */
    "Alignment Check",              /* 17: #AC */
    "Machine Check",                /* 18: #MC */
    "SIMD Floating-Point Exception",/* 19: #XM */
    "Virtualization Exception",     /* 20 */
    "Reserved", "Reserved", "Reserved", "Reserved", "Reserved",
    "Reserved", "Reserved", "Reserved", "Reserved",
    "Security Exception",           /* 30 */
    "Reserved"                      /* 31 */
};

/* --- CPU例外のデフォルトハンドラ ---
 * registers_t* で全レジスタの状態を受け取れるので、デバッグ情報として出力する。
 * LinuxのOopsメッセージに相当する。
 */
static void exception_handler(registers_t *regs) {
    kprintf("\n=== EXCEPTION: %s (INT %d) ===\n",
            exception_messages[regs->int_no], regs->int_no);
    kprintf("  Error code: 0x%x\n", regs->err_code);
    kprintf("  EIP: 0x%x  CS: 0x%x  EFLAGS: 0x%x\n",
            regs->eip, regs->cs, regs->eflags);
    kprintf("  EAX: 0x%x  EBX: 0x%x  ECX: 0x%x  EDX: 0x%x\n",
            regs->eax, regs->ebx, regs->ecx, regs->edx);
    kprintf("  ESP: 0x%x  EBP: 0x%x  ESI: 0x%x  EDI: 0x%x\n",
            regs->esp, regs->ebp, regs->esi, regs->edi);

    /* 致命的な例外はパニック（システム停止） */
    if (regs->int_no == 8 || regs->int_no == 13 || regs->int_no == 14) {
        kernel_panic("Unrecoverable CPU exception");
    }
    /* 非致命的な例外はハンドラから復帰して実行を続ける */
}

/* --- ISR初期化: 全CPU例外にデフォルトハンドラを登録 --- */
void isr_init(void) {
    for (int i = 0; i < 32; i++) {
        register_interrupt_handler(i, exception_handler);
    }
}
