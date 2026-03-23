/* ==========================================================================
 * kernel/irq.c - PIC（Programmable Interrupt Controller）の設定
 * ==========================================================================
 *
 * ■ PIC (8259A) とは:
 *   キーボードやタイマーなどのハードウェアからの割り込み要求(IRQ)を
 *   受け付けて、CPUに通知するチップ。
 *
 *   PCにはマスターPICとスレーブPICの2つがあり、それぞれ8本のIRQ線を持つ。
 *   合計16本のIRQ (0-15) を処理できる。
 *
 *     マスターPIC (IRQ 0-7)  → INT 32-39 (リマップ後)
 *     スレーブPIC  (IRQ 8-15) → INT 40-47 (リマップ後)
 *
 * ■ なぜリマップが必要か:
 *   BIOSのデフォルトでは IRQ 0-7 が INT 8-15 にマップされている。
 *   しかし INT 8-15 はCPU例外（#DF, #TS, #NP, #SS, #GP等）と衝突する！
 *   → キーボード割り込み(IRQ1=INT9)がCPU例外と区別できなくなる
 *   → PICの設定を変更して、IRQをINT 32以降に移動（リマップ）する
 *
 * ■ EOI (End of Interrupt):
 *   割り込み処理が終わったことをPICに通知する信号。
 *   EOIを送らないと、PICは「まだ処理中」と思って次の割り込みをブロックする。
 *   → キーボードが2回目以降反応しなくなる典型的なバグの原因
 */
#include "irq.h"
#include "idt.h"
#include "io.h"

/* PICのI/Oポートアドレス */
#define PIC1_CMD    0x20    /* マスターPIC コマンドポート */
#define PIC1_DATA   0x21    /* マスターPIC データポート */
#define PIC2_CMD    0xA0    /* スレーブPIC コマンドポート */
#define PIC2_DATA   0xA1    /* スレーブPIC データポート */

/* --- PICリマップ ---
 * ICW (Initialization Command Words) を4段階で送信して初期化する。
 * 古いハードウェアインターフェースなので手順が固定的。
 */
static void pic_remap(void) {
    /* ICW1: 初期化開始（0x11 = 初期化 + ICW4が必要） */
    outb(PIC1_CMD, 0x11);
    io_wait();              /* 古いハードウェアのために短い遅延 */
    outb(PIC2_CMD, 0x11);
    io_wait();

    /* ICW2: ベクタオフセット設定（★最重要）
     * これでIRQ番号→INT番号の対応を変更する */
    outb(PIC1_DATA, 32);   /* マスター: IRQ 0 → INT 32 */
    io_wait();
    outb(PIC2_DATA, 40);   /* スレーブ: IRQ 8 → INT 40 */
    io_wait();

    /* ICW3: マスター/スレーブ接続設定
     * マスターのIRQ2ラインにスレーブが接続されている（PC/ATの設計） */
    outb(PIC1_DATA, 0x04); /* マスター: bit2=1 → IRQ2にスレーブあり */
    io_wait();
    outb(PIC2_DATA, 0x02); /* スレーブ: カスケードID = 2 */
    io_wait();

    /* ICW4: 動作モード設定（0x01 = 8086モード） */
    outb(PIC1_DATA, 0x01);
    io_wait();
    outb(PIC2_DATA, 0x01);
    io_wait();

    /* IMR (Interrupt Mask Register): すべてのIRQを有効にする
     * 0x00 = 全ビット0 = 全IRQマスク解除 */
    outb(PIC1_DATA, 0x00);
    outb(PIC2_DATA, 0x00);
}

/* --- IRQ初期化 --- */
void irq_init(void) {
    pic_remap();
}

/* --- EOI送信 ---
 * 各IRQハンドラ（timer_callback, keyboard_callback等）から呼ばれる。
 *
 * 重要: EOIを送り忘れると、そのIRQ以下の優先度の割り込みが永久にブロックされる。
 *       OS開発でキーボードが反応しなくなったら、まずEOI送信を確認すること。
 */
void irq_handler(registers_t *regs) {
    /* スレーブPIC (IRQ 8-15, INT 40-47) の場合、スレーブにもEOIを送る */
    if (regs->int_no >= 40) {
        outb(PIC2_CMD, 0x20);  /* スレーブPICにEOI */
    }
    /* マスターPICにEOI（常に必要） */
    outb(PIC1_CMD, 0x20);
}
