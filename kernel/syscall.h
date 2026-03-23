/* ==========================================================================
 * kernel/syscall.h - システムコール
 * ==========================================================================
 *
 * ■ システムコールとは:
 *   ユーザプログラムがカーネルの機能を呼び出す仕組み。
 *   C++でいう「APIの呼び出し」だが、Ring 3 → Ring 0 の特権遷移を伴う。
 *
 *   x86 Linuxでは int 0x80 命令でシステムコールを発行する:
 *     mov eax, 4      ; syscall番号: sys_write
 *     mov ebx, 1      ; 第1引数: fd=1 (stdout)
 *     mov ecx, msg    ; 第2引数: 文字列のアドレス
 *     mov edx, len    ; 第3引数: 文字列の長さ
 *     int 0x80        ; カーネルを呼び出す！
 *
 *   Linux i386互換の番号体系を採用している。
 */
#ifndef SYSCALL_H
#define SYSCALL_H

#include "idt.h"

/* システムコール番号（Linux i386 互換） */
#define SYS_EXIT    1       /* プロセス終了 */
#define SYS_FORK    2       /* プロセス複製 */
#define SYS_WRITE   4       /* ファイル書き込み（stdoutのみ対応） */
#define SYS_GETPID  20      /* プロセスID取得 */

void syscall_init(void);

#endif
