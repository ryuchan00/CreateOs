/* ==========================================================================
 * drivers/vga.h - VGAテキストモードドライバ
 * ==========================================================================
 *
 * ■ VGAテキストモードとは:
 *   PCの画面に文字を表示する最も原始的な方法。
 *   物理アドレス 0xB8000 にある4000バイトのメモリ（ビデオRAM）に
 *   直接書き込むと、80x25文字のテキストとして画面に表示される。
 *
 *   GPUドライバなどは不要。BIOSが起動時にVGAをテキストモードに設定してくれるため、
 *   メモリに書き込むだけで動く。
 *
 * ■ VGAバッファのフォーマット:
 *   各文字は2バイト:
 *     [下位バイト] ASCII文字コード
 *     [上位バイト] 属性（前景色4bit + 背景色4bit）
 *
 *   例: 白文字・黒背景で 'A' を表示 → 0x0741
 *       0x07 = 属性（白=7, 黒背景=0）
 *       0x41 = 'A' のASCIIコード
 *
 * ■ C言語のenum:
 *   C++のenum classとは違い、C言語のenumは暗黙的にintに変換される。
 *   名前空間もないので、列挙値がグローバルに展開される。
 *   そのため VGA_BLACK のようにプレフィックスをつけて衝突を避ける。
 */
#ifndef VGA_H
#define VGA_H

#include <stdint.h>

/* VGAカラーコード（4bitで表現。0〜15） */
enum vga_color {
    VGA_BLACK        = 0,
    VGA_BLUE         = 1,
    VGA_GREEN        = 2,
    VGA_CYAN         = 3,
    VGA_RED          = 4,
    VGA_MAGENTA      = 5,
    VGA_BROWN        = 6,
    VGA_LIGHT_GREY   = 7,
    VGA_DARK_GREY    = 8,   /* 8以降は「明るい」バリエーション */
    VGA_LIGHT_BLUE   = 9,
    VGA_LIGHT_GREEN  = 10,
    VGA_LIGHT_CYAN   = 11,
    VGA_LIGHT_RED    = 12,
    VGA_LIGHT_MAGENTA= 13,
    VGA_YELLOW       = 14,
    VGA_WHITE        = 15,
};

/* VGA定数 */
#define VGA_WIDTH  80       /* 1行の文字数 */
#define VGA_HEIGHT 25       /* 行数 */
#define VGA_BUFFER 0xB8000  /* VGAテキストバッファの物理アドレス */

void vga_init(void);
void vga_clear(void);
void vga_putchar(char c);
void vga_puts(const char *str);
void vga_set_color(uint8_t fg, uint8_t bg);
void vga_move_cursor(int x, int y);

#endif
