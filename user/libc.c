/* ==========================================================================
 * user/libc.c - ユーザ空間用のsyscallラッパー
 * ==========================================================================
 *
 * ■ syscallの呼び方 (int 0x80):
 *   Linux i386 の呼び出し規約:
 *     eax = syscall番号
 *     ebx = 第1引数
 *     ecx = 第2引数
 *     edx = 第3引数
 *     戻り値: eax
 *
 *   int 0x80 命令を実行すると:
 *     1. CPUが Ring 3→0 に遷移
 *     2. IDT[128] のハンドラが呼ばれる
 *     3. カーネルの syscall_handler が eax の番号に応じて処理
 *     4. iret で Ring 0→3 に復帰、戻り値は eax
 *
 * ■ インラインアセンブリの制約:
 *   "=a"(ret): eaxの値を ret に出力
 *   "a"(num): num を eax に入力
 *   "b"(arg1): arg1 を ebx に入力
 *   "c"(arg2): arg2 を ecx に入力
 *   "d"(arg3): arg3 を edx に入力
 */
#include "libc.h"
#include "../lib/string.h"

/* --- 引数3つの汎用syscall --- */
static inline int syscall3(int num, int arg1, int arg2, int arg3) {
    int ret;
    __asm__ volatile(
        "int $0x80"             /* ソフトウェア割り込みでカーネルに制御を渡す */
        : "=a"(ret)             /* 出力: eax → ret */
        : "a"(num),             /* 入力: num → eax (syscall番号) */
          "b"(arg1),            /*        arg1 → ebx */
          "c"(arg2),            /*        arg2 → ecx */
          "d"(arg3)             /*        arg3 → edx */
    );
    return ret;
}

/* --- 引数1つの汎用syscall --- */
static inline int syscall1(int num, int arg1) {
    int ret;
    __asm__ volatile(
        "int $0x80"
        : "=a"(ret)
        : "a"(num), "b"(arg1)
    );
    return ret;
}

/* --- 引数なしの汎用syscall --- */
static inline int syscall0(int num) {
    int ret;
    __asm__ volatile(
        "int $0x80"
        : "=a"(ret)
        : "a"(num)
    );
    return ret;
}

/* ========== 以下、Linuxの libc 互換関数 ========== */

/* exit(status) - プロセス終了。syscall番号1 */
void exit(int status) {
    syscall1(1, status);
    for (;;) ; /* カーネルがプロセスを終了するので、ここには到達しない */
}

/* write(fd, buf, count) - ファイルに書き込み。syscall番号4
 * fd=1 は stdout。Linuxと同じ規約。 */
int write(int fd, const char *buf, int count) {
    return syscall3(4, fd, (int)buf, count);
}

/* getpid() - 自分のプロセスIDを取得。syscall番号20 */
int getpid(void) {
    return syscall0(20);
}

/* fork() - プロセスを複製。syscall番号2（現在は未実装で-1が返る） */
int fork(void) {
    return syscall0(2);
}

/* puts - 文字列出力ヘルパー。内部で write(1, ...) を呼ぶ */
void puts(const char *str) {
    write(1, str, strlen(str));
}

/* putchar - 1文字出力ヘルパー */
void putchar(char c) {
    write(1, &c, 1);
}
