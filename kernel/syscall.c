/* ==========================================================================
 * kernel/syscall.c - システムコール実装
 * ==========================================================================
 *
 * ■ 処理の流れ:
 *   1. ユーザプログラムが int 0x80 を実行
 *   2. CPUが Ring 3→0 に遷移（TSSからカーネルスタックを取得）
 *   3. IDT[128] のハンドラ（isr128）が呼ばれる
 *   4. isr_common_stub → isr_handler → syscall_handler (ここ)
 *   5. eaxのsyscall番号に応じて適切な関数を呼ぶ
 *   6. 戻り値をregs->eaxに設定
 *   7. iret で Ring 0→3 に復帰
 *
 * ■ 呼び出し規約（Linux i386 ABI互換）:
 *   eax = システムコール番号
 *   ebx = 第1引数
 *   ecx = 第2引数
 *   edx = 第3引数
 *   戻り値 → eax
 *
 * ■ C++との違い - switch文:
 *   C/C++のswitch文は同じだが、Cではswitch内で変数宣言ができない場合がある(C89)。
 *   そのためCではswitch-case内で {} ブロックを作るか、関数に分離するのが一般的。
 *   ここではsyscallごとに個別の static 関数に分離している。
 */
#include "syscall.h"
#include "idt.h"
#include "../proc/process.h"
#include "../proc/scheduler.h"
#include "../drivers/vga.h"
#include "../lib/printf.h"

/* --- sys_exit: プロセス終了 ---
 * Linuxの exit(2) に相当。ステータスコードを受け取り、プロセスをZOMBIE状態にする。
 */
static int sys_exit(int status) {
    process_exit(status);
    return 0; /* 到達しない（process_exitはreturnしない） */
}

/* --- sys_write: ファイル書き込み ---
 * Linuxの write(2) の簡易版。fd=1 (stdout) のみ対応。
 * 実際のLinuxではファイルディスクリプタテーブルを参照するが、
 * 学習OSでは直接VGAに出力する。
 */
static int sys_write(int fd, const char *buf, int count) {
    if (fd != 1) return -1; /* stdout以外はエラー */

    for (int i = 0; i < count; i++) {
        vga_putchar(buf[i]);
    }
    return count; /* 書き込んだバイト数を返す（POSIX互換） */
}

/* --- sys_getpid: プロセスID取得 ---
 * Linuxの getpid(2) に相当。現在のプロセスのPIDを返す。
 */
static int sys_getpid(void) {
    return process_get_pid();
}

/* --- sys_fork: プロセス複製 ---
 * Linuxの fork(2) に相当するが、完全な実装にはアドレス空間のコピー(COW)が必要で
 * 非常に複雑なため、ここでは未実装として -1 を返す。
 */
static int sys_fork(void) {
    kprintf("[syscall] fork() not fully implemented\n");
    return -1;
}

/* ==========================================================================
 * syscall_handler - int 0x80 ハンドラ（システムコールのディスパッチャ）
 *
 * regsにはユーザプログラムのレジスタ状態が入っている。
 * eaxでsyscall番号を判定し、対応する関数を呼ぶ。
 * 戻り値はregs->eaxに書き戻す（ユーザに返される）。
 * ========================================================================== */
static void syscall_handler(registers_t *regs) {
    int ret = -1;

    switch (regs->eax) {
    case SYS_EXIT:
        ret = sys_exit((int)regs->ebx);
        break;
    case SYS_FORK:
        ret = sys_fork();
        break;
    case SYS_WRITE:
        ret = sys_write((int)regs->ebx, (const char *)regs->ecx, (int)regs->edx);
        break;
    case SYS_GETPID:
        ret = sys_getpid();
        break;
    default:
        kprintf("[syscall] Unknown syscall %d\n", regs->eax);
        ret = -1;
        break;
    }

    /* 戻り値をeaxに設定。iret後にユーザプログラムのeaxとして復元される */
    regs->eax = ret;
}

/* --- システムコール初期化 --- */
void syscall_init(void) {
    /* INT 128(0x80) にハンドラを登録 */
    register_interrupt_handler(128, syscall_handler);
    kprintf("[syscall] Registered int 0x80 handler\n");
}
