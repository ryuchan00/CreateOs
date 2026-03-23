# CreateOs

x86 (32bit) アーキテクチャ向けの学習用OSカーネル。
GDT、IDT、ページング、割り込み、プロセス管理、システムコールなど、
Linux風のOS内部構造を実際にC言語とアセンブリで実装することで理解を深めることを目的としている。

ブートローダにはGRUB (Multiboot仕様) を採用し、カーネル本体の開発に集中できる構成になっている。
QEMUで手軽に動作確認が可能。

---

## 起動の流れ（ブートフロー）

電源ONからシェルが表示されるまでの全体の流れ。
OS開発を理解する上で最も重要な部分なので、各ステップを詳しく解説する。

```
電源ON → BIOS POST → GRUB → boot/boot.asm (_start) → kernel/main.c (kernel_main) → user/shell.c (shell_main)
```

### Step 0: 電源ON → BIOS POST

**何が起きるか:**
PCの電源を入れると、CPUはリアルモード（16bit）で起動し、BIOSがROM上のコードを実行する。
POST（Power-On Self-Test）でハードウェアの基本チェック（メモリ、キーボード等）を行い、
ブートデバイス（HDD、CD-ROM等）の先頭セクタからブートローダを読み込む。

**ポイント:**
- CPUはリアルモード（16bit、1MiBまでしかアクセスできない）で動作
- BIOSがメモリマップ情報を収集し、後でOSに渡す
- このステップはハードウェアとBIOSの仕事なので、OS側のコードは不要

---

### Step 1: GRUB（ブートローダ）

**何が起きるか:**
GRUBがカーネルバイナリ (`createos.bin`) の先頭8KiBからMultibootヘッダ（マジックナンバー `0x1BADB002`）を検索する。
ヘッダが見つかると、カーネルを物理アドレス1MiB (`0x100000`) にロードし、
CPUをプロテクトモード（32bit）に切り替えてからエントリポイント `_start` にジャンプする。

**関連ファイル:**
- `iso/grub/grub.cfg` - GRUBの設定ファイル。`multiboot /boot/createos.bin` でカーネルを指定
- `linker.ld` - カーネルを1MiBに配置し、`.multiboot` セクションを先頭に置くリンカスクリプト

**ポイント:**
- GRUBのおかげで自前ブートローダ（512バイトのブートセクタ等）を書かなくて済む
- GRUBが `eax` に `0x2BADB002`（正常ブートの証拠）、`ebx` にMultiboot情報構造体のポインタをセットしてくれる
- Multiboot情報にはメモリ量などのハードウェア情報が含まれ、カーネルが利用する

---

### Step 2: boot/boot.asm (`_start`)

**何が起きるか:**
GRUBから制御を受け取る最初のコード。アセンブリで書かれている。
C言語の関数を呼び出すためのスタックを設定し、GRUBからの情報を引数として `kernel_main` を呼び出す。

**関連ファイル:** `boot/boot.asm`

**処理の流れ:**
1. **Multibootヘッダ:** バイナリ先頭にマジックナンバー等を配置。GRUBがカーネルを認識するための「名札」
2. **スタック設定:** `mov esp, stack_top` でスタックポインタを設定。C言語の関数呼び出しにはスタックが必須
3. **引数のpush:** `push ebx` (Multiboot情報), `push eax` (マジック) をスタックに積む（cdecl呼び出し規約）
4. **C言語の世界へ:** `call kernel_main` でC言語のカーネルに制御を渡す

**ポイント:**
- x86のスタックは上位アドレスから下位アドレスに向かって伸びる（push で esp が減る）
- BSS領域に16KiBのスタック空間を確保している
- `kernel_main` から戻った場合は `cli; hlt` で安全にCPUを停止

---

### Step 3: kernel/main.c (`kernel_main`)

**何が起きるか:**
カーネルの中核。各サブシステムを決められた順番で初期化していく。
初期化の順序は依存関係によって決まっており、順番を間違えるとクラッシュする。

**関連ファイル:** `kernel/main.c`

**初期化フェーズ:**

