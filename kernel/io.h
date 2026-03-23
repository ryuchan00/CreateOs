/* ==========================================================================
 * kernel/io.h - I/Oポート操作のインラインアセンブリ
 * ==========================================================================
 *
 * ■ このファイルの役割:
 *   x86 CPUはメモリとは別に「I/Oポート空間」を持っている（0x0000〜0xFFFF）。
 *   キーボード、タイマー、VGAなどのハードウェアは特定のポート番号に
 *   読み書きすることで制御する。
 *
 *   C++では直接 in/out 命令を使えないので、インラインアセンブリで
 *   これらの命令をラップしている。
 *
 * ■ C言語のヘッダガード:
 *   C++の #pragma once と同じ役割。
 *   #ifndef〜#endif で二重インクルードを防ぐ。
 *   C言語には #pragma once がないため（C++では使えるが非標準）、
 *   この伝統的な方法が一般的。
 *
 * ■ static inline の意味:
 *   C++の inline と似ているが、Cでは少し事情が異なる。
 *   - static: このヘッダをインクルードした各 .c ファイルごとに独立したコピーを持つ
 *             （C言語にはC++のようなODR統一規則がないため、staticが必要）
 *   - inline: コンパイラに「関数呼び出しではなく、呼び出し元に展開してほしい」と要求
 *
 * ■ GCCインラインアセンブリの読み方:
 *   __asm__ volatile("命令" : 出力 : 入力 : 破壊リスト);
 *   - volatile: コンパイラの最適化で削除しないでほしい
 *   - "=a"(ret): eaxレジスタの値を変数retに出力（= は書き込み）
 *   - "Nd"(port): port変数をedxまたは即値で入力（N = 0-255の即値も可）
 *   - "a"(val): val変数をeaxレジスタ経由で入力
 */
#ifndef IO_H
#define IO_H

#include <stdint.h>
/* ↑ uint8_t, uint16_t, uint32_t などの固定幅整数型。
 *   C++でも <cstdint> として使えるが、Cでは <stdint.h> を使う。
 *   -ffreestanding でも GCC が提供してくれる数少ないヘッダの一つ。
 */

/* --- ポートから1バイト読み込み (IN命令) ---
 * 使用例: uint8_t scancode = inb(0x60);  // キーボードからスキャンコードを読む
 */
static inline uint8_t inb(uint16_t port) {
    uint8_t ret;
    __asm__ volatile("inb %1, %0" : "=a"(ret) : "Nd"(port));
    /* ↑ inb命令: ポートから1バイト読んでALレジスタに格納
     *   %0 → ret(出力, eax)
     *   %1 → port(入力, edxまたは即値)
     */
    return ret;
}

/* --- ポートに1バイト書き込み (OUT命令) ---
 * 使用例: outb(0x20, 0x20);  // PICにEOI(End of Interrupt)を送信
 */
static inline void outb(uint16_t port, uint8_t val) {
    __asm__ volatile("outb %0, %1" : : "a"(val), "Nd"(port));
    /* ↑ outb命令: ALレジスタの値をポートに書き込み
     *   出力なし（: の後が空）
     *   %0 → val(入力, eax)
     *   %1 → port(入力, edxまたは即値)
     */
}

/* --- ポートから2バイト読み込み ---
 * あまり使わないが、一部のハードウェア（ATA等）で必要
 */
static inline uint16_t inw(uint16_t port) {
    uint16_t ret;
    __asm__ volatile("inw %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

/* --- I/O待機（短い遅延）---
 * 古いハードウェアはI/Oが遅いため、連続してポートアクセスすると
 * タイミング的に間に合わないことがある。
 * ポート0x80（POST診断用、通常未使用）に書き込むことで約1μsの遅延を作る。
 */
static inline void io_wait(void) {
    outb(0x80, 0);
}

#endif
