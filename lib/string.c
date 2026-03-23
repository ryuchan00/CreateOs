/* ==========================================================================
 * lib/string.c - 文字列操作関数の実装
 * ==========================================================================
 *
 * ■ C++経験者向けメモ:
 *   - C言語には関数オーバーロードがない。memset(void*, int, size_t) の1つだけ
 *   - void* は「型を問わないポインタ」。C++では明示的キャストが必要だが、
 *     C言語では void* から他のポインタ型への暗黙変換が許される
 *   - C言語にはテンプレートがないので、型ごとに別関数を書くか void* で汎用化する
 */
#include "string.h"

/* --- メモリ領域をvalで埋める ---
 * C++の std::memset と同じ。
 * 例: memset(buffer, 0, 4096);  // 4KiBをゼロクリア
 */
void *memset(void *dest, int val, size_t count) {
    /* void* を uint8_t* にキャスト（1バイト単位で操作するため）
     * C++では reinterpret_cast<uint8_t*>(dest) に相当 */
    uint8_t *d = (uint8_t *)dest;
    for (size_t i = 0; i < count; i++) {
        d[i] = (uint8_t)val;
    }
    return dest;   /* 戻り値は dest 自身（チェーン呼び出し用） */
}

/* --- メモリ領域をコピー ---
 * C++の std::memcpy と同じ。領域が重なる場合は未定義動作。
 */
void *memcpy(void *dest, const void *src, size_t count) {
    uint8_t *d = (uint8_t *)dest;
    const uint8_t *s = (const uint8_t *)src;
    for (size_t i = 0; i < count; i++) {
        d[i] = s[i];
    }
    return dest;
}

/* --- メモリ領域を比較 ---
 * 戻り値: 0なら一致、正なら a > b、負なら a < b
 */
int memcmp(const void *a, const void *b, size_t count) {
    const uint8_t *pa = (const uint8_t *)a;
    const uint8_t *pb = (const uint8_t *)b;
    for (size_t i = 0; i < count; i++) {
        if (pa[i] != pb[i]) {
            return pa[i] - pb[i];
        }
    }
    return 0;
}

/* --- 文字列の長さを返す ---
 * C言語の文字列は '\0'（ヌル文字）で終端される。
 * C++の std::string::length() と違い、毎回 O(n) で走査する。
 */
size_t strlen(const char *str) {
    size_t len = 0;
    while (str[len]) {   /* str[len] != '\0' と同じ。0はfalse */
        len++;
    }
    return len;
}

/* --- 文字列を比較 ---
 * C++の std::string::operator== は内部でこれと同じことをしている。
 * 戻り値: 0なら一致。C++の == ではなく数値で結果を返すのがC流。
 */
int strcmp(const char *s1, const char *s2) {
    /* 両方が同じ文字で、かつ '\0' でない間ループ */
    while (*s1 && (*s1 == *s2)) {
        s1++;
        s2++;
    }
    /* unsigned char にキャストするのは、負の値の比較を正しくするため */
    return *(unsigned char *)s1 - *(unsigned char *)s2;
}

/* --- 最大n文字まで文字列を比較 ---
 * バッファオーバーフロー防止のために長さ制限付きで比較。
 * 例: strncmp(input, "echo ", 5) で先頭5文字だけ比較
 */
int strncmp(const char *s1, const char *s2, size_t n) {
    for (size_t i = 0; i < n; i++) {
        if (s1[i] != s2[i] || s1[i] == '\0') {
            return (unsigned char)s1[i] - (unsigned char)s2[i];
        }
    }
    return 0;
}

/* --- 文字列をコピー ---
 * C++の strcpy と同じ。バッファサイズのチェックはしない（危険だが伝統的）。
 */
char *strcpy(char *dest, const char *src) {
    char *d = dest;
    /* 代入式の値を条件に使うCのイディオム:
     *   *d++ = *src++  → srcの文字をdestにコピーし、両方のポインタを進める
     *   コピーした文字が '\0' になったらループ終了
     * C++でも書けるが、最近のC++では std::copy 等を使うのが一般的 */
    while ((*d++ = *src++))
        ;
    return dest;
}

/* --- 最大n文字まで文字列をコピー ---
 * n文字に満たない場合は '\0' で埋める。
 */
char *strncpy(char *dest, const char *src, size_t n) {
    size_t i;
    for (i = 0; i < n && src[i] != '\0'; i++) {
        dest[i] = src[i];
    }
    /* 残りを '\0' で埋める */
    for (; i < n; i++) {
        dest[i] = '\0';
    }
    return dest;
}
