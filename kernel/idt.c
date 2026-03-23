/* ==========================================================================
 * kernel/idt.c - IDT（Interrupt Descriptor Table）のセットアップ
 * ==========================================================================
 *
 * ■ IDTの256エントリの割り当て:
 *   INT 0-31:   CPU例外（ゼロ除算、ページフォルト等）
 *   INT 32-47:  ハードウェア割り込み（IRQ 0-15をPICでリマップ）
 *   INT 48-127: 未使用
 *   INT 128:    システムコール (int 0x80)
 *   INT 129-255: 未使用
 *
 * ■ C言語の extern 宣言:
 *   C++と同じく、他のファイルで定義された関数/変数を参照する宣言。
 *   ただしCにはname manglingがないので、アセンブリの関数名がそのまま使える。
 *   C++では extern "C" ブロックで囲む必要がある。
 *
 * ■ 関数ポインタ配列:
 *   interrupt_handlers[256] は関数ポインタの配列。
 *   C++では std::array<std::function<...>, 256> に近いが、
 *   Cでは生の関数ポインタ配列を使う。NULLチェックが必須。
 */
#include "idt.h"
#include "../lib/string.h"

#define IDT_ENTRIES 256

static struct idt_entry idt[IDT_ENTRIES];   /* IDTテーブル本体 */
static struct idt_ptr   idtp;              /* lidt命令に渡すポインタ */

/* 割り込みハンドラテーブル: 各番号に対応するCの関数ポインタ */
static interrupt_handler_t interrupt_handlers[IDT_ENTRIES];

/* --- IDTエントリを設定 ---
 * num:      割り込み番号 (0-255)
 * base:     ハンドラ関数のアドレス
 * selector: コードセグメント（通常 0x08 = カーネルコード）
 * flags:    アクセスフラグ（0x8E=カーネルのみ, 0xEE=ユーザからも可）
 */
void idt_set_gate(uint8_t num, uint32_t base, uint16_t selector, uint8_t flags) {
    idt[num].base_low  = base & 0xFFFF;          /* アドレス下位16bit */
    idt[num].base_high = (base >> 16) & 0xFFFF;  /* アドレス上位16bit */
    idt[num].selector  = selector;
    idt[num].zero      = 0;
    idt[num].flags     = flags;
}

/* --- 割り込みハンドラを登録 ---
 * 各ドライバが自分のハンドラを登録する時に使う。
 * 例: register_interrupt_handler(32, timer_callback);
 *     → INT 32（タイマーIRQ）が来たら timer_callback() を呼ぶ
 */
void register_interrupt_handler(uint8_t n, interrupt_handler_t handler) {
    interrupt_handlers[n] = handler;
}

/* ==========================================================================
 * isr_handler - ISR/IRQスタブから呼ばれる共通ハンドラ（C側）
 *
 * boot/idt.asm の isr_common_stub がこの関数を call する。
 * regs にはスタック上のレジスタ情報がマッピングされている。
 *
 * 処理の流れ:
 *   割り込み発生 → ISRスタブ(ASM) → isr_common_stub(ASM) → isr_handler(C)
 *                                                            → 登録されたハンドラ
 * ========================================================================== */
void isr_handler(registers_t *regs) {
    /* 登録されたハンドラがあれば呼ぶ（NULLチェック） */
    if (interrupt_handlers[regs->int_no]) {
        interrupt_handlers[regs->int_no](regs);
    }
    /* ハンドラが登録されていない割り込みは無視（安全に復帰） */
}

/* --- ISRスタブの extern 宣言（boot/idt.asm で定義） ---
 *
 * アセンブリで書かれた32+16+1=49個のスタブ関数。
 * 各スタブは:
 *   1. エラーコード（無い場合はダミー0）をpush
 *   2. 割り込み番号をpush
 *   3. isr_common_stub にjmp
 * という3行程度の短い関数。
 *
 * なぜCではなくアセンブリか:
 *   割り込み発生時のレジスタ保存/復元は非常に低レベルな操作で、
 *   Cコンパイラが生成するプロローグ/エピローグとは両立しないため。
 */

/* CPU例外 (0-31) */
extern void isr0(void);  extern void isr1(void);  extern void isr2(void);
extern void isr3(void);  extern void isr4(void);  extern void isr5(void);
extern void isr6(void);  extern void isr7(void);  extern void isr8(void);
extern void isr9(void);  extern void isr10(void); extern void isr11(void);
extern void isr12(void); extern void isr13(void); extern void isr14(void);
extern void isr15(void); extern void isr16(void); extern void isr17(void);
extern void isr18(void); extern void isr19(void); extern void isr20(void);
extern void isr21(void); extern void isr22(void); extern void isr23(void);
extern void isr24(void); extern void isr25(void); extern void isr26(void);
extern void isr27(void); extern void isr28(void); extern void isr29(void);
extern void isr30(void); extern void isr31(void);

/* ハードウェア割り込み (IRQ 0-15) */
extern void irq0(void);  extern void irq1(void);  extern void irq2(void);
extern void irq3(void);  extern void irq4(void);  extern void irq5(void);
extern void irq6(void);  extern void irq7(void);  extern void irq8(void);
extern void irq9(void);  extern void irq10(void); extern void irq11(void);
extern void irq12(void); extern void irq13(void); extern void irq14(void);
extern void irq15(void);

/* システムコール (int 0x80 = 128) */
extern void isr128(void);

