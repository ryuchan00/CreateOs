/* ==========================================================================
 * kernel/gdt.h - Global Descriptor Table (GDT)
 * ==========================================================================
 *
 * ■ GDTとは:
 *   x86 CPUの「セグメンテーション」機構で使われるテーブル。
 *   メモリの「どこからどこまで」を「誰が」「どう」アクセスできるかを定義する。
 *
 *   コードを実行するとき、CPUはCSレジスタに設定された「セレクタ」を使って
 *   GDTエントリを参照し、実行許可を確認する。
 *
 *   現代のOS（Linux等）はフラットメモリモデル（base=0, limit=4GiB）を使い、
 *   実質的にセグメンテーションを無効化してページングで保護する。
 *   ただしGDT自体はCPUが要求するので、最低限のセットアップが必要。
 *
 * ■ __attribute__((packed)) について:
 *   C/C++のコンパイラは通常、構造体のフィールド間にパディング（隙間）を入れて
 *   アライメントを最適化する。しかしGDTエントリはハードウェアが定めた
 *   厳密なバイトレイアウトなので、パディングを入れてはいけない。
 *   packed指定でパディングを禁止する。
 *
 *   C++でも同じ属性が使える（GCC/Clang拡張）。標準C++では [[gnu::packed]]。
 *
 * ■ TSS (Task State Segment):
 *   Ring 3（ユーザモード）から Ring 0（カーネルモード）に遷移するとき、
 *   CPUはTSSからカーネルスタック(ESP0)を取得する。
 *   TSSがないと、ユーザプログラムから割り込みやsyscallが発生した時に
 *   スタックが見つからずクラッシュする。
 */
#ifndef GDT_H
#define GDT_H

#include <stdint.h>

/* --- GDTエントリ構造体（1エントリ = 8バイト）---
 *
 * ハードウェアが定めたビットレイアウト:
 *   byte 0-1: セグメントリミット下位16bit
 *   byte 2-4: ベースアドレス下位24bit
 *   byte 5:   アクセスバイト（タイプ、DPL、Present）
 *   byte 6:   リミット上位4bit + フラグ4bit
 *   byte 7:   ベースアドレス上位8bit
 *
 * なぜこんなに複雑？:
 *   80286（16bit）の頃のフォーマットに、386（32bit）で拡張を継ぎ足したため。
 *   歴史的経緯による設計で、合理的なレイアウトではない。
 */
struct gdt_entry {
    uint16_t limit_low;     /* セグメントリミット 下位16bit */
    uint16_t base_low;      /* ベースアドレス 下位16bit */
    uint8_t  base_middle;   /* ベースアドレス 中位8bit */
    uint8_t  access;        /* アクセスバイト（後述） */
    uint8_t  granularity;   /* リミット上位4bit(下位) + フラグ(上位) */
    uint8_t  base_high;     /* ベースアドレス 上位8bit */
} __attribute__((packed));

/* アクセスバイトの構成:
 *   bit 7: Present (1=有効)
 *   bit 5-6: DPL (Descriptor Privilege Level, 0=カーネル, 3=ユーザ)
 *   bit 4: Descriptor type (1=コード/データ, 0=システム)
 *   bit 3: Executable (1=コード, 0=データ)
 *   bit 2: Direction/Conforming
 *   bit 1: Readable/Writable
 *   bit 0: Accessed
 */

/* --- GDTポインタ（lgdt命令に渡す構造体）--- */
struct gdt_ptr {
    uint16_t limit;         /* GDT全体のサイズ - 1 */
    uint32_t base;          /* GDTの先頭アドレス */
} __attribute__((packed));

/* --- TSS（Task State Segment）構造体 ---
 * CPUがタスク切り替えやRing遷移で参照するハードウェア定義の構造体。
 * 主に esp0（Ring 0のスタックポインタ）だけを使う。他のフィールドは0で良い。
 */
struct tss_entry {
    uint32_t prev_tss;      /* 前のTSSへのリンク（使わない） */
    uint32_t esp0;          /* ★ Ring 0 のスタックポインタ（最重要フィールド）*/
    uint32_t ss0;           /* ★ Ring 0 のスタックセグメント */
    uint32_t esp1, ss1;     /* Ring 1 用（使わない） */
    uint32_t esp2, ss2;     /* Ring 2 用（使わない） */
    uint32_t cr3, eip, eflags;
    uint32_t eax, ecx, edx, ebx;
    uint32_t esp, ebp, esi, edi;
    uint32_t es, cs, ss, ds, fs, gs;
    uint32_t ldt;
    uint16_t trap;
    uint16_t iomap_base;    /* I/Oポートビットマップのオフセット */
} __attribute__((packed));

/* --- セグメントセレクタ定数 ---
 * GDTのインデックス × 8（1エントリが8バイトなので）。
 * CSレジスタやSSレジスタにロードする値。
 *
 * 例: 0x08 = GDT[1] = カーネルコードセグメント
 *     0x1B = 0x18 | 3 = GDT[3] + RPL=3 = ユーザコード（Ring 3から使用）
 */
#define GDT_KERNEL_CODE  0x08   /* GDT[1]: カーネルコード (Ring 0) */
#define GDT_KERNEL_DATA  0x10   /* GDT[2]: カーネルデータ (Ring 0) */
#define GDT_USER_CODE    0x18   /* GDT[3]: ユーザコード   (Ring 3) */
#define GDT_USER_DATA    0x20   /* GDT[4]: ユーザデータ   (Ring 3) */
#define GDT_TSS          0x28   /* GDT[5]: TSS */

void gdt_init(void);
void tss_set_kernel_stack(uint32_t esp0);

/* アセンブリ関数（boot/gdt.asm で定義） */
extern void gdt_flush(uint32_t gdt_ptr);
extern void tss_flush(void);

#endif
