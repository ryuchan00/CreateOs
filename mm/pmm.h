/* ==========================================================================
 * mm/pmm.h - 物理メモリ管理（Physical Memory Manager）
 * ==========================================================================
 *
 * ■ 物理メモリ管理とは:
 *   RAMの物理的なメモリ領域を4KiBページ単位で管理する。
 *   「どのページが使用中で、どのページが空いているか」を追跡する。
 *
 *   C++のnewが呼ばれると最終的にOSのメモリ管理に行き着く。
 *   これはその「最も低レベルな部分」。
 */
#ifndef PMM_H
#define PMM_H

#include <stdint.h>

#define PAGE_SIZE 4096  /* 1ページ = 4KiB = 4096バイト */

void pmm_init(uint32_t mem_size, uint32_t kernel_end);
uint32_t pmm_alloc_page(void);     /* 空きページを1つ確保。物理アドレスを返す */
void pmm_free_page(uint32_t phys_addr);  /* ページを解放 */
uint32_t pmm_get_free_page_count(void);  /* 空きページ数を取得 */

#endif
