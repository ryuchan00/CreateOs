/* mm/kheap.h - カーネルヒープ（バンプアロケータ）
 *
 * カーネル内部で動的メモリ確保を行うためのアロケータ。
 * C++の new/delete の原型。ただし free() は実装しない（学習OSには十分）。
 */
#ifndef KHEAP_H
#define KHEAP_H

#include <stdint.h>
#include <stddef.h>

void kheap_init(uint32_t start);
void *kmalloc(size_t size);           /* メモリ確保（4バイトアライン） */
void *kmalloc_aligned(size_t size);   /* メモリ確保（4KiBページ境界アライン） */

#endif
