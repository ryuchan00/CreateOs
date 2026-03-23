/* ==========================================================================
 * kernel/gdt.c - GDT（Global Descriptor Table）のセットアップ
 * ==========================================================================
 *
 * ■ GDTレイアウト:
 *   [0] Null セグメント（CPU仕様で必須。必ず先頭に空エントリを置く）
 *   [1] カーネルコード (Ring 0, selector=0x08)
 *   [2] カーネルデータ (Ring 0, selector=0x10)
 *   [3] ユーザコード   (Ring 3, selector=0x18)
 *   [4] ユーザデータ   (Ring 3, selector=0x20)
 *   [5] TSS           (selector=0x28)
 *
 * ■ DPL (Descriptor Privilege Level) とは:
 *   x86の特権レベル。Ring 0（カーネル）が最高権限、Ring 3（ユーザ）が最低。
 *   カーネルコード: DPL=0 → カーネルモードでのみ実行可能
 *   ユーザコード:   DPL=3 → ユーザモードから実行可能
 *
 *   C++のpublic/privateに似た概念だが、ハードウェアレベルで強制される。
 *   Ring 3のコードがRing 0のメモリに触ろうとすると、CPUが例外(GPF)を発生させる。
 *
 * ■ C言語の配列初期化:
 *   static struct gdt_entry gdt[6]; は自動的にゼロ初期化される。
 *   C++と同じ。ただしCでは「変数宣言は関数の先頭で」のルールがあった(C89)。
 *   C99/C11以降はどこでも宣言可能（C++と同じ）。
 */
#include "gdt.h"
#include "../lib/string.h"

#define GDT_ENTRIES 6

static struct gdt_entry gdt[GDT_ENTRIES]; /* GDTテーブル本体 */
static struct gdt_ptr   gp;              /* lgdt命令に渡すポインタ */
static struct tss_entry tss;             /* TSS構造体 */

/* --- GDTエントリを設定するヘルパー関数 ---
 *
 * GDTエントリは base と limit が複数のフィールドに分散している
 * （歴史的経緯）ので、ヘルパー関数でまとめて設定する。
 *
 * 引数:
 *   idx    : GDTインデックス (0〜5)
 *   base   : セグメントのベースアドレス（フラットモデルでは常に0）
 *   limit  : セグメントのリミット（フラットモデルでは0xFFFFFFFF = 4GiB）
 *   access : アクセスバイト（権限やタイプ）
 *   gran   : グラニュラリティバイト（ページ単位, 32bitモード等のフラグ）
 */
static void gdt_set_entry(int idx, uint32_t base, uint32_t limit,
                           uint8_t access, uint8_t gran) {
    /* ベースアドレスを3つのフィールドに分割して格納 */
    gdt[idx].base_low    = base & 0xFFFF;         /* 下位16bit */
    gdt[idx].base_middle = (base >> 16) & 0xFF;   /* 中位8bit */
    gdt[idx].base_high   = (base >> 24) & 0xFF;   /* 上位8bit */

    /* リミットを2つのフィールドに分割して格納 */
    gdt[idx].limit_low   = limit & 0xFFFF;        /* 下位16bit */
    gdt[idx].granularity = ((limit >> 16) & 0x0F) /* 上位4bit → granの下位4bit */
                         | (gran & 0xF0);          /* granの上位4bit（フラグ） */

    gdt[idx].access = access;
}

/* --- TSS（Task State Segment）を設定 ---
 *
 * TSSは特殊なGDTエントリとして登録する。
 * Ring 3→0遷移時に、CPUはTSSからesp0(カーネルスタック)を自動的に読み込む。
 */
static void write_tss(int idx) {
    uint32_t base = (uint32_t)&tss;
    uint32_t limit = sizeof(tss) - 1;

    /* TSSディスクリプタをGDTに登録
     * access=0xE9:
     *   Present(1) | DPL(11) | 0 | Type(1001=Available 32bit TSS)
     *   DPL=3はユーザモードからltr命令を使えるようにするため */
    gdt_set_entry(idx, base, limit, 0xE9, 0x00);

    /* TSS構造体をゼロクリア */
    memset(&tss, 0, sizeof(tss));
    tss.ss0 = GDT_KERNEL_DATA;  /* Ring 0のスタックセグメント = カーネルデータ */
    tss.esp0 = 0;               /* カーネルスタック（プロセス作成時に設定） */
    tss.iomap_base = sizeof(tss); /* I/Oポートマップ無し */
}

/* ==========================================================================
 * gdt_init - GDT初期化（カーネル起動時に1回だけ呼ぶ）
 * ==========================================================================
 */
void gdt_init(void) {
    /* lgdt命令に渡すポインタ構造体を設定 */
    gp.limit = sizeof(gdt) - 1;   /* GDT全体のサイズ - 1 */
    gp.base  = (uint32_t)&gdt;    /* GDTの先頭アドレス */

    /* --- GDTエントリの設定 --- */

    /* [0] Nullセグメント（CPU仕様で必須） */
    gdt_set_entry(0, 0, 0, 0, 0);

    /* [1] カーネルコードセグメント
     * access = 0x9A:
     *   1(P) 00(DPL=0) 1(S) 1(Exec) 0(DC) 1(RW) 0(Ac) = 10011010
     * gran = 0xCF:
     *   1(G=page粒度) 1(D=32bit) 0 0 | limit上位4bit=F
     */
    gdt_set_entry(1, 0, 0xFFFFFFFF, 0x9A, 0xCF);

    /* [2] カーネルデータセグメント
     * access = 0x92: 同上だが Exec=0（データセグメント）
     */
    gdt_set_entry(2, 0, 0xFFFFFFFF, 0x92, 0xCF);

    /* [3] ユーザコードセグメント
     * access = 0xFA: DPL=3（Ring 3からアクセス可能）
     *   1(P) 11(DPL=3) 1(S) 1(Exec) 0(DC) 1(RW) 0(Ac) = 11111010
     */
    gdt_set_entry(3, 0, 0xFFFFFFFF, 0xFA, 0xCF);

    /* [4] ユーザデータセグメント
     * access = 0xF2: DPL=3 + データセグメント
     */
    gdt_set_entry(4, 0, 0xFFFFFFFF, 0xF2, 0xCF);

    /* [5] TSS */
    write_tss(5);

    /* GDTをCPUにロードしてセグメントレジスタを更新
     * → boot/gdt.asm の lgdt + far jump で実行される */
    gdt_flush((uint32_t)&gp);
    tss_flush();
}

/* --- TSSのカーネルスタックポインタを更新 ---
 * コンテキストスイッチのたびに呼ばれる。
 * 次のプロセスのカーネルスタックをTSSに設定することで、
 * Ring 3→0遷移時に正しいスタックが使われるようにする。
 */
void tss_set_kernel_stack(uint32_t esp0) {
    tss.esp0 = esp0;
}
