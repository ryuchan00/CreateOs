/* ==========================================================================
 * mm/vmm.h - 仮想メモリ管理（ページング）
 * ==========================================================================
 *
 * ■ 仮想メモリとは:
 *   プログラムが「見ている」アドレス（仮想アドレス）と、実際のRAMのアドレス
 *   （物理アドレス）を分離する仕組み。CPUのMMU（Memory Management Unit）が
 *   アドレス変換をハードウェアで行う。
 *
 *   これにより:
 *   - 各プロセスが独立したアドレス空間を持てる（お互いのメモリが見えない）
 *   - 物理メモリが断片化していても、仮想的には連続したメモリを提供できる
 *   - メモリ保護（読み取り専用ページ、カーネル専用ページ等）が可能
 *
 *   C++で new した時のポインタは仮想アドレス。実際の物理RAMのどこにあるかは
 *   ページテーブルを通じてOSとCPUが管理している。
 */
#ifndef VMM_H
#define VMM_H

#include <stdint.h>

/* ページテーブルエントリのフラグビット */
#define PTE_PRESENT  0x001  /* bit0: ページが物理メモリに存在する */
#define PTE_WRITE    0x002  /* bit1: 書き込み可能（0なら読み取り専用） */
#define PTE_USER     0x004  /* bit2: ユーザモード(Ring 3)からアクセス可能 */

#define PAGE_ENTRIES 1024   /* ページディレクトリ/テーブルのエントリ数 */

void vmm_init(void);
void vmm_map_page(uint32_t *page_dir, uint32_t virt, uint32_t phys, uint32_t flags);
void vmm_unmap_page(uint32_t *page_dir, uint32_t virt);
uint32_t *vmm_get_kernel_directory(void);
void vmm_switch_directory(uint32_t *page_dir);
uint32_t *vmm_create_directory(void);

#endif
