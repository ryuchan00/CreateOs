/* ==========================================================================
 * mm/kheap.c - カーネルヒープ（バンプアロケータ）
 * ==========================================================================
 *
 * ■ バンプアロケータとは:
 *   最もシンプルなメモリアロケータ。「ポインタを前に進めるだけ」で確保する。
 *
 *   ┌──────────┬──────────┬──────────┬─────────┐
 *   │ 確保済み1  │ 確保済み2  │ 確保済み3  │ 空き...   │
 *   └──────────┴──────────┴──────────┴─────────┘
 *                                        ↑
 *                                    heap_current（ここから先が空き）
 *
 *   メリット: 実装が極めて単純。確保が O(1)。
 *   デメリット: free() ができない。メモリの再利用ができない。
 *
 *   学習OSでは十分。本格的なOSでは free-list や slab アロケータを使う。
 *   Linuxのカーネルでは kmalloc/kfree が slab アロケータで実装されている。
 *
 * ■ C++との対応:
 *   - kmalloc()       → C++の operator new() の裏側
 *   - kmalloc_aligned() → ページテーブル用の aligned_alloc 相当
 *   - kfree() は未実装 → C++でいう operator delete() が無い状態
 */
#include "kheap.h"
#include "../lib/printf.h"

static uint32_t heap_current = 0;  /* 次に確保される位置 */

/* --- ヒープ初期化 --- */
void kheap_init(uint32_t start) {
    /* ページ境界（4KiB）に切り上げ */
    heap_current = (start + 0xFFF) & ~0xFFF;
    kprintf("[kheap] Heap starts at 0x%x\n", heap_current);
}

/* --- メモリ確保 ---
 * C の malloc() に相当。ただし free() はできない。
 *
 * アライメント: 4バイト境界に揃える。
 * x86では4バイトアライメントされていないアクセスは動作するが遅くなる。
 */
void *kmalloc(size_t size) {
    /* 4バイトアライメント: 下位2bitをクリアして切り上げ
     * (addr + 3) & ~3  は「4の倍数に切り上げ」のイディオム */
    heap_current = (heap_current + 3) & ~3;
    uint32_t addr = heap_current;
    heap_current += size;           /* ポインタを size 分前に進める（これだけ！） */
    return (void *)addr;            /* 確保した領域の先頭アドレスを返す */
}

/* --- ページ境界アラインでメモリ確保 ---
 * ページテーブルやページディレクトリは4KiB境界に配置する必要がある。
 * （x86のCR3レジスタが下位12bitを無視するため）
 */
void *kmalloc_aligned(size_t size) {
    /* 4KiB (0x1000) 境界にアライン */
    heap_current = (heap_current + 0xFFF) & ~0xFFF;
    uint32_t addr = heap_current;
    heap_current += size;
    return (void *)addr;
}
