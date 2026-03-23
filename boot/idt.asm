; =============================================================================
; boot/idt.asm - ISR/IRQスタブラッパー
; =============================================================================
;
; ■ このファイルの役割:
;   割り込みが発生した時にCPUが最初に実行するコード。
;   各割り込み番号ごとに小さなスタブ関数があり、共通ハンドラ(isr_common_stub)を経由して
;   最終的にCの isr_handler() を呼ぶ。
;
; ■ なぜ個別のスタブが必要か:
;   CPUは割り込みが発生しても「何番の割り込みか」をハンドラに教えてくれない。
;   （IDTから直接ハンドラにジャンプするだけ）
;   そこで、各スタブが「自分は何番の割り込みか」をスタックにpushしてから
;   共通ハンドラに飛ぶことで、C側で割り込み番号を判別できるようにする。
;
; ■ エラーコードについて:
;   一部の例外（#DF, #TS, #NP, #SS, #GP, #PF, #AC）はCPUが自動的に
;   エラーコードをスタックにpushする。それ以外の例外ではエラーコードがない。
;   スタックレイアウトを統一するため、エラーコードがない例外では
;   ダミーの0をpushする。
;
; ■ NASMマクロ:
;   %macro 名前 引数数 ... %endmacro でマクロ定義。
;   C++のテンプレートに似ているが、テキスト置換ベースで型システムはない。
;   %1 は第1引数を参照する。

[BITS 32]

; ==========================================================================
; idt_flush - IDTをCPUにロード
; void idt_flush(uint32_t idt_ptr_addr);
; ==========================================================================
global idt_flush
idt_flush:
    mov eax, [esp + 4]     ; 第1引数: struct idt_ptr のアドレス
    lidt [eax]             ; LIDT: IDTをCPUにロード
    ret

; ==========================================================================
; ISRスタブマクロ
; ==========================================================================

; --- エラーコードなしの例外用スタブ ---
; CPUがエラーコードをpushしないタイプの例外で使用
%macro ISR_NOERRCODE 1
global isr%1
isr%1:
    push dword 0           ; ダミーエラーコード（スタックレイアウト統一のため）
    push dword %1          ; 割り込み番号
    jmp isr_common_stub    ; 共通ハンドラへ
%endmacro

; --- エラーコードありの例外用スタブ ---
; CPUが自動的にエラーコードをpushするタイプの例外で使用
%macro ISR_ERRCODE 1
global isr%1
isr%1:
    ; エラーコードは既にCPUがpush済み → ダミーは不要
    push dword %1          ; 割り込み番号
    jmp isr_common_stub
%endmacro

; --- IRQ用スタブ ---
; 引数: %1=IRQ番号(0-15), %2=対応するINT番号(32-47)
%macro IRQ 2
global irq%1
irq%1:
    push dword 0           ; ダミーエラーコード（IRQにはエラーコードがない）
    push dword %2          ; INT番号 (IRQ番号 + 32)
    jmp isr_common_stub
%endmacro

; ==========================================================================
; CPU例外 (ISR 0-31)
; 各例外の意味はコメント参照。OS開発でよく遭遇するのは #GP と #PF。
; ==========================================================================
ISR_NOERRCODE 0     ; #DE 除算エラー（ゼロ除算）
ISR_NOERRCODE 1     ; #DB デバッグ例外
ISR_NOERRCODE 2     ; NMI (Non-Maskable Interrupt)
ISR_NOERRCODE 3     ; #BP ブレークポイント (int3命令)
ISR_NOERRCODE 4     ; #OF オーバーフロー (into命令)
ISR_NOERRCODE 5     ; #BR 境界範囲超過 (bound命令)
ISR_NOERRCODE 6     ; #UD 無効オペコード（存在しない命令を実行）
ISR_NOERRCODE 7     ; #NM デバイス使用不可（FPU関連）
ISR_ERRCODE   8     ; #DF ダブルフォルト（例外処理中に別の例外が発生）★致命的
ISR_NOERRCODE 9     ; コプロセッサセグメントオーバーラン（古い）
ISR_ERRCODE   10    ; #TS 無効TSS
ISR_ERRCODE   11    ; #NP セグメント不在
ISR_ERRCODE   12    ; #SS スタックセグメントフォルト
ISR_ERRCODE   13    ; #GP 一般保護例外 ★最もよく見るエラー。権限違反やセグメント不正
ISR_ERRCODE   14    ; #PF ページフォルト ★仮想メモリの核心。ページング関連エラー
ISR_NOERRCODE 15    ; 予約
ISR_NOERRCODE 16    ; #MF x87浮動小数点エラー
ISR_ERRCODE   17    ; #AC アライメントチェック
ISR_NOERRCODE 18    ; #MC マシンチェック（ハードウェア障害）
ISR_NOERRCODE 19    ; #XM SIMD浮動小数点例外
ISR_NOERRCODE 20    ; 予約 (20-31)
ISR_NOERRCODE 21
ISR_NOERRCODE 22
ISR_NOERRCODE 23
ISR_NOERRCODE 24
ISR_NOERRCODE 25
ISR_NOERRCODE 26
ISR_NOERRCODE 27
ISR_NOERRCODE 28
ISR_NOERRCODE 29
ISR_NOERRCODE 30
ISR_NOERRCODE 31

