/* ==========================================================================
 * kernel/keyboard.c - PS/2キーボードドライバ
 * ==========================================================================
 *
 * ■ PS/2キーボードの仕組み:
 *   キーを押す/離すたびに、キーボードコントローラがIRQ1を発生させる。
 *   I/Oポート 0x60 からスキャンコード（キー番号）を読み取り、
 *   ASCIIコードに変換してリングバッファに格納する。
 *
 * ■ スキャンコード:
 *   キーボードの各キーに割り当てられた番号。ASCIIとは別の体系。
 *   例: 'A'キーのスキャンコードは0x1E（ASCIIの0x41とは無関係）
 *   キーを離した時は、スキャンコードに0x80が加算される（最上位ビットが1）。
 *   例: 'A'キーを離す → 0x9E (= 0x1E | 0x80)
 *
 * ■ リングバッファ:
 *   C++の std::queue のような先入先出(FIFO)構造。
 *   固定サイズの配列を環状に使い、read/writeインデックスで管理する。
 *   キーボードIRQ（非同期）とシェル（メインループ）の間のデータ受け渡しに使用。
 *
 *   割り込みハンドラ内では動的メモリ確保ができないため、
 *   固定サイズのリングバッファが定番。
 */
#include "keyboard.h"
#include "idt.h"
#include "irq.h"
#include "io.h"
#include "../lib/printf.h"

#define KEYBOARD_DATA_PORT   0x60   /* スキャンコードを読み取るポート */
#define KEYBOARD_STATUS_PORT 0x64   /* キーボードコントローラのステータス */
#define KB_BUFFER_SIZE       256    /* リングバッファのサイズ */

/* --- スキャンコード → ASCII 変換テーブル（USキーボード配列、Shift無し）---
 * テーブルのインデックスがスキャンコード、値がASCII文字。
 * 0 はマッピングなし（特殊キー等）。
 */
static const char scancode_to_ascii[] = {
    0,  27, '1','2','3','4','5','6','7','8','9','0','-','=','\b',
    '\t','q','w','e','r','t','y','u','i','o','p','[',']','\n',
    0,  'a','s','d','f','g','h','j','k','l',';','\'','`',
    0,  '\\','z','x','c','v','b','n','m',',','.','/',0,
    '*', 0, ' '
};

/* Shift押下時のテーブル（大文字・記号） */
static const char scancode_to_ascii_shift[] = {
    0,  27, '!','@','#','$','%','^','&','*','(',')','_','+','\b',
    '\t','Q','W','E','R','T','Y','U','I','O','P','{','}','\n',
    0,  'A','S','D','F','G','H','J','K','L',':','"','~',
    0,  '|','Z','X','C','V','B','N','M','<','>','?',0,
    '*', 0, ' '
};

/* --- リングバッファ ---
 * kb_buffer[write_idx] に書き込み、kb_buffer[read_idx] から読み出す。
 * write_idx == read_idx なら空。
 * (write_idx + 1) % SIZE == read_idx なら満杯。
 *
 * volatile: 割り込みハンドラ（非同期）とメインループの両方からアクセスされるため、
 *           コンパイラの最適化で変更が見えなくなるのを防ぐ。
 */
static char kb_buffer[KB_BUFFER_SIZE];
static volatile int kb_read_idx = 0;
static volatile int kb_write_idx = 0;

static int shift_pressed = 0;  /* Shiftキーの押下状態 */

/* リングバッファに1文字追加（割り込みハンドラから呼ばれる） */
static void kb_buffer_put(char c) {
    int next = (kb_write_idx + 1) % KB_BUFFER_SIZE;
    if (next != kb_read_idx) {  /* バッファが満杯でなければ */
        kb_buffer[kb_write_idx] = c;
        kb_write_idx = next;
    }
    /* 満杯の場合は入力を捨てる（オーバーフロー防止） */
}

/* --- キーボード割り込みハンドラ（IRQ1 = INT 33）---
 * キーが押される/離されるたびに呼ばれる。
 */
static void keyboard_callback(registers_t *regs) {
    /* データポートからスキャンコードを読む */
    uint8_t scancode = inb(KEYBOARD_DATA_PORT);

    if (scancode & 0x80) {
        /* --- キーリリース（最上位ビットが1）--- */
        uint8_t released = scancode & 0x7F;  /* 0x80を除去してキー番号を取得 */
        if (released == 0x2A || released == 0x36) {
            /* Left Shift(0x2A) または Right Shift(0x36) を離した */
            shift_pressed = 0;
        }
    } else {
        /* --- キープレス --- */
        if (scancode == 0x2A || scancode == 0x36) {
            /* Shiftキーが押された */
            shift_pressed = 1;
        } else if (scancode < sizeof(scancode_to_ascii)) {
            /* 変換テーブルの範囲内なら ASCII に変換 */
            char c;
            if (shift_pressed) {
                c = scancode_to_ascii_shift[scancode];
            } else {
                c = scancode_to_ascii[scancode];
            }
            if (c) {  /* 0 はマッピングなし（特殊キー）なのでスキップ */
                kb_buffer_put(c);
            }
        }
    }

    /* PICにEOIを送信（★忘れるとキーボードが2回目以降反応しなくなる） */
    irq_handler(regs);
}

/* --- キーボード初期化 --- */
void keyboard_init(void) {
    register_interrupt_handler(33, keyboard_callback);  /* INT 33 = IRQ 1 */
    kprintf("[keyboard] PS/2 keyboard initialized\n");
}

/* --- ブロッキング読み取り ---
 * バッファにデータが来るまで hlt で CPUを省電力待機する。
 * hlt は次の割り込み（タイマー or キーボード）で解除される。
 */
char keyboard_getchar(void) {
    while (kb_read_idx == kb_write_idx) {
        __asm__ volatile("hlt");  /* 割り込みまでCPUを停止 */
    }
    char c = kb_buffer[kb_read_idx];
    kb_read_idx = (kb_read_idx + 1) % KB_BUFFER_SIZE;
    return c;
}

/* --- ノンブロッキング入力確認 --- */
int keyboard_has_input(void) {
    return kb_read_idx != kb_write_idx;
}
