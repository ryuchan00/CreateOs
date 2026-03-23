/* ==========================================================================
 * kernel/panic.c - カーネルパニック
 * ==========================================================================
 *
 * 回復不能なエラーが発生した時に、エラーメッセージを表示してCPUを永久に停止する。
 * Linuxの kernel panic やWindowsのBSOD(Blue Screen of Death)に相当する機能。
 *
 * この関数は「最後の砦」なので、なるべく少ない機能（VGA出力のみ）に依存する。
 * パニック中に別のパニックが起きると（二重パニック）収拾がつかなくなるため。
 */
#include "../lib/printf.h"
#include "../drivers/vga.h"

void kernel_panic(const char *message) {
    /* 割り込みを無効化して、これ以上の割り込みを防ぐ */
    __asm__ volatile("cli");

    /* 赤背景・白文字で目立つように表示 */
    vga_set_color(VGA_WHITE, VGA_RED);
    kprintf("\n\n*** KERNEL PANIC ***\n");
    kprintf("%s\n", message);
    kprintf("System halted.\n");

    /* CPUを永久に停止。for(;;)はC/C++の無限ループの定番 */
    for (;;) {
        __asm__ volatile("hlt");  /* 省電力で停止 */
    }
    /* ここには絶対に到達しない（__attribute__((noreturn))と整合） */
}