| Phase | 処理 | 主要ファイル | 概要 |
|-------|------|-------------|------|
| 1 | VGA + シリアル初期化 | `drivers/vga.c`, `drivers/serial.c` | 画面表示とデバッグ出力を有効化。以降 `kprintf` が使える |
| 2 | GDT + IDT | `kernel/gdt.c`, `kernel/idt.c`, `kernel/isr.c` | セグメンテーションと割り込みテーブルを設定 |
| 3 | PIC + タイマー + キーボード | `kernel/irq.c`, `kernel/timer.c`, `kernel/keyboard.c` | ハードウェア割り込みを有効化。タイマー100Hz、キーボード入力受付 |
| 4 | 物理メモリ管理 | `mm/pmm.c` | ビットマップ方式で4KiBページ単位のメモリ管理を開始 |
| 5 | ページング | `mm/vmm.c`, `mm/kheap.c` | 仮想メモリ(Identity Mapping)を有効化。カーネルヒープ(バンプアロケータ)を初期化 |
| 6 | プロセス管理 | `proc/process.c`, `proc/scheduler.c` | スケジューラを初期化。PCB（Process Control Block）による管理を開始 |
| 7 | システムコール | `kernel/syscall.c` | `int 0x80` でユーザモードからカーネル機能を呼び出せるように設定 |
| 8 | シェル起動 | `user/shell.c` | `shell_main()` を呼び出してシェルのメインループに入る |

**ポイント:**
- Multibootマジック(`0x2BADB002`)を検証し、正しくブートされたことを確認
- 割り込み有効化(`sti`)はすべてのサブシステム初期化後に行う（途中で有効化すると未初期化のハンドラが呼ばれてクラッシュ）
- `shell_main()` は無限ループなので、通常 `kernel_main` には戻らない

---

### Step 4: user/shell.c (`shell_main`)

**何が起きるか:**
ユーザーが操作するシェル（コマンドラインインタフェース）のメインループ。
プロンプトを表示 → キーボード入力を受け取る → コマンドを解析・実行、を繰り返す。

**関連ファイル:** `user/shell.c`

**ポイント:**
- 現在はカーネルモード（Ring 0）で動作している（シンプルさのため）
- キーボード入力は `keyboard_getchar()` で1文字ずつ取得（リングバッファから読み出し）
- バックスペースに対応し、入力行の編集が可能
- 将来的には `iret` でRing 3に遷移し、syscall経由で動作させることが可能

---

## ディレクトリ構成

```
CreateOs/
├── boot/           アセンブリ: エントリポイント、GDT/IDTのCPU命令(lgdt, lidt)
│   ├── boot.asm        Multibootヘッダ + _start（GRUBからの入口）
│   ├── gdt.asm         lgdt命令実行 + セグメントレジスタ再ロード
│   └── idt.asm         lidt命令実行 + ISRスタブ(256個の割り込みエントリ)
├── kernel/         カーネルコア: 割り込み、タイマー、キーボード、システムコール
│   ├── main.c          カーネルメイン。全サブシステムの初期化を統括
│   ├── gdt.c/h         GDTエントリ設定 + TSS
│   ├── idt.c/h         IDTエントリ設定
│   ├── isr.c/h         CPU例外ハンドラ(0-31)
│   ├── irq.c/h         ハードウェア割り込みハンドラ(32-47) + PICリマップ
│   ├── timer.c/h       PIT(100Hz) + tick_count管理
│   ├── keyboard.c/h    PS/2キーボード + スキャンコード→ASCII変換
│   ├── syscall.c/h     int 0x80 システムコール(write, getpid, exit)
│   ├── panic.c/h       kernel_panic: 致命的エラー時の停止処理
│   └── io.h            inb/outb インラインアセンブリ(I/Oポート操作)
├── mm/             メモリ管理
│   ├── pmm.c/h         物理メモリ管理(ビットマップ方式、4KiBページ単位)
│   ├── vmm.c/h         仮想メモリ管理(ページディレクトリ/テーブル、Identity Mapping)
│   └── kheap.c/h       カーネルヒープ(バンプアロケータ、kmalloc)
├── proc/           プロセス管理
│   ├── process.c/h     PCB(Process Control Block)、プロセス生成/終了
│   ├── scheduler.c/h   ラウンドロビンスケジューラ
│   └── switch.asm      コンテキストスイッチ(レジスタ保存/復元)
├── drivers/        デバイスドライバ
│   ├── vga.c/h         VGAテキストモード(80x25)、カーソル制御
│   └── serial.c/h      シリアルポート(COM1)、QEMUデバッグ出力
├── lib/            ランタイムライブラリ
│   ├── string.c/h      strlen, strcmp, strncmp, memset, memcpy 等
│   └── printf.c/h      kprintf(カーネル用printf、VGA+シリアル同時出力)
├── user/           ユーザ空間
│   ├── shell.c         シェルのメインループ + コマンド処理
│   ├── libc.c/h        ユーザ用Cライブラリ(syscallラッパー)
│   └── user_start.asm  ユーザプロセスのエントリポイント
├── Makefile            ビルドシステム
├── linker.ld           リンカスクリプト(メモリレイアウト定義)
└── docs/
    └── design.md       詳細設計ドキュメント
```