/* ==========================================================================
 * idt_init - IDT初期化
 *
 * 全256エントリを設定してCPUにロードする。
 * ========================================================================== */
void idt_init(void) {
    idtp.limit = sizeof(idt) - 1;
    idtp.base  = (uint32_t)&idt;

    /* 全エントリをゼロクリア（未使用エントリはPresent=0で無効になる） */
    memset(&idt, 0, sizeof(idt));

    /* --- CPU例外 (ISR 0-31) ---
     * flags = 0x8E: Present=1, DPL=0（カーネルモードのみ）, 32bit Interrupt Gate
     * selector = 0x08: カーネルコードセグメント
     */
    idt_set_gate(0,  (uint32_t)isr0,  0x08, 0x8E);
    idt_set_gate(1,  (uint32_t)isr1,  0x08, 0x8E);
    idt_set_gate(2,  (uint32_t)isr2,  0x08, 0x8E);
    idt_set_gate(3,  (uint32_t)isr3,  0x08, 0x8E);
    idt_set_gate(4,  (uint32_t)isr4,  0x08, 0x8E);
    idt_set_gate(5,  (uint32_t)isr5,  0x08, 0x8E);
    idt_set_gate(6,  (uint32_t)isr6,  0x08, 0x8E);
    idt_set_gate(7,  (uint32_t)isr7,  0x08, 0x8E);
    idt_set_gate(8,  (uint32_t)isr8,  0x08, 0x8E);
    idt_set_gate(9,  (uint32_t)isr9,  0x08, 0x8E);
    idt_set_gate(10, (uint32_t)isr10, 0x08, 0x8E);
    idt_set_gate(11, (uint32_t)isr11, 0x08, 0x8E);
    idt_set_gate(12, (uint32_t)isr12, 0x08, 0x8E);
    idt_set_gate(13, (uint32_t)isr13, 0x08, 0x8E);
    idt_set_gate(14, (uint32_t)isr14, 0x08, 0x8E);
    idt_set_gate(15, (uint32_t)isr15, 0x08, 0x8E);
    idt_set_gate(16, (uint32_t)isr16, 0x08, 0x8E);
    idt_set_gate(17, (uint32_t)isr17, 0x08, 0x8E);
    idt_set_gate(18, (uint32_t)isr18, 0x08, 0x8E);
    idt_set_gate(19, (uint32_t)isr19, 0x08, 0x8E);
    idt_set_gate(20, (uint32_t)isr20, 0x08, 0x8E);
    idt_set_gate(21, (uint32_t)isr21, 0x08, 0x8E);
    idt_set_gate(22, (uint32_t)isr22, 0x08, 0x8E);
    idt_set_gate(23, (uint32_t)isr23, 0x08, 0x8E);
    idt_set_gate(24, (uint32_t)isr24, 0x08, 0x8E);
    idt_set_gate(25, (uint32_t)isr25, 0x08, 0x8E);
    idt_set_gate(26, (uint32_t)isr26, 0x08, 0x8E);
    idt_set_gate(27, (uint32_t)isr27, 0x08, 0x8E);
    idt_set_gate(28, (uint32_t)isr28, 0x08, 0x8E);
    idt_set_gate(29, (uint32_t)isr29, 0x08, 0x8E);
    idt_set_gate(30, (uint32_t)isr30, 0x08, 0x8E);
    idt_set_gate(31, (uint32_t)isr31, 0x08, 0x8E);

    /* --- ハードウェア割り込み (IRQ 0-15 → INT 32-47) --- */
    idt_set_gate(32, (uint32_t)irq0,  0x08, 0x8E);
    idt_set_gate(33, (uint32_t)irq1,  0x08, 0x8E);
    idt_set_gate(34, (uint32_t)irq2,  0x08, 0x8E);
    idt_set_gate(35, (uint32_t)irq3,  0x08, 0x8E);
    idt_set_gate(36, (uint32_t)irq4,  0x08, 0x8E);
    idt_set_gate(37, (uint32_t)irq5,  0x08, 0x8E);
    idt_set_gate(38, (uint32_t)irq6,  0x08, 0x8E);
    idt_set_gate(39, (uint32_t)irq7,  0x08, 0x8E);
    idt_set_gate(40, (uint32_t)irq8,  0x08, 0x8E);
    idt_set_gate(41, (uint32_t)irq9,  0x08, 0x8E);
    idt_set_gate(42, (uint32_t)irq10, 0x08, 0x8E);
    idt_set_gate(43, (uint32_t)irq11, 0x08, 0x8E);
    idt_set_gate(44, (uint32_t)irq12, 0x08, 0x8E);
    idt_set_gate(45, (uint32_t)irq13, 0x08, 0x8E);
    idt_set_gate(46, (uint32_t)irq14, 0x08, 0x8E);
    idt_set_gate(47, (uint32_t)irq15, 0x08, 0x8E);

    /* --- システムコール (int 0x80 = INT 128) ---
     * flags = 0xEE: Present=1, DPL=3（★ ユーザモードからも呼べる）, 32bit Interrupt Gate
     * DPL=3にしないと、ユーザプログラムから int 0x80 した時にGPF(一般保護例外)が出る
     */
    idt_set_gate(128, (uint32_t)isr128, 0x08, 0xEE);

    /* IDTをCPUにロード */
    idt_flush((uint32_t)&idtp);
}
