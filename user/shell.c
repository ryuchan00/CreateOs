/* ==========================================================================
 * user/shell.c - カーネルモードで動作するシンプルなシェル
 * ==========================================================================
 *
 * ■ このファイルの概要:
 *   キーボード入力を読み取り、コマンドを解析・実行するシェル（対話型コマンドライン）。
 *   現状はカーネルモード（Ring 0）で直接動作している。
 *   将来的には user_start.asm の enter_usermode を使って Ring 3 に遷移し、
 *   システムコール経由でカーネル機能を呼び出す形に変更する予定。
 *
 * ■ OS概念 - シェルとは:
 *   シェル（shell）はOSのユーザインターフェース。ユーザが入力したコマンドを
 *   解釈して実行する。Linuxの bash や Windows の cmd.exe に相当する。
 *   本来はユーザ空間（Ring 3）で動作するプログラムだが、このOSではまだ
 *   ユーザ空間の仕組みが完成していないため、カーネル空間で直接動いている。
 *
 * ■ C言語とC++の違い - #include:
 *   C++では #include <iostream> のようにシステムヘッダを使うが、
 *   自作OSではOSが提供する標準ライブラリが存在しないため、
 *   すべて自作ヘッダを相対パスで #include している。
 *   C++の using namespace std; に相当するものはなく、
 *   関数名はすべてグローバル名前空間に置かれる。
 *
 * コマンド一覧: help, echo, pid, halt, clear, ticks, mem
 */

/* ---------------------------------------------------------------------------
 * ヘッダのインクルード
 * ---------------------------------------------------------------------------
 * C言語では、関数を使う前に「宣言」が必要。
 * C++でもヘッダで宣言するが、C言語では特に重要：
 *   - C++ではクラスのメンバ関数としてまとまるが、Cにはクラスがない
 *   - すべてが自由関数（フリー関数）なので、ヘッダで宣言を提供する
 *   - C99以前は、宣言なしの関数呼び出しが暗黙的に int を返すとみなされ、
 *     バグの原因になりやすかった
 */
#include "../kernel/keyboard.h"  /* keyboard_getchar(): キー入力をブロッキングで待つ */
#include "../drivers/vga.h"      /* vga_putchar(), vga_set_color(): VGA直接操作 */
#include "../lib/string.h"       /* strcmp(), strncmp(): 自作の文字列比較関数 */
#include "../lib/printf.h"       /* kprintf(): カーネル用printf（VGAに出力） */
#include "../kernel/syscall.h"   /* syscall番号の定義（将来のユーザモード用） */

/* ---------------------------------------------------------------------------
 * extern宣言
 * ---------------------------------------------------------------------------
 * C言語の extern は「この関数/変数は別のファイルで定義されている」という宣言。
 * C++でも同じキーワードがあるが、C++では extern "C" でCリンケージを指定する
 * 場面でよく見る。
 *
 * ここでは process_get_pid() がカーネル側（kernel/process.c など）に
 * 定義されているため、extern で宣言している。
 * ヘッダファイルに書いてインクルードするのが通常だが、
 * 小規模プロジェクトでは直接 extern 宣言することもある。
 *
 * ■ C++との違い:
 *   C++なら Process クラスのメンバ関数 process.getPid() にするところだが、
 *   C言語にはクラスがないので process_get_pid() のような
 *   「モジュール名_動詞_名詞」の命名規則で擬似的に名前空間を作る。
 *   これはCの非常に一般的なイディオム。（例: Linux の kmalloc, vfs_open 等）
 */
extern uint32_t process_get_pid(void);

/* ---------------------------------------------------------------------------
 * マクロ定数
 * ---------------------------------------------------------------------------
 * C言語の #define はプリプロセッサによるテキスト置換。
 * C++では constexpr int CMD_BUF_SIZE = 256; が推奨されるが、
 * C言語（特にC89/C99）では #define が定数定義の標準的な方法。
 *
 * 256バイトは1コマンドの入力バッファサイズ。
 * カーネルのスタック上に確保されるため、あまり大きくできない。
 * （カーネルスタックは通常4KiB〜8KiB程度しかない）
 */
