/* ==========================================================================
 * lib/string.h - 文字列操作関数
 * ==========================================================================
 *
 * ■ なぜ自作するのか:
 *   通常のC/C++プログラムでは <string.h> や <cstring> を使えるが、
 *   OSカーネルは -nostdlib（標準ライブラリなし）でビルドするため、
 *   memset, memcpy, strlen 等を自分で実装する必要がある。
 *
 * ■ C++との違い:
 *   - C++の std::string は使えない（new/deleteが無い）
 *   - C言語では文字列 = char配列 + '\0'終端。ポインタで扱う
 *   - C++の <cstring> にある関数と同じシグネチャにしている
 */
#ifndef STRING_H
#define STRING_H

#include <stdint.h>
#include <stddef.h>  /* size_t の定義。C++の std::size_t と同じ */

/* --- メモリ操作 --- */
void *memset(void *dest, int val, size_t count);   /* メモリをvalで埋める */
void *memcpy(void *dest, const void *src, size_t count); /* メモリコピー */
int memcmp(const void *a, const void *b, size_t count);  /* メモリ比較 */

/* --- 文字列操作 --- */
size_t strlen(const char *str);                     /* 文字列長（'\0'を含まない） */
int strcmp(const char *s1, const char *s2);          /* 文字列比較（0なら一致） */
int strncmp(const char *s1, const char *s2, size_t n); /* 最大n文字まで比較 */
char *strcpy(char *dest, const char *src);           /* 文字列コピー */
char *strncpy(char *dest, const char *src, size_t n); /* 最大n文字コピー */

#endif