; ==========================================================================
; ハードウェア割り込み (IRQ 0-15 → INT 32-47)
; PICのリマップにより、IRQ 0 は INT 32 として届く。
; ==========================================================================
IRQ 0,  32          ; PIT タイマー（100Hz。スケジューラのトリガー）
IRQ 1,  33          ; PS/2 キーボード
IRQ 2,  34          ; カスケード（マスター↔スレーブPIC接続。直接は来ない）
IRQ 3,  35          ; COM2 シリアルポート
IRQ 4,  36          ; COM1 シリアルポート
IRQ 5,  37          ; LPT2 パラレルポート
IRQ 6,  38          ; フロッピーディスク
IRQ 7,  39          ; LPT1 / スプリアス割り込み
IRQ 8,  40          ; RTC (Real-Time Clock)
IRQ 9,  41          ; 空き（ACPI等）
IRQ 10, 42          ; 空き（NIC等）
IRQ 11, 43          ; 空き（USB等）
IRQ 12, 44          ; PS/2 マウス
IRQ 13, 45          ; FPU（数値演算コプロセッサ）
IRQ 14, 46          ; プライマリATA（ハードディスク）
IRQ 15, 47          ; セカンダリATA

; ==========================================================================
; システムコール (int 0x80 = INT 128)
; ユーザプログラムが int $0x80 を実行するとここに来る
; ==========================================================================
ISR_NOERRCODE 128

; ==========================================================================
; 共通ハンドラ - すべてのISR/IRQスタブがここにジャンプする
; ==========================================================================
;
; この時点でのスタックの状態（上が低アドレス = スタックトップ）:
;
;   ┌──────────────┐ ← ESP（現在のスタックトップ）
;   │ 割り込み番号   │ ← ISRスタブがpush
;   │ エラーコード   │ ← CPUまたはISRスタブがpush
;   │ EIP           │ ← CPUが自動push（戻りアドレス）
;   │ CS            │ ← CPUが自動push
;   │ EFLAGS        │ ← CPUが自動push
;   │ ESP(user)     │ ← Ring変更時のみCPUがpush
;   │ SS(user)      │ ← Ring変更時のみCPUがpush
;   └──────────────┘
;
extern isr_handler          ; C側のハンドラ関数

isr_common_stub:
    pusha                   ; 汎用レジスタ全保存: EAX,ECX,EDX,EBX,ESP,EBP,ESI,EDI
                            ; （C++のRAIIのように、ここで保存→最後に復元）
    push ds                 ; データセグメントセレクタを保存

    ; カーネルデータセグメント(0x10)に切り替え
    ; （割り込みがユーザモード(0x23)から来た場合、DSが変わっているため）
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax

    ; --- Cの関数を呼ぶ ---
    ; ESPをそのまま引数として渡す。
    ; ESPは registers_t 構造体の先頭を指している（スタック上のレイアウトが一致）。
    push esp                ; isr_handler の引数: registers_t *regs
    call isr_handler        ; C言語のハンドラを呼び出し
    add esp, 4              ; push した引数を片付ける（cdecl規約: 呼び出し側が片付け）

    ; --- 元の状態に復元 ---
    pop eax                 ; 保存されたDSを取得
    mov ds, ax              ; セグメントレジスタを元に戻す
    mov es, ax
    mov fs, ax
    mov gs, ax

    popa                    ; 汎用レジスタを復元
    add esp, 8              ; エラーコードと割り込み番号をスキップ（ISRスタブがpushした2つ）
    iret                    ; IRET: 割り込みから復帰
                            ; CPUが EIP, CS, EFLAGS (+ ESP, SS) を自動的にpopして復帰
