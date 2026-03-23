/* kernel/keyboard.h - PS/2 キーボードドライバ */
#ifndef KEYBOARD_H
#define KEYBOARD_H

#include <stdint.h>

void keyboard_init(void);
char keyboard_getchar(void);  /* ブロッキング: キー入力があるまでCPUを休止して待つ */
int keyboard_has_input(void); /* 入力バッファにデータがあるか（ノンブロッキング確認） */

#endif
