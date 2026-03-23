/* ==========================================================================
 * proc/process.h - プロセス管理
 * ==========================================================================
 *
 * ■ プロセスとは:
 *   実行中のプログラムのこと。同じプログラムを2回起動すれば2つのプロセスになる。
 *   各プロセスは独立したレジスタ状態、スタック、（将来的には）アドレス空間を持つ。
 *
 * ■ PCB (Process Control Block):
 *   各プロセスの情報を保持する構造体。OSの中核データ構造。
 *   Linuxでは task_struct（700行以上の巨大な構造体）がこれに相当する。
 *   ここでは学習用に最小限のフィールドだけ持つ。
 *
 * ■ C言語の構造体とC++のclass:
 *   C言語にはclassがない。構造体(struct)は「メンバ変数だけを持つ集合体」。
 *   メソッドは持てないので、構造体を第1引数に取る関数で代替する:
 *     C++: process.exit(status)
 *     C:   process_exit(&process, status)  ← 構造体ポインタを渡す
 *
 *   この「構造体 + 関数群」パターンはCでのOOP擬似実装の定番。
 *   LinuxカーネルもこのスタイルでOOP的に書かれている。
 */
#ifndef PROCESS_H
#define PROCESS_H

#include <stdint.h>

/* プロセス状態の列挙型 */
typedef enum {
    PROCESS_READY,    /* 実行可能。CPUの割り当てを待っている */
    PROCESS_RUNNING,  /* 現在CPUで実行中 */
    PROCESS_BLOCKED,  /* I/O待ち等で休止中（将来用） */
    PROCESS_ZOMBIE    /* 終了済み。親が回収するまで残る */
} process_state_t;

/* --- PCB (Process Control Block) ---
 * 各プロセスの状態を保持する構造体。
 *
 * struct process *next: リンクリストで接続。
 *   C++なら std::list<process_t> を使うところだが、
 *   Cでは構造体にnextポインタを持たせて自前でリストを作る。
 *   Linuxカーネルの list_head もこのパターン。
 */
typedef struct process {
    uint32_t pid;               /* プロセスID（一意の識別番号） */
    process_state_t state;      /* 現在の状態 */
    uint32_t *page_directory;   /* このプロセスのページディレクトリ（アドレス空間） */
    uint32_t kernel_stack;      /* カーネルスタックの底（Ring 3→0遷移時に使用） */
    uint32_t esp;               /* 保存されたスタックポインタ（コンテキストスイッチ用） */
    uint32_t ebp;               /* 保存されたベースポインタ */
    uint32_t eip;               /* 保存された命令ポインタ */
    struct process *next;       /* スケジューラキュー用リンク（循環リスト） */
} process_t;

#define KERNEL_STACK_SIZE 4096  /* 各プロセスのカーネルスタックサイズ */

process_t *process_create(void (*entry)(void), int is_user);
void process_exit(int status);
process_t *process_get_current(void);
uint32_t process_get_pid(void);

#endif