#define CMD_BUF_SIZE 256

/* ===========================================================================
 * shell_main - シェルのメインループ
 * ===========================================================================
 *
 * ■ 関数シグネチャの違い (C vs C++):
 *   void shell_main(void) の (void) は「引数なし」を明示するCの書き方。
 *   C++では shell_main() と書けば引数なしだが、
 *   C言語で f() と書くと「引数の個数・型が不明」（旧式宣言）の意味になる！
 *   これはC言語の歴史的な罠で、必ず (void) と書くべき。
 *
 * ■ OS概念 - メインループ:
 *   シェルは「プロンプト表示 → 入力読取 → コマンド実行」を永久に繰り返す。
 *   while(1) の無限ループはOS/組み込み開発では極めて一般的。
 *   通常のアプリなら main() の return で終了できるが、
 *   OSのシェルは「終了」＝「システム停止」なので、自発的に終了しない。
 */
void shell_main(void) {
    /*
     * ■ C言語のローカル変数宣言:
     *   C89では変数宣言はブロックの先頭でなければならなかった。
     *   C99以降は途中宣言も可能だが、カーネル開発では
     *   先頭宣言のスタイルが今でも広く使われている（Linux カーネルなど）。
     *
     *   C++では for (int i = 0; ...) のように使用直前で宣言するのが主流。
     *
     * cmd_buf: コマンド入力を格納する固定長バッファ。
     *   C++なら std::string を使うところだが、C言語ではchar配列を使う。
     *   '\0' で終端するので、実質的に格納できるのは 255 文字。
     *
     * cmd_len: 現在のバッファ内の文字数を追跡するカウンタ。
     *   C++の std::string::size() に相当する情報を手動管理する。
     */
    char cmd_buf[CMD_BUF_SIZE];
    int cmd_len;

    /* --- バナー表示 ---
     * 起動時にシェルの情報を表示する。
     * kprintf は自作OSの printf 実装で、VGAテキストバッファに出力する。
     * 標準Cの printf は stdout に書くが、OSにはまだ stdout の概念がないため、
     * VGA（画面のビデオメモリ 0xB8000）に直接書き込んでいる。
     */
    kprintf("\n");
    kprintf("========================================\n");
    kprintf("  CreateOs Shell v0.1\n");
    kprintf("  Type 'help' for available commands\n");
    kprintf("========================================\n");

    /* ===================================================================
     * メインループ（REPL: Read-Eval-Print Loop）
     * ===================================================================
     * while(1) は「永遠に繰り返す」。
     *
     * ■ OS概念 - REPL:
     *   Read（入力を読む）→ Eval（評価・実行する）→ Print（結果を表示）→ Loop
     *   シェルの基本構造。Python対話モードや Node.js REPL と同じ考え方。
     */
    while (1) {
        /* --- プロンプト表示 ---
         * vga_set_color() でVGAの文字色を変更する。
         * プロンプト部分だけ緑色にして、ユーザ入力は白色に戻す。
         *
         * ■ OS概念 - VGAテキストモード:
         *   画面表示はVGAビデオRAM（0xB8000）への直接書き込み。
         *   各文字は2バイト: [ASCII文字][属性バイト(前景色+背景色)]
         *   GPUドライバは不要で、BIOSが起動時に設定したVGAモードをそのまま使う。
         */
        vga_set_color(VGA_LIGHT_GREEN, VGA_BLACK);
        kprintf("createos> ");
        vga_set_color(VGA_WHITE, VGA_BLACK);

        /* === コマンド入力フェーズ（Read） ===
         *
         * 1文字ずつキーボードから読み取り、cmd_buf に格納する。
         * Enter（'\n'）が押されたら入力完了。
         *
         * ■ C言語のイディオム - 手動バッファ管理:
         *   C++なら std::string に += で追加するだけだが、
         *   C言語ではchar配列のインデックスを自分で管理する。
         *   バッファオーバーフローを防ぐため、cmd_len < CMD_BUF_SIZE - 1 の
         *   境界チェックが必須（-1 は '\0' 終端文字の分）。
         *
         *   これはC言語で最も重要なセキュリティ上の注意点の一つ。
         *   C++の std::string は内部で自動的にメモリ管理するが、
         *   Cのchar配列にはそのような保護がない。
         */
        cmd_len = 0;
        while (1) {
            /*
             * keyboard_getchar() はブロッキング関数。
             * キー入力があるまでCPUを休止（hlt命令）して待つ。
             *
             * ■ OS概念 - ブロッキングI/O:
             *   入力がない間、CPUは hlt 命令で省電力状態に入り、
             *   キーボード割り込み（IRQ1）が発生すると復帰する。
             *   ビジーウェイト（CPUを100%使って待つ）ではないので効率的。
             *
             * ■ C vs C++:
             *   C++なら std::cin.get() に相当するが、
             *   ここではOSのキーボードドライバを直接呼んでいる。
             */
            char c = keyboard_getchar();

            if (c == '\n') {
                /* Enter キー: 改行を画面に表示して入力ループを抜ける */
                vga_putchar('\n');
                break;
            } else if (c == '\b') {
                /*
                 * Backspace キー: 最後の1文字を消す。
                 * cmd_len > 0 のチェックは、空の状態でバックスペースを
                 * 押してもバッファを壊さないようにするため。
                 *
                 * vga_putchar('\b') はVGAドライバ側で
                 * 「カーソルを1つ戻して、その位置のスペースで上書き」を行う。
                 */
                if (cmd_len > 0) {
                    cmd_len--;
                    vga_putchar('\b');
                }
            } else if (cmd_len < CMD_BUF_SIZE - 1) {
                /*
                 * 通常の文字: バッファに追加して画面にエコーバック。
                 *
                 * cmd_buf[cmd_len++] = c; は以下と同じ:
                 *   cmd_buf[cmd_len] = c;
                 *   cmd_len = cmd_len + 1;
                 * C/C++共通の後置インクリメントのイディオム。
                 *
                 * vga_putchar(c) で入力した文字を画面に表示する（エコーバック）。
                 * 通常のターミナルではOSがエコーバックを自動的に行うが、
                 * 自作OSでは自分でやる必要がある。
                 */
                cmd_buf[cmd_len++] = c;
                vga_putchar(c);
            }
            /*
             * else: バッファが満杯の場合は入力を無視。
             * これがバッファオーバーフロー防止の境界チェック。
             */
        }

        /*
         * ■ C言語の文字列 - ヌル終端:
         *   C言語の文字列は '\0'（ヌル文字、値は0）で終わる約束。
         *   これを「ヌル終端文字列」(null-terminated string) と呼ぶ。
         *   strlen(), strcmp() 等すべての文字列関数がこの約束に依存している。
         *
         *   C++の std::string は内部で長さを管理するが、
         *   Cの文字列は '\0' を見つけるまで走査するしかない。
         *   '\0' を付け忘れると、バッファを越えて読み続けるバグになる。
         */
        cmd_buf[cmd_len] = '\0';

        /*
         * 空コマンド（Enterだけ押した場合）はスキップ。
         * continue は while(1) ループの先頭に戻る。
         * bash でも空Enterを押すと何も起きないのと同じ挙動。
         */
        if (cmd_len == 0) continue;

        /* === コマンド解析・実行フェーズ（Eval + Print） ===
         *
         * if-else if チェーンでコマンドを判定する。
         * C++なら std::map<std::string, std::function> や switch-case（文字列は不可）
         * を使うかもしれないが、C言語では strcmp による比較が標準的な方法。
         *
         * ■ C言語のイディオム - strcmp() == 0:
         *   strcmp(a, b) は a == b のとき 0 を返す（直感に反するかもしれない）。
         *   C++の std::string なら == 演算子が使えるが、
         *   C言語では文字列を == で比較するとポインタの比較になってしまい、
         *   内容の比較にならない。これはC初心者がよく踏むバグ。
         *
         *   C++:  if (str == "help") { ... }     // OK: 内容を比較
         *   C:    if (str == "help") { ... }     // NG!: ポインタ（アドレス）を比較
         *   C:    if (strcmp(str, "help") == 0)   // OK: 内容を比較
         */
        if (strcmp(cmd_buf, "help") == 0) {
            /* help コマンド: 利用可能なコマンド一覧を表示 */
            kprintf("Available commands:\n");
            kprintf("  help   - Show this help message\n");
            kprintf("  echo   - Echo text (usage: echo <text>)\n");
            kprintf("  pid    - Show current process ID\n");
            kprintf("  halt   - Halt the system\n");
            kprintf("  clear  - Clear the screen\n");
            kprintf("  ticks  - Show timer tick count\n");
            kprintf("  mem    - Show memory info\n");

        } else if (strncmp(cmd_buf, "echo ", 5) == 0) {
            /*
             * echo コマンド（引数あり）: "echo " の後の文字列を表示する。
             *
             * strncmp(cmd_buf, "echo ", 5) は最初の5文字だけを比較する。
             * これにより "echo hello" の先頭が "echo " かどうか判定できる。
             *
             * cmd_buf + 5 はポインタ演算で、"echo " の後の文字列を指す。
             * ■ C言語のイディオム - ポインタ演算:
             *   cmd_buf が "echo hello world" の場合、
             *   cmd_buf + 5 は "hello world" を指すポインタになる。
             *   C++でもポインタ演算は使えるが、通常は str.substr(5) を使う。
             *   Cではメモリコピーなしで部分文字列を参照できる利点がある。
             */
            kprintf("%s\n", cmd_buf + 5);

        } else if (strcmp(cmd_buf, "echo") == 0) {
            /* echo コマンド（引数なし）: 空行を表示 */
            kprintf("\n");

        } else if (strcmp(cmd_buf, "pid") == 0) {
            /*
             * pid コマンド: 現在のプロセスIDを表示する。
             *
             * ■ OS概念 - PID (Process ID):
             *   OSがプロセス（実行中のプログラム）を識別するための一意な番号。
             *   Linuxでは ps コマンドや getpid() システムコールで取得できる。
             *   このOSでは process_get_pid() でカーネルのプロセス管理構造体から
             *   直接PIDを取得している（本来はシステムコール経由にすべき）。
             *
             * kprintf の %d は int 型を10進数で表示するフォーマット指定子。
             * C++の std::cout << pid とは違い、型を明示的に指定する必要がある。
             */
            kprintf("PID: %d\n", process_get_pid());

        } else if (strcmp(cmd_buf, "halt") == 0) {
            /*
             * halt コマンド: システムを停止する。
             *
             * ■ OS概念 - cli と hlt 命令:
             *   cli (Clear Interrupt Flag): 割り込みを無効化する。
             *     これにより、タイマー割り込みやキーボード割り込みが来なくなる。
             *   hlt (Halt): CPUを停止する。割り込みが来るまで何もしない。
             *     cli で割り込みを禁止した状態で hlt すると、永久に停止する。
             *
             *   この2命令の組み合わせは x86 OSの「安全な停止」の定番パターン。
             *
             * ■ C言語のイディオム - インラインアセンブリ:
             *   __asm__ volatile("...") はGCCのインラインアセンブリ構文。
             *   C++でも同じ構文が使える（GCC/Clangの拡張）。
             *   volatile は「最適化で削除するな」という指示。
             *   コンパイラは副作用がないと判断したコードを削除することがあるが、
             *   volatile をつけると必ず実行される。
             *
             * ■ セキュリティ注意:
             *   cli と hlt は特権命令（Ring 0 のみ）。
             *   ユーザモード(Ring 3)で実行すると一般保護例外(#GP)が発生する。
             *   このシェルがカーネルモードで動いているからこそ実行できる。
             */
            kprintf("Halting system...\n");
            __asm__ volatile("cli; hlt");

        } else if (strcmp(cmd_buf, "clear") == 0) {
            /*
             * clear コマンド: 画面をクリアする。
             * vga_clear() はVGAバッファ(0xB8000)全体をスペース文字で埋める。
             * Linuxの clear コマンドや、C++の system("cls") に相当。
             */
            vga_clear();

        } else if (strcmp(cmd_buf, "ticks") == 0) {
            /*
             * ticks コマンド: タイマーのティックカウントを表示する。
             *
             * ■ C言語のイディオム - ブロック内 extern 宣言:
             *   extern uint32_t timer_get_ticks(void); をここで宣言している。
             *   通常はファイル先頭やヘッダで宣言するが、
             *   使用箇所の近くに書くことで「この関数はここでだけ使う」と
             *   意図を明確にしている。Cのコードで時々見かけるパターン。
             *   C++ではあまり見ないスタイルだが、Cでは合法。
             *
             * ■ OS概念 - タイマーティック:
             *   PIT（Programmable Interval Timer）が一定間隔で割り込み(IRQ0)を
             *   発生させ、そのたびにカウンタを+1する。
             *   OS起動からの経過時間を大まかに測定できる。
             *   例: 100Hzに設定していれば、100 ticks = 1秒。
             *
             * %u は unsigned int 型のフォーマット指定子。
             * uint32_t は符号なし32bit整数なので %u を使う（%d だと負の値に見えることがある）。
             */
            extern uint32_t timer_get_ticks(void);
            kprintf("Timer ticks: %u\n", timer_get_ticks());

        } else if (strcmp(cmd_buf, "mem") == 0) {
            /*
             * mem コマンド: 空きメモリ情報を表示する。
             *
             * ■ OS概念 - 物理メモリ管理 (PMM: Physical Memory Manager):
             *   物理メモリを4KiBのページ単位で管理している。
             *   pmm_get_free_page_count() は未使用のページ数を返す。
             *   空きページ数 × 4KiB = 空きメモリ量（KiB単位）。
             *
             *   例: free_pages = 1000 → 1000 × 4 = 4000 KiB ≈ 3.9 MiB の空き
             *
             * ■ OS概念 - ページ:
             *   x86のメモリ管理では、メモリを4096バイト(4KiB)のブロック「ページ」
             *   に分割して管理する。これはハードウェア（MMU）がサポートする単位。
             *   malloc() のような細かい単位の割り当ては、ページの上に構築される。
             */
            extern uint32_t pmm_get_free_page_count(void);
            uint32_t free_pages = pmm_get_free_page_count();
            kprintf("Free pages: %u (%u KiB)\n", free_pages, free_pages * 4);

        } else {
            /*
             * 不明なコマンド: エラーメッセージを表示する。
             * %s でユーザが入力した文字列をそのまま表示する。
             *
             * ■ セキュリティ注意 - フォーマット文字列攻撃:
             *   kprintf(cmd_buf) と書くと、ユーザが "%x%x%x" のような
             *   入力をした場合にスタックの内容が漏洩する（フォーマット文字列攻撃）。
             *   kprintf("%s\n", cmd_buf) と書くことで、cmd_buf は純粋な
             *   文字列データとして扱われ、安全。
             *   C++の std::cout << cmd_buf にはこの問題がない。
             */
            kprintf("Unknown command: %s\n", cmd_buf);
        }
    }
    /*
     * ここには到達しない（while(1) の無限ループのため）。
     * return文がないが、void関数なので問題ない。
     * コンパイラが「到達不能コード」の警告を出す場合がある。
     */
}