---

## ビルド・実行方法

### 必要なパッケージ

```bash
sudo apt install nasm qemu-system-x86 gcc-multilib g++-multilib make xorriso grub-pc-bin grub-common mtools
```

### ビルドと実行

```bash
make          # ISO作成 (createos.iso)
make run      # QEMU起動 (VGA画面 + シリアルコンソール)
make debug    # QEMU + GDB (ポート1234で待機、-d int,cpu_reset付き)
make clean    # クリーンアップ (*.o, .bin, .iso を削除)
```

### なぜこれで起動するのか

`make run` が動く理由は、ビルドから起動までの役割分担がはっきりしているためである。

1. `make` がカーネル本体 `createos.bin` をビルドする
2. `grub-mkrescue` が `createos.bin` を含む起動可能ISO `createos.iso` を作る
3. `make run` が QEMU を起動し、そのISOを仮想CD-ROMとして接続する
4. QEMU 上で BIOS → GRUB → `createos.bin` の順に制御が渡る
5. GRUB が Multiboot ヘッダを見つけ、`boot/boot.asm` の `_start` にジャンプする
6. `_start` が `kernel_main()` を呼び、最後に `shell_main()` が `createos>` プロンプトを表示する

つまり、このOSは「WSL上で直接ハードウェアを起動している」のではなく、
QEMU が提供する仮想PCの中で起動している。
そのため、ホストが Linux ネイティブでも WSL でも、QEMU が動けば基本的な開発は可能である。

### WSL で QEMU の画面が開く理由

WSL2 自体は仮想マシン上の Linux 環境だが、Windows 側に Linux GUI アプリの表示機能
（一般に WSLg と呼ばれる構成）が有効な環境では、Linux のGUIアプリを Windows の
ウィンドウとして表示できる。

`make run` が実行する `qemu-system-i386` は GUI を持つアプリケーションであり、
このプロジェクトでは `-display none` や `-nographic` を付けていない。
そのため、表示先が利用可能なら QEMU は VGA 画面用のウィンドウを開く。

同時に、`-serial stdio` によりカーネルログはターミナルにも出力される。
このプロジェクトの `kprintf` は VGA とシリアルの両方へ同時出力するため、
QEMU の画面とターミナルの両方で起動の様子を確認できる。

### GUI が出なくても起動している場合がある

WSL 上の QEMU では、GUI ウィンドウが空白のままだったり
`Guest has not initialized the display (yet).`
のようなメッセージが出ることがある。
これは QEMU の表示系の都合であり、OSカーネルが即座に停止したことを必ずしも意味しない。

起動確認では、まずシリアルログを見るのが確実である。
次のような表示が出ていれば、カーネルは正常に初期化を進めている。

```text
[boot] Multiboot verified (magic=0x2badb002)
[init] Setting up GDT...
[init] All subsystems initialized!
CreateOs Shell v0.1
createos>
```

GUI を使わず、ターミナルだけで確認したい場合は次のように起動できる。

```bash
qemu-system-i386 -cdrom createos.iso -serial stdio -m 128M -display none
```

---

## シェルコマンド一覧

起動後 `createos>` プロンプトが表示されたら、以下のコマンドが使える。

| コマンド | 説明 | 使用例 |
|----------|------|--------|
| `help` | 利用可能なコマンド一覧を表示 | `help` |
| `echo` | 引数のテキストをそのまま出力 | `echo Hello, OS!` |
| `pid` | 現在のプロセスIDを表示 | `pid` |
| `halt` | CPUを停止してシステムを終了 (`cli; hlt`) | `halt` |
| `clear` | VGA画面をクリア | `clear` |
| `ticks` | タイマー割り込みのカウント値を表示 (100Hz) | `ticks` |
| `mem` | 空きメモリページ数とKiB単位のサイズを表示 | `mem` |

---

## C++経験者向けメモ

このプロジェクトはC言語（+ NASM アセンブリ）で書かれている。
C++との主な違いを以下にまとめる。

### クラスがない → struct + 関数群

