/* kernel/irq.h - ハードウェア割り込み (IRQ) の制御 */
#ifndef IRQ_H
#define IRQ_H

#include "idt.h"

void irq_init(void);
void irq_handler(registers_t *regs);  /* EOI送信。各IRQハンドラから呼ぶ */

#endif
