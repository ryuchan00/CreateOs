/* ==========================================================================
 * mm/vmm.c - 仮想メモリ管理（ページング）
 * ==========================================================================
 *
 * ■ x86ページングの仕組み（2段階テーブル）:
 *
 *   仮想アドレス 32bit の分解:
 *   ┌────────────┬────────────┬──────────────┐
 *   │ PDインデックス │ PTインデックス │ ページ内オフセット │
 *   │  [31:22]     │  [21:12]     │    [11:0]       │
 *   │  10bit       │  10bit       │    12bit        │
 *   └────────────┴────────────┴──────────────┘
 *
 *   CR3レジスタ → ページディレクトリ (1024エントリ)
 *                   ↓ PDインデックスで選択
 *                 ページテーブル (1024エントリ)
 *                   ↓ PTインデックスで選択
 *                 物理ページ (4KiB)
 *                   ↓ オフセットで最終アドレス
 *
 *   1024 × 1024 × 4KiB = 4GiB → 32bitアドレス空間全体をカバー
 *
 * ■ Identity Mapping:
 *   仮想アドレス == 物理アドレスとなるマッピング。
 *   例: 仮想0x100000 → 物理0x100000
 *
 *   ページングを有効化した瞬間、CPUは全てのアドレスをページテーブル経由で
 *   参照するようになる。もし「今実行しているコードのアドレス」がマップされていないと、
 *   即座にページフォルトでクラッシュする。
 *   Identity Mappingならページング有効化前後でアドレスが変わらないので安全。
 */
#include "vmm.h"
#include "pmm.h"
#include "../lib/string.h"
#include "../lib/printf.h"

static uint32_t *kernel_directory = 0;  /* カーネルのページディレクトリ */

/* --- CR3レジスタにページディレクトリを設定 ---
 * CR3はCPUの特殊レジスタで、現在有効なページディレクトリの物理アドレスを保持する。
 * CR3を変更すると、CPUは新しいページディレクトリを参照するようになる（= アドレス空間の切替）。
 */
static void load_page_directory(uint32_t *dir) {
    __asm__ volatile("mov %0, %%cr3" : : "r"(dir));
}

/* --- ページングを有効化 ---
 * CR0レジスタのPGビット（bit31）を1にするとページングが有効になる。
 * ★この瞬間からCPUの全メモリアクセスがページテーブル経由になる！
 */
static void enable_paging(void) {
    uint32_t cr0;
    __asm__ volatile("mov %%cr0, %0" : "=r"(cr0));
    cr0 |= 0x80000000;  /* bit31: PGビットをセット */
    __asm__ volatile("mov %0, %%cr0" : : "r"(cr0));
}

/* --- ページディレクトリを切り替え（プロセス切替時に使用）--- */
void vmm_switch_directory(uint32_t *page_dir) {
    load_page_directory(page_dir);
}

/* --- カーネルのページディレクトリを取得 --- */
uint32_t *vmm_get_kernel_directory(void) {
    return kernel_directory;
}

/* ==========================================================================
 * vmm_map_page - 仮想アドレスを物理アドレスにマップ
 *
 * 「仮想アドレスvirtにアクセスしたら、物理アドレスphysのデータが見える」
 * という対応付けをページテーブルに書き込む。
 *
 * 引数:
 *   page_dir: ページディレクトリ
 *   virt:     仮想アドレス（4KiB境界）
 *   phys:     物理アドレス（4KiB境界）
 *   flags:    PTE_WRITE, PTE_USER など
 * ========================================================================== */
void vmm_map_page(uint32_t *page_dir, uint32_t virt, uint32_t phys, uint32_t flags) {
    /* 仮想アドレスから各インデックスを計算 */
    uint32_t pd_idx = virt >> 22;           /* 上位10bit = PDインデックス */
    uint32_t pt_idx = (virt >> 12) & 0x3FF; /* 中間10bit = PTインデックス */

    /* ページテーブルが存在しなければ新しく作成 */
    if (!(page_dir[pd_idx] & PTE_PRESENT)) {
        uint32_t pt_phys = pmm_alloc_page();        /* 物理ページを確保 */
        memset((void *)pt_phys, 0, PAGE_SIZE);      /* ゼロクリア */
        page_dir[pd_idx] = pt_phys | PTE_PRESENT | PTE_WRITE | flags;
    }

    /* ページテーブルのアドレスを取得
     * PDエントリの上位20bitが物理アドレス、下位12bitはフラグ */
    uint32_t *page_table = (uint32_t *)(page_dir[pd_idx] & 0xFFFFF000);

    /* ページテーブルエントリに物理アドレスとフラグを設定 */
    page_table[pt_idx] = (phys & 0xFFFFF000) | PTE_PRESENT | flags;
}

/* --- 仮想アドレスのマッピングを解除 --- */
void vmm_unmap_page(uint32_t *page_dir, uint32_t virt) {
    uint32_t pd_idx = virt >> 22;
    uint32_t pt_idx = (virt >> 12) & 0x3FF;

    if (!(page_dir[pd_idx] & PTE_PRESENT)) return;

    uint32_t *page_table = (uint32_t *)(page_dir[pd_idx] & 0xFFFFF000);
    page_table[pt_idx] = 0;  /* エントリをクリア → Present=0 */

    /* TLB (Translation Lookaside Buffer) をフラッシュ
     * CPUはページテーブルの結果をTLBにキャッシュしている。
     * マッピングを変更したら、そのキャッシュを無効化する必要がある。
     * invlpg命令は指定した仮想アドレスのTLBエントリだけを無効化する。 */
    __asm__ volatile("invlpg (%0)" : : "r"(virt) : "memory");
}

/* --- 新しいページディレクトリを作成（プロセス用）---
 * カーネル空間のマッピングをコピーすることで、
 * 全プロセスからカーネルのコード/データにアクセスできるようにする。
 */
uint32_t *vmm_create_directory(void) {
    uint32_t *dir = (uint32_t *)pmm_alloc_page();
    memset(dir, 0, PAGE_SIZE);

    /* カーネルのページディレクトリエントリをすべてコピー */
    for (int i = 0; i < PAGE_ENTRIES; i++) {
        dir[i] = kernel_directory[i];
    }

    return dir;
}

/* ==========================================================================
 * vmm_init - 仮想メモリの初期化
 *
 * Identity Mappingで最初の16MiBをマップし、ページングを有効化する。
 * ========================================================================== */
void vmm_init(void) {
    /* ページディレクトリ用のページを確保（4KiB = 1024エントリ × 4バイト） */
    kernel_directory = (uint32_t *)pmm_alloc_page();
    memset(kernel_directory, 0, PAGE_SIZE);

    /* Identity Mapping: 仮想アドレス == 物理アドレス で最初の16MiBをマップ
     * 16MiB = 0x1000000 = 4096ページ
     *
     * なぜ16MiB:
     *   カーネルコード、VGAバッファ(0xB8000)、ビットマップ、ヒープ等を含む。
     *   十分な余裕を持たせて16MiB。
     */
    for (uint32_t addr = 0; addr < 0x1000000; addr += PAGE_SIZE) {
        vmm_map_page(kernel_directory, addr, addr, PTE_WRITE);
    }

    /* ★ページングを有効化★
     * 1. CR3にページディレクトリをセット
     * 2. CR0のPGビットをセット
     * この後は全メモリアクセスがページテーブル経由になる。
     * Identity Mappingのおかげで、このコード自体のアドレスは変わらない。
     */
    load_page_directory(kernel_directory);
    enable_paging();

    kprintf("[vmm] Paging enabled (16 MiB identity mapped)\n");
}