C言語にはclassがない。構造体はメンバ変数だけを持ち、メソッドは持てない。
構造体のポインタを第1引数に渡す関数群で代替する。

```c
// C++ なら:  process.exit(status);
// C では:   process_exit(&process, status);

typedef struct process {
    uint32_t pid;
    process_state_t state;
    struct process *next;       // 自己参照にはタグ名が必要
} process_t;
```

Linuxカーネルもこの「struct + 関数群」パターンでOOP的に設計されている。

### 標準ライブラリがない → すべて自前実装

`-nostdlib -nostdinc -ffreestanding` でビルドするため、`<stdio.h>` も `<string.h>` も使えない。
`strlen`, `strcmp`, `memset`, `memcpy`, `kprintf` 等を `lib/` ディレクトリに自前で実装している。

### typedef struct パターン

C言語では `struct` タグ名だけでは型名として使えない。毎回 `struct process` と書く必要がある。
`typedef` で別名を付けるのが定番パターン。

```c
// typedef なし: struct process p; と毎回書く必要がある
// typedef あり: process_t p; と書ける
typedef struct process {
    ...
} process_t;
```

### static の意味が違う → ファイルスコープ限定

C言語のトップレベル `static` は「このファイル内だけで見える」という意味。
C++の無名名前空間 (`namespace { }`) に相当する。

```c
// C:   static void helper(void) { ... }   ← このファイルからのみ呼べる
// C++: namespace { void helper() { ... } } ← 同じ効果
```

### 関数ポインタ → std::function の代わり

コールバックや割り込みハンドラの登録に関数ポインタを使う。

```c
// C++: std::function<void(registers_t*)> handler;
// C:
typedef void (*isr_handler_t)(registers_t *);
isr_handler_t interrupt_handlers[256];
```

### void* の暗黙変換

C言語では `void*` から他のポインタ型への暗黙変換が許される。
C++ではキャストが必要。

```c
// C:   uint32_t *ptr = pmm_alloc_page();   // void* → uint32_t* OK
// C++: auto ptr = static_cast<uint32_t*>(pmm_alloc_page());  // キャスト必須
```

### ヘッダガード → #pragma once の代わり

このプロジェクトでは伝統的なヘッダガードを使用している。

```c
// C++でよく使う:  #pragma once (非標準だが広くサポート)
// Cの伝統的な方法:
#ifndef GDT_H
#define GDT_H
// ...
#endif
```

---

## デバッグ方法

### シリアル出力（最も基本的なデバッグ手段）

`make run` で起動すると、QEMUの `-serial stdio` オプションにより、
`kprintf` の出力がVGA画面だけでなくホストのターミナルにも表示される。
VGA画面はスクロールで流れてしまうが、ターミナル側でログを確認できる。

```bash
make run
# ターミナルにカーネルの起動ログが表示される
# [boot] Multiboot verified (magic=0x2badb002)
# [boot] Memory: 128 MiB
# [init] Setting up GDT...
# ...
```

### GDBリモートデバッグ

`make debug` でQEMUをデバッグモードで起動し、別ターミナルからGDBで接続する。

```bash
# ターミナル1: QEMU起動（-s -S オプションでGDB待ち）
make debug

# ターミナル2: GDB接続
gdb createos.bin
(gdb) target remote :1234
(gdb) break kernel_main
(gdb) continue
(gdb) next
(gdb) info registers
(gdb) x/20x $esp          # スタックの中身を見る
```

### トリプルフォルト（再起動ループ）のデバッグ

カーネルが即座に再起動を繰り返す場合、トリプルフォルトが発生している。
QEMUの割り込みログで原因を特定できる。

```bash
qemu-system-i386 -cdrom createos.iso -serial stdio -m 128M \
    -d int,cpu_reset -no-reboot
```

- `-d int`: 割り込み/例外が発生するたびにログ出力。どの例外が起きたか分かる
- `-d cpu_reset`: CPUリセット（トリプルフォルト）時にログ出力
- `-no-reboot`: トリプルフォルト時に再起動せずQEMUを停止。ログが流れずに確認できる

よくあるトリプルフォルトの原因:
- GDTやIDTの設定ミス（サイズ、ベースアドレス）
- ページングの設定ミス（ページディレクトリ/テーブルのアライメント）
- スタックオーバーフロー（16KiBしかないので注意）
- 割り込みハンドラ内でのページフォルト（ダブルフォルト→トリプルフォルト）
