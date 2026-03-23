/* kernel/panic.h - カーネルパニック
 *
 * __attribute__((noreturn)) はC++の [[noreturn]] と同じ。
 * 「この関数は呼び出し元に戻らない」とコンパイラに伝える。
 * コンパイラはこの関数の後にreturn処理を生成しなくなり、
 * 「関数の末尾にreturnがない」という警告も出なくなる。
 */
#ifndef PANIC_H
#define PANIC_H

void kernel_panic(const char *message) __attribute__((noreturn));

#endif
