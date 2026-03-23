/* ==========================================================================
 * lib/printf.c - カーネル用printf実装
 * ==========================================================================
 *
 * ■ 可変引数 (variadic arguments) について:
 *   Cの可変引数は <stdarg.h> のマクロで実現する:
 *     va_list args;          // 引数リストを保持する型（C++の std::va_list と同じ）
 *     va_start(args, fmt);   // argsを初期化（fmtは最後の固定引数）
 *     va_arg(args, int);     // 次の引数をint型として取り出す
 *     va_end(args);          // 後処理
 *
 *   C++のテンプレートパラメータパック (template<typename... Args>) とは全く別物で、
 *   型チェックが一切行われない。%d に文字列を渡してもコンパイルエラーにならない。
 *
 * ■ VGA + シリアルのデュアル出力:
 *   emit_char() で両方に同時出力。QEMUのシリアル出力(-serial stdio)で
 *   ターミナルからもカーネルの出力を確認できる。
 */
#include "printf.h"
#include "../drivers/vga.h"
#include "../drivers/serial.h"
#include <stdarg.h>  /* va_list, va_start, va_arg, va_end */

/* --- 1文字を VGA画面 と シリアルポート の両方に出力 --- */
static void emit_char(char c) {
    vga_putchar(c);      /* VGA画面（0xB8000のテキストバッファ） */
    serial_putchar(c);   /* シリアルポート（COM1 = 0x3F8）→ QEMUの端末 */
    if (c == '\n') serial_putchar('\r');  /* シリアルでは改行にCRも必要 */
}

/* --- 文字列を両方に出力 --- */
static void emit_string(const char *s) {
    while (*s) {         /* *s != '\0' と同じ */
        emit_char(*s++); /* 文字を出力してポインタを進める */
    }
}

/* --- 符号なし整数を指定した基数で出力 ---
 *
 * 数値→文字列変換のアルゴリズム:
 *   123 を10進で出力する場合:
 *     123 % 10 = 3, 123 / 10 = 12
 *      12 % 10 = 2,  12 / 10 = 1
 *       1 % 10 = 1,   1 / 10 = 0 → 終了
 *   → buf = "321" → 逆順に出力して "123"
 *
 * 16進(base=16)の場合、10以上の桁は a-f になる。
 */
static void print_num(unsigned int value, int base, int is_signed) {
    char buf[32];       /* 最大32桁分のバッファ（32bit整数なら十分） */
    int i = 0;
    int negative = 0;

    /* is_signed=1 の場合、負数の処理 */
    if (is_signed && (int)value < 0) {
        negative = 1;
        value = -(int)value;   /* 2の補数表現を正の値に変換 */
    }

    if (value == 0) {
        emit_char('0');
        return;
    }

    /* 各桁を下の位から取り出してバッファに格納（逆順になる） */
    while (value > 0) {
        int digit = value % base;
        /* 0-9は '0'+digit、10-15は 'a'+(digit-10) */
        buf[i++] = digit < 10 ? '0' + digit : 'a' + digit - 10;
        value /= base;
    }

    if (negative) {
        emit_char('-');
    }

    /* バッファを逆順に出力（上の位から） */
    while (i > 0) {
        emit_char(buf[--i]);
    }
}

/* ==========================================================================
 * kprintf - カーネル用 printf
 *
 * フォーマット指定子:
 *   %d, %i : 符号付き10進整数
 *   %u     : 符号なし10進整数
 *   %x     : 16進整数（アドレスやフラグの表示に多用）
 *   %p     : ポインタ（"0x"付き16進）
 *   %s     : 文字列（NULLの場合は "(null)" を表示）
 *   %c     : 1文字
 *   %%     : '%' 自体を出力
 * ==========================================================================
 */
void kprintf(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);   /* fmt の次の引数からargsを開始 */

    while (*fmt) {
        if (*fmt == '%') {
            fmt++;         /* '%' の次の文字を見る */
            switch (*fmt) {
            case 'd':
            case 'i':
                /* va_arg(args, int): argsから次の引数をint型として取り出す
                 * C++のような型推論はないので、型を明示的に指定する必要がある */
                print_num(va_arg(args, int), 10, 1);
                break;
            case 'u':
                print_num(va_arg(args, unsigned int), 10, 0);
                break;
            case 'x':
                print_num(va_arg(args, unsigned int), 16, 0);
                break;
            case 'p':
                emit_string("0x");
                print_num(va_arg(args, unsigned int), 16, 0);
                break;
            case 's': {
                /* ブロック {} でスコープを作る。C89では switch の case 内で
                 * 変数宣言ができないため {} が必要（C99/C++では不要だが慣例的に使う） */
                const char *s = va_arg(args, const char *);
                if (s) {
                    emit_string(s);
                } else {
                    emit_string("(null)");  /* NULLポインタ対策 */
                }
                break;
            }
            case 'c':
                /* char は可変引数では int に昇格されるため、int で受け取る */
                emit_char((char)va_arg(args, int));
                break;
            case '%':
                emit_char('%');
                break;
            default:
                /* 未知のフォーマット指定子はそのまま出力 */
                emit_char('%');
                emit_char(*fmt);
                break;
            }
        } else {
            emit_char(*fmt);
        }
        fmt++;
    }

    va_end(args);   /* 後処理。省略してもたいてい動くが、お作法として必須 */
}
