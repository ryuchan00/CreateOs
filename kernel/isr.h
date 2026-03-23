/* kernel/isr.h - CPU例外ハンドラの初期化 */
#ifndef ISR_H
#define ISR_H

#include "idt.h"

/* CPU例外(INT 0-31)のデフォルトハンドラを登録する */
void isr_init(void);

#endif
