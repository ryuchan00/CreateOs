/* ==========================================================================
 * kernel/idt.h - Interrupt Descriptor Table (IDT)
 * ==========================================================================
 *
 * ■ 割り込み（Interrupt）とは:
 *   CPUの通常の命令実行を一時中断して、特別な処理を行う仕組み。
 *   C++の例外（throw/catch）に似ているが、ハードウェアレベルで発生する。
 *
 *   3種類の割り込みがある:
 *   1. CPU例外（同期）: ゼロ除算、ページフォルト、不正命令など
 *      → プログラムの実行中にCPUが自動的に発生させる
 *   2. ハードウェア割り込み（非同期）: タイマー、キーボードなど
 *      → 外部デバイスがCPUに「処理してくれ」と通知する
 *   3. ソフトウェア割り込み: int 命令で明示的に発生
 *      → システムコール (int 0x80) で使用
 *
 * ■ IDTの役割:
 *   割り込み番号（0〜255）とハンドラ関数のアドレスの対応表。
 *   「割り込み0番が来たらこの関数を呼べ」という情報がIDTに入っている。
 *
 * ■ typedef の使い方（C++との違い）:
 *   C言語では struct を使うたびに struct キーワードが必要:
 *     struct registers regs;          // C言語
 *     registers regs;                 // C++
 *   typedef で名前を付けると struct を省略できる:
 *     typedef struct registers { ... } registers_t;
 *     registers_t regs;               // これでOK
 *   接尾辞 _t は「type」を表すC言語の慣例（POSIX由来）。
 */
#ifndef IDT_H
#define IDT_H

#include <stdint.h>

/* --- IDTエントリ構造体（1エントリ = 8バイト）---
 * GDTと同様に、ハードウェアが定めた固定レイアウト。
 */
struct idt_entry {
    uint16_t base_low;      /* ハンドラアドレス 下位16bit */
    uint16_t selector;      /* コードセグメントセレクタ（通常 0x08 = カーネルコード） */
    uint8_t  zero;          /* 常にゼロ（予約フィールド） */
    uint8_t  flags;         /* タイプ、DPL、Presentフラグ */
    uint16_t base_high;     /* ハンドラアドレス 上位16bit */
} __attribute__((packed));

/* flags の構成:
 *   bit 7:   Present (1=有効)
 *   bit 5-6: DPL (0=カーネルのみ, 3=ユーザからも呼べる)
 *   bit 4:   0（固定）
 *   bit 0-3: ゲートタイプ (0xE = 32bit Interrupt Gate)
 *
 *   0x8E = 1_00_0_1110 : Present, DPL=0, 32bit Interrupt Gate
 *   0xEE = 1_11_0_1110 : Present, DPL=3, 32bit Interrupt Gate（syscall用）
 */

/* --- IDTポインタ（lidt命令に渡す）--- */
struct idt_ptr {
    uint16_t limit;         /* IDT全体のサイズ - 1 */
    uint32_t base;          /* IDTの先頭アドレス */
} __attribute__((packed));

/* ==========================================================================
 * registers_t - 割り込み発生時のCPUレジスタ状態
 *
 * 割り込みが発生すると、以下の順でスタックに値が積まれる:
 *
 *   [CPUが自動的にpush]
 *     SS, ESP         (Ring変更時のみ。Ring 3→0の遷移で積まれる)
 *     EFLAGS          (フラグレジスタ)
 *     CS              (コードセグメント)
 *     EIP             (戻りアドレス)
 *     エラーコード    (一部の例外のみ。ない場合はISRスタブがダミー0をpush)
 *
 *   [ISRスタブがpush] (boot/idt.asm)
 *     割り込み番号
 *     pusha           (EAX,ECX,EDX,EBX,ESP,EBP,ESI,EDI)
 *     DS              (データセグメント)
 *
 * この構造体はスタック上のこれらの値にそのままマッピングされる。
 * ========================================================================== */
typedef struct registers {
    uint32_t ds;                                    /* データセグメント（ISRスタブが保存） */
    uint32_t edi, esi, ebp, esp, ebx, edx, ecx, eax; /* pusha で保存された汎用レジスタ */
    uint32_t int_no, err_code;                      /* 割り込み番号とエラーコード */
    uint32_t eip, cs, eflags, useresp, ss;          /* CPUが自動的にpush */
} registers_t;

/* --- 割り込みハンドラの関数ポインタ型 ---
 * C++では std::function<void(registers_t*)> に近い。
 * Cでは関数ポインタを typedef で定義するのが一般的。
 *
 * 読み方: 「registers_t* を引数に取り、void を返す関数へのポインタ」型に
 *         interrupt_handler_t という名前をつける。
 */
typedef void (*interrupt_handler_t)(registers_t *);

void idt_init(void);
void idt_set_gate(uint8_t num, uint32_t base, uint16_t selector, uint8_t flags);
void register_interrupt_handler(uint8_t n, interrupt_handler_t handler);

/* アセンブリ関数（boot/idt.asm で定義） */
extern void idt_flush(uint32_t idt_ptr);

#endif
