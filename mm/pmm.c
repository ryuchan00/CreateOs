/* ==========================================================================
 * mm/pmm.c - 物理メモリ管理（ビットマップ方式）
 * ==========================================================================
 *
 * ■ ビットマップ方式とは:
 *   物理メモリを4KiBページに分割し、各ページの使用状態を1ビットで管理する。
 *     bit = 0: 空きページ
 *     bit = 1: 使用中
 *
 *   128MiBのメモリなら:
 *     128MiB / 4KiB = 32,768ページ
 *     32,768 / 8 = 4,096バイト のビットマップで管理できる
 *
 *   C++の std::bitset<N> に似ているが、固定サイズではなくメモリ量に応じて動的。
 *
 * ■ なぜビットマップか:
 *   最もシンプルな方式。他にはフリーリスト、バディシステム等がある。
 *   Linuxは「バディアロケータ + スラブアロケータ」を使っている。
 *
 * ■ ビット操作のテクニック:
 *   - ビットセット:   bitmap[i] |=  (1 << bit)
 *   - ビットクリア:   bitmap[i] &= ~(1 << bit)
 *   - ビットテスト:   bitmap[i] &   (1 << bit)
 *   C++でも同じ書き方。ビット演算はOS/ドライバ開発で頻出。
 */
#include "pmm.h"
#include "../lib/string.h"
#include "../lib/printf.h"

/* --- ビットマップのインデックス計算マクロ ---
 * 物理アドレスからビットマップ配列のインデックスとビット位置を求める。
 *
 * 例: アドレス 0x5000 (20480)
 *   ページ番号 = 20480 / 4096 = 5
 *   配列インデックス = 5 / 32 = 0  (uint32_t の何番目の要素か)
 *   ビット位置 = 5 % 32 = 5         (その要素の何ビット目か)
 */
#define BITMAP_INDEX(addr) ((addr) / PAGE_SIZE / 32)
#define BITMAP_BIT(addr)   ((addr) / PAGE_SIZE % 32)

static uint32_t *bitmap = 0;       /* ビットマップのアドレス（カーネル直後に配置） */
static uint32_t total_pages = 0;   /* 総ページ数 */
static uint32_t bitmap_size = 0;   /* ビットマップの要素数（uint32_t単位） */
static uint32_t used_pages = 0;    /* 使用中ページ数 */

/* --- ページを「使用中」にマーク --- */
static void pmm_set_page(uint32_t phys_addr) {
    uint32_t idx = BITMAP_INDEX(phys_addr);
    uint32_t bit = BITMAP_BIT(phys_addr);
    if (!(bitmap[idx] & (1 << bit))) {  /* まだ空きなら */
        bitmap[idx] |= (1 << bit);     /* ビットを立てる */
        used_pages++;
    }
}

/* --- ページを「空き」にマーク --- */
static void pmm_clear_page(uint32_t phys_addr) {
    uint32_t idx = BITMAP_INDEX(phys_addr);
    uint32_t bit = BITMAP_BIT(phys_addr);
    if (bitmap[idx] & (1 << bit)) {     /* 使用中なら */
        bitmap[idx] &= ~(1 << bit);    /* ビットを落とす */
        used_pages--;
    }
}

/* ==========================================================================
 * pmm_init - 物理メモリ管理の初期化
 *
 * 手順:
 *   1. 総ページ数とビットマップサイズを計算
 *   2. ビットマップをカーネルの直後に配置
 *   3. 全ページを「使用中」で初期化（安全側に倒す）
 *   4. 利用可能な領域だけ「空き」に設定
 * ========================================================================== */
void pmm_init(uint32_t mem_size, uint32_t kernel_end) {
    total_pages = mem_size / PAGE_SIZE;
    bitmap_size = total_pages / 32;
    if (total_pages % 32) bitmap_size++;  /* 端数分を切り上げ */

    /* ビットマップをカーネルの直後に配置 */
    bitmap = (uint32_t *)kernel_end;

    /* ★全ページを使用済みにマーク（0xFF = 全ビット1）
     * なぜ最初に全て使用済みにするか:
     *   BIOSエリア(0-1MiB)、VGAバッファ、カーネル本体など、
     *   勝手に使ってはいけない領域がたくさんある。
     *   「まず全部使用済み、安全な領域だけ空きにする」方が
     *   「全部空き、危険な領域を使用済みにする」より安全。 */
    memset(bitmap, 0xFF, bitmap_size * sizeof(uint32_t));
    used_pages = total_pages;

    /* ビットマップ自体が占めるメモリの終端アドレスを計算 */
    uint32_t bitmap_end = kernel_end + bitmap_size * sizeof(uint32_t);
    /* ページ境界に切り上げ（ビット演算で端数を切り上げるイディオム） */
    bitmap_end = (bitmap_end + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);

    /* ビットマップの後ろ〜メモリ上限を「空き」に設定 */
    for (uint32_t addr = bitmap_end; addr < mem_size; addr += PAGE_SIZE) {
        pmm_clear_page(addr);
    }

    kprintf("[pmm] Total: %d pages (%d MiB), Free: %d pages\n",
            total_pages, mem_size / (1024 * 1024),
            total_pages - used_pages);
}

/* --- 空きページを1つ確保して物理アドレスを返す ---
 * C++の new が最終的にやっていることの原型。
 * ビットマップを線形探索して最初の空きビットを見つける。
 * 計算量: O(n) （高速化するにはバディアロケータ等が必要）
 */
uint32_t pmm_alloc_page(void) {
    for (uint32_t i = 0; i < bitmap_size; i++) {
        if (bitmap[i] != 0xFFFFFFFF) {  /* この32ページの中に空きがある */
            for (int bit = 0; bit < 32; bit++) {
                if (!(bitmap[i] & (1 << bit))) {  /* 空きビット発見 */
                    uint32_t addr = (i * 32 + bit) * PAGE_SIZE;
                    pmm_set_page(addr);  /* 使用中にマーク */
                    return addr;         /* 物理アドレスを返す */
                }
            }
        }
    }
    /* 空きページがない → メモリ不足（Out of Memory） */
    kprintf("[pmm] ERROR: Out of physical memory!\n");
    return 0;
}

/* --- ページを解放 ---
 * C++の delete が最終的にやっていることの原型。
 */
void pmm_free_page(uint32_t phys_addr) {
    if (phys_addr < PAGE_SIZE) return; /* アドレス0のページは解放しない（NULLガード） */
    pmm_clear_page(phys_addr);
}

/* --- 空きページ数を取得 --- */
uint32_t pmm_get_free_page_count(void) {
    return total_pages - used_pages;
}
