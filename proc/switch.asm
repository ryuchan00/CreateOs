; =============================================================================
; proc/switch.asm - コンテキストスイッチ
; =============================================================================
;
; ■ コンテキストスイッチとは:
;   CPUの実行文脈（レジスタ状態）を切り替えること。
;   プロセスAのレジスタを保存し、プロセスBのレジスタを復元すると、
;   CPUはあたかもプロセスBをずっと実行していたかのように動作を再開する。
;
;   これがマルチタスク（複数プロセスの並行実行）の核心。
;   実際にはCPUは1つしかないが、高速に切り替えることで
;   人間には「同時に動いている」ように見える。
;
; ■ 関数シグネチャ:
;   void switch_context(uint32_t *old_esp, uint32_t new_esp);
;
;   old_esp: 現在のプロセスのESP保存先（ポインタ渡し。*old_esp に現在のESPを書く）
;   new_esp: 次のプロセスの保存されたESP（この値をESPにロードする）
;
; ■ この関数の魔法:
;   retする時にスタックが切り替わっている。
;   つまり、呼び出した関数とは違う場所にreturnする。
;   Aが switch_context を call → Bの文脈で ret → Bが前回中断した場所に戻る。
;
; ■ cdecl呼び出し規約のスタックレイアウト:
;   ┌──────────┐ ← ESP (関数呼び出し直後)
;   │ リターンアドレス │ ← call命令が自動push
;   │ old_esp (引数1)  │ ← [ESP+4]
;   │ new_esp (引数2)  │ ← [ESP+8]
;   └──────────┘

[BITS 32]
global switch_context

switch_context:
    ; --- 現在のプロセスのレジスタを保存 ---
    ; callee-savedレジスタ（呼ばれた側が保存する義務がある）: EBX, ESI, EDI, EBP
    ; + EFLAGS
    pushf               ; EFLAGSを保存
    push ebx
    push esi
    push edi
    push ebp

    ; 第1引数: old_esp のアドレス
    ; pushf + push×4 + retaddr = 24バイト分ESPが下がっている
    mov eax, [esp + 24]  ; eax = &prev->esp
    mov [eax], esp       ; *old_esp = 現在のESP（レジスタ保存後の位置）

    ; ★ ここでスタックが切り替わる ★
    ; 第2引数: new_esp の値をESPにロード
    mov esp, [esp + 28]  ; ESP = next->esp（新プロセスのスタック）
    ; 注意: この時点で [esp+28] は「古いスタック」のアドレスだが、
    ;       まだESP変更前なので正しく読める

    ; --- 新プロセスのレジスタを復元 ---
    ; 新プロセスが以前 switch_context で保存したものが pop される
    pop ebp
    pop edi
    pop esi
    pop ebx
    popf                ; EFLAGSを復元

    ; ret → 新プロセスのリターンアドレスに飛ぶ
    ; （前回このプロセスが switch_context を call した場所の次の命令）
    ret
