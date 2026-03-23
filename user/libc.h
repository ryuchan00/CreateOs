/* ==========================================================================
 * user/libc.h - ユーザ空間syscallラッパー
 * ==========================================================================
 *
 * ■ 役割:
 *   ユーザプログラムからsyscallを簡単に呼べるようにするラッパー関数群。
 *   Linuxの glibc (GNU C Library) に相当するもの。
 *
 *   例えばLinuxで write(1, "hello", 5) を呼ぶと:
 *     ユーザプログラム → glibc の write() → int 0x80 → カーネルの sys_write()
 *   という流れになる。この libc.c がglibcの極小版。
 */
#ifndef LIBC_H
#define LIBC_H

#include <stdint.h>

void exit(int status);
int write(int fd, const char *buf, int count);
int getpid(void);
int fork(void);
void puts(const char *str);    /* 文字列出力ヘルパー */
void putchar(char c);          /* 1文字出力ヘルパー */

#endif
