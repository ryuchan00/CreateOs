/* ==========================================================================
 * drivers/vga.c - VGAテキストモードドライバの実装
 * ==========================================================================
 *
 * ■ 仕組み:
 *   VGAバッファ(0xB8000)に直接書き込んで画面表示を行う。
 *   80x25テキストモードで、各文字は2バイト（文字コード + 属性バイト）。
 *
 *   バッファは uint16_t の配列として扱う:
 *     buffer[y * 80 + x] = (属性 << 8) | 文字コード
 *
 * ■ C++との違い - ポインタのキャスト:
 *   (uint16_t *)0xB8000 のように整数からポインタへ直接キャストする。
 *   C++では reinterpret_cast<uint16_t*>(0xB8000) と書く。
 *   OS開発ではハードウェアのアドレスが既知なので、この手法が一般的。
 *
 * ■ static 変数:
 *   C言語の static グローバル変数は「このファイル内だけで見える」の意味。
 *   C++の無名名前空間 (namespace { }) と同じ効果で、
 *   他のファイルから直接アクセスされるのを防ぐ。
 */
#include "vga.h"
#include "../kernel/io.h"
#include "../lib/string.h"

/* --- ファイルスコープの変数（C++のprivateメンバに相当） --- */
static uint16_t *vga_buffer = (uint16_t *)VGA_BUFFER;  /* VGAメモリへのポインタ */
static int cursor_x = 0;       /* カーソルX位置（0〜79） */
static int cursor_y = 0;       /* カーソルY位置（0〜24） */
static uint8_t current_color = 0x07; /* 属性バイト: 白文字(7) + 黒背景(0) */

/* --- 文字と属性からVGAエントリ(16bit)を作成 ---
 * C++ならメソッドにするところだが、Cでは普通の関数として定義する。
 * static にすることでこのファイル外からは見えない（privateと同じ効果）。
 */
static uint16_t vga_entry(char c, uint8_t color) {
    return (uint16_t)c | ((uint16_t)color << 8);
    /* 例: vga_entry('A', 0x07) → 0x0741
     *   下位8bit: 'A' = 0x41
     *   上位8bit: 0x07（白文字・黒背景）
     */
}

/* --- ハードウェアカーソルを更新 ---
 * VGA CRTCレジスタ（CRT Controller）経由でカーソル位置を設定。
 * テキストカーソルの点滅位置がここで指定した場所に移動する。
 *
 * CRTCレジスタの使い方:
 *   ポート0x3D4にレジスタ番号を書き、ポート0x3D5でデータを読み書き。
 *   レジスタ14 = カーソル位置の上位バイト
 *   レジスタ15 = カーソル位置の下位バイト
 */
static void update_cursor(void) {
    uint16_t pos = cursor_y * VGA_WIDTH + cursor_x;
    outb(0x3D4, 14);            /* レジスタ14を選択 */
    outb(0x3D5, pos >> 8);      /* 位置の上位バイトを書き込み */
    outb(0x3D4, 15);            /* レジスタ15を選択 */
    outb(0x3D5, pos & 0xFF);    /* 位置の下位バイトを書き込み */
}

/* --- 画面スクロール ---
 * カーソルが最下行（25行目）を超えたら、全体を1行上にずらす。
 * C++の std::memmove に相当する処理。
 */
static void scroll(void) {
    if (cursor_y >= VGA_HEIGHT) {
        /* 2行目以降のデータを1行分上にコピー（80文字 × 24行 × 2バイト） */
        memcpy(vga_buffer, vga_buffer + VGA_WIDTH,
               VGA_WIDTH * (VGA_HEIGHT - 1) * 2);
        /* 最下行を空白で埋める */
        for (int i = 0; i < VGA_WIDTH; i++) {
            vga_buffer[(VGA_HEIGHT - 1) * VGA_WIDTH + i] =
                vga_entry(' ', current_color);
        }
        cursor_y = VGA_HEIGHT - 1;
    }
}

/* --- VGA初期化 --- */
void vga_init(void) {
    vga_clear();
}

/* --- 画面クリア: 全文字を空白で埋める --- */
void vga_clear(void) {
    for (int i = 0; i < VGA_WIDTH * VGA_HEIGHT; i++) {
        vga_buffer[i] = vga_entry(' ', current_color);
    }
    cursor_x = 0;
    cursor_y = 0;
    update_cursor();
}

/* --- 1文字出力 ---
 * 改行(\n)、タブ(\t)、バックスペース(\b)などの制御文字も処理する。
 * C++の std::cout.put(c) に近いが、ハードウェア直接制御。
 */
void vga_putchar(char c) {
    if (c == '\n') {
        /* 改行: X=0にリセットしてY+1 */
        cursor_x = 0;
        cursor_y++;
    } else if (c == '\r') {
        /* キャリッジリターン: 行頭に戻る（改行はしない） */
        cursor_x = 0;
    } else if (c == '\t') {
        /* タブ: 4文字刻みの位置に揃える */
        cursor_x = (cursor_x + 4) & ~3;  /* ビット演算で4の倍数に切り上げ */
        if (cursor_x >= VGA_WIDTH) {
            cursor_x = 0;
            cursor_y++;
        }
    } else if (c == '\b') {
        /* バックスペース: 1文字戻って空白で上書き */
        if (cursor_x > 0) {
            cursor_x--;
            vga_buffer[cursor_y * VGA_WIDTH + cursor_x] =
                vga_entry(' ', current_color);
        }
    } else {
        /* 通常の文字: バッファに書き込み */
        vga_buffer[cursor_y * VGA_WIDTH + cursor_x] =
            vga_entry(c, current_color);
        cursor_x++;
        if (cursor_x >= VGA_WIDTH) {
            cursor_x = 0;
            cursor_y++;
        }
    }
    scroll();          /* 必要ならスクロール */
    update_cursor();   /* ハードウェアカーソルを更新 */
}

/* --- 文字列出力 --- */
void vga_puts(const char *str) {
    while (*str) {
        vga_putchar(*str++);
    }
}

/* --- 文字色設定 ---
 * fg: 前景色（0〜15）、bg: 背景色（0〜15）
 * 属性バイト = 前景色(下位4bit) | 背景色(上位4bit)
 */
void vga_set_color(uint8_t fg, uint8_t bg) {
    current_color = fg | (bg << 4);
}

/* --- カーソル位置設定 --- */
void vga_move_cursor(int x, int y) {
    cursor_x = x;
    cursor_y = y;
    update_cursor();
}
