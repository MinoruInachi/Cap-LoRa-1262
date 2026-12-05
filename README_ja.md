# Cap-LoRa-1262

M5Stack CardputerZero と、Cap LoRa-1262 アクセサリに内蔵された SX1262 無線機の
ための LoRa チャットアプリケーションです。

[English](README.md)

## 機能

- 日本語を含む LoRa テキストメッセージの送受信
- CardputerZero ランチャーと同じ入力メソッドである fcitx5 による日本語入力
- 無線の状態、RSSI/SNR、SPI プローブ結果、初期化診断の表示
- Cap ハードウェアなしで UI を開発するための SDL デスクトップ表示

## 依存関係

リポジトリをクローンしたら、ブートストラップスクリプトを一度実行します。

```bash
./bootstrap.sh
```

このスクリプトは `lvgl`、`spdlog`、`smooth_ui_toolkit`、RadioLib、`pigweed` を
`dependencies/` 以下に取得します。RadioLib は SX1262 ドライバを提供します。
デバイスビルドでは、Pigweed の Linux ユーザー空間ドライバである `pw_spi_linux`、
`pw_i2c_linux`、`pw_digital_io_linux`(およびそれらが依存する Pigweed モジュール)
をバイナリに組み込みます。SDL ビルドでは Pigweed を使用しません。
SDL ビルドには SDL2 の開発用ファイルが必要です。

ブートストラップスクリプトは CardputerZero ランチャー(`launcher`、
`feature/jpinput` ブランチ)も取得します。デバイスビルドでは、日本語入力のために
その fcitx5 D-Bus クライアントとキー処理ヘルパーのみをコンパイルします。日本語
対応には、すべてのビルドで FreeType(`libfreetype-dev`)が、デバイスビルドでは
さらに GLib/GIO(`libglib2.0-dev`)が必要です。`CAP_LORA_JAPANESE_INPUT`
(デフォルトは `AUTO`)は、これらが見つかった場合に日本語対応を有効にします。
`ON` にすると見つからないときにエラーとし、`OFF` にすると日本語対応なしでビルド
します。Debian パッケージは常に `ON` でビルドされます。fcitx5 ブリッジのテスト
には `dbus-run-session`(`dbus-daemon`)も必要です。

## ビルド

SDL デスクトップでのテスト用:

```bash
cmake -S . -B build/sdl -DCAP_LORA_USE_SDL=ON
cmake --build build/sdl -j8
```

CardputerZero 上でのネイティブビルド:

```bash
cmake -S . -B build/cp0 -DCAP_LORA_USE_SDL=OFF
cmake --build build/cp0 -j8
```

デスクトップ用とデバイス用のバイナリは、それぞれ `dist/sdl/` と `dist/device/`
に出力されます。

SDL のテストをローカルで実行するには:

```bash
cmake -S . -B build/tests -DCAP_LORA_USE_SDL=ON -DBUILD_TESTING=ON
cmake --build build/tests -j8
ctest --test-dir build/tests --output-on-failure
```

GitHub Actions はデバイス向けテストスイート(`CAP_LORA_USE_SDL=OFF`)の実行と
Debian パッケージのビルドのみを行います。SDL のビルドとテストはローカル開発用
です。

起動時と終了時のログは、強制終了の期限を過ぎても失われないよう即座にフラッシュ
されます。LVGL の警告とアサーション失敗にはソース上の位置が含まれます。終了
シグナルのテストは `SPDLOG_LEVEL=debug` を有効にしてメインループの各フェーズを
ログに記録し、失敗時にはプロセスの終了コードと取得したログを出力します。手動で
実行するときも `SPDLOG_LEVEL=debug` を設定すれば同じ診断情報を得られます。

## 使い方

SDL ビルドの実行:

```bash
CAP_LORA_SDL_ZOOM=2 ./dist/sdl/Cap-LoRa-1262
```

電波法令に関する注意画面では、デフォルトで **Decline** が選択されており、選ぶと
アプリが終了します。`C` または右キーで **Accept** を選び、Enter で確定します。
同意する前に `7` または Space で **Don't show again**(次回から表示しない)を
切り替えられます。LoRa を有効にするには無線リージョンを選択します。設定を
スキップすると、無線がオフの状態でアプリが開きます。
Info を開いて `S` を押すとリージョン選択画面に戻ります。周波数と出力を個別に
設定していたバージョンからアップグレードした場合は、リージョンを選び直して
ください。更新された注意画面はアップグレード時に一度表示され、その後は再び非表示に
できます。

`Z`/`C` または左右キーでリージョンを順に切り替えます。選択画面には、保存前に
周波数、空中線電力(伝導)、デューティ比、帯域幅が表示されます。Enter で保存、
Esc でスキップまたはキャンセルします。通信するには、他の Cap Chat デバイスも
同じリージョンを使う必要があります。

選択画面には Meshtastic のリージョン表を `NP_865` まで表の順序で一覧表示します。
Cap のハードウェアの周波数範囲 868–923 MHz にチャネル全体が収まらないリージョン
は、表の周波数範囲、出力上限、デューティ比を表示しますが、保存はできません。
対応リージョンでは、キャリアを重なる範囲の中央に置き、出力を Cap の最大値である
22 dBm に制限します。アプリは実行中、直近 1 時間の送信時間(エアタイム)を
記録します。所在地に合ったリージョンを選び、ポイント・ツー・ポイント通信に
適用される規則に従ってください。[Meshtastic のリージョン表](https://meshtastic.org/docs/configuration/radio/lora/#region) · [Cap の仕様](https://docs.m5stack.com/en/cap/Cap_LoRa-1262)

`JP` は、Cap LoRa-1262 の日本の技術基準適合証明(922.0–923.4 MHz、
1.5–5.0 mW)および ARIB STD-T108 の範囲に収まるよう、Meshtastic の表とは異なる
設定になっています。

- 922.2 MHz(単位チャネル 32)、125 kHz、SF11、5 dBm(約 3.2 mW)。
- 毎フレーム送信前にキャリアセンスを行います。瞬時 RSSI が −80 dBm 未満の
  状態が 5 ms 以上続かなければ、"Channel busy" で送信に失敗します。
- 1 回の送信は最大 4 秒(127 バイトのフレームは SF11 で約 2.9 秒)、各送信後に
  50 ms 以上の休止を入れます。
- 送信時間は直近 1 時間あたり最大 360 秒(デューティ比 10%)。

以前のバージョン(921.75 MHz、SF12)を実行している JP デバイスとは、この
バージョンでは通信できません。

キー操作:

- `Z`/`C` または左右キー: Messages と Info を切り替え
- `F`/`X` または上下キー: メッセージを選択、または Info をスクロール。`Fn+F`/`Fn+X` でメッセージを選択
- Enter: メッセージを作成、または選択中のメッセージに返信
- `Ctrl+C`/`Ctrl+V`: 選択中のメッセージをコピー、またはエディタに貼り付け
- `Fn+H`(デスクトップでは `H`): ヘルプを開く。Esc で閉じる
- Esc: ダイアログを閉じる、または終了

### 自動返信

アプリは受信したメッセージに自動で返信できます。Info ページで `A` を押すと
モードを切り替え、`E` で不在メッセージを編集します。モードが有効な間は、
Messages の右上に `AUTO: SIGNAL` または `AUTO: AWAY` が表示されます。

| モード | 返信内容 |
| --- | --- |
| オフ | 自動返信しない(デフォルト) |
| 電波テスト | 受信したすべてのメッセージに、その受信時の電波状況を返信します。例: `[Auto] RSSI -87 dBm, SNR 6.5 dB`。一方のデバイスで有効にし、もう一方から通信距離を測るのに使います。 |
| 不在メッセージ | 各送信者に、不在メッセージ(最大 100 バイト、日本語入力可)を 10 分に 1 回返信します。 |

- 自動返信は返信先のメッセージを引用し、`[Auto] ` で始まります。`[Auto] ` で
  始まるメッセージには自動返信しないため、自動返信を有効にした 2 台のデバイスが
  延々と返信し合うことはありません。
- 返信前に 0.5〜2.5 秒のランダムな待ち時間を入れるため、同じメッセージを受信した
  デバイスが一斉に送信することはありません。自動返信は 5 秒に最大 1 回で、待機中の
  返信は常に 1 件までです。
- 自動返信も他のメッセージと同様にリージョンの規則(デューティ比、JP では
  キャリアセンス)に従います。無線で送信できなかった返信は破棄され、後で再送は
  されません。チャネルがビジーの場合は最大 10 秒まで再試行します。
- モードと不在メッセージは `~/.config/Cap-LoRa-1262/auto-reply` に保存され、
  再起動後も保持されます。

### 日本語入力

日本語入力には、ランチャーの日本語入力用にデバイス上でセットアップされた fcitx5
と mozc、anthy、skk のいずれかを使います(`applaunch-fcitx5-*` パッケージ。
ランチャーの `docs/ime-fcitx5.ja.md` を参照)。アプリは別プロセスとして動作し、
セッションバス上に独自の fcitx5 入力コンテキストを開きます。

- メッセージエディタでは `Ctrl+Space` で日本語入力と直接入力を切り替えます。
  右上のバッジにモード(`あ` または `A`)が表示されます。
- ローマ字で入力します。未変換の文字列と変換候補は画面下部に表示されます。
  Space で変換して次の候補を選び、Enter で確定、Esc で取り消し、Backspace で
  削除します。変換中の文字列がないときは、従来どおり Enter でメッセージを送信し、
  Esc でエディタを閉じます。
- 日本語モードでメッセージ一覧から文字を入力すると、そのキーを変換の最初の
  キーとしてエディタが開きます。
- ニックネームは ASCII のみのため、ニックネームエディタでは日本語入力は
  無効です。
- メッセージはバイト数で制限され(116 バイト、返信時は 107 バイト)、日本語は
  1 文字 3 バイトなので、1 メッセージに入るのは日本語で約 38 文字です。
- ランチャーの設定 Settings > Keyboard > Japanese Input はこのアプリにも適用され、
  アプリ起動時に読み込まれます。fcitx5 が動作していない場合、キーはそのまま
  アプリに渡されます。

受信した日本語も入力した日本語も、APPLaunch がインストールする Noto Sans CJK
フォント(`/usr/share/APPLaunch/share/font/NotoSansCJK-Regular.ttc`)、
デスクトップでは `fonts-noto-cjk` のフォントで描画されます。フォントがない場合、
日本語の文字は四角形で表示されます。SDL ビルドは日本語を表示できますが、日本語
入力には対応していません。

| 変数 | 用途 |
| --- | --- |
| `CAP_LORA_CJK_FONT` | デフォルトの場所の代わりに使う CJK フォントのパス |
| `CP0_IME` | `0` にすると、ランチャーの設定に関わらず日本語入力をオフにする |
| `CP0_IME_KEY_TIMEOUT_MS` | 各キーに対する fcitx5 の応答を待つ時間(デフォルト 800 ms、50〜10000) |
| `CP0_IME_BADGE` | `0` にすると入力モードのバッジを非表示にする |

SDL ビルドは LoRa の UI をすべて表示し、初期化、送信、受信/エコーのテストには
シミュレーションのバックエンドを使います。SPI、GPIO、I2C にはアクセスしません。
実際のハードウェアの初期化は、Cap を取り付けた CardputerZero 上のデバイス
ビルドでのみ行われます。

## ハードウェア

デバイスビルドは Cap の SX1262 を SPI 経由で初期化し、CardputerZero の GPIO/I2C
インターフェースを通じてリセット、BUSY、IRQ、電源を制御します。バックエンドは
次の環境変数による上書きを受け付けます(いずれも省略可能で、デフォルトは
CardputerZero と Cap の配線に合わせてあります)。

| 変数 | 用途 |
| --- | --- |
| `LORA_SPI_DEV` | SPI デバイスのパスを明示的に指定(未指定時は `/dev/spidev0.1`、次に `/dev/spidev0.0` を探索) |
| `LORA_RST_CHIP`、`LORA_RST_OFFSET` | SX1262 リセット用の GPIO チップとライン |
| `LORA_BUSY_CHIP`、`LORA_BUSY_OFFSET` | SX1262 BUSY 用の GPIO チップとライン |
| `LORA_IRQ_CHIP`、`LORA_IRQ_OFFSET` | SX1262 IRQ 用の GPIO チップとライン |
| `HAT_5VOUT_CHIP`、`HAT_5VOUT_OFFSET` | 5V 電源レール用のアクティブローの GPIO を明示的に指定。両方の値を設定する必要があります |

Debian パッケージはアプリを APPLaunch のユーザーとして起動します。このユーザーは、
CardputerZero のイメージで設定されているとおり、`video`、`input`、`gpio`、`spi`、
`i2c` グループに所属している必要があります。パッケージの udev ルールは、`gpio`
グループに `ext_5v_out/brightness` への書き込み権限のみを付与します。UI と無線
プロトコルのコードは root では実行されません。

無線の初期化エラーと SPI/GPIO の診断情報はアプリ内に表示されます。

## パッケージ

実行ファイルは `/usr/share/Cap-LoRa-1262/` 以下にインストールされます。
パッケージはアイコンを APPLaunch の共有画像ディレクトリに、デスクトップエントリを
`/usr/share/APPLaunch/applications/` 以下にインストールします。これらは
CardputerZero ランチャーが動的アプリケーションに使うパスです。APPLaunch に置くのを
ランチャー連携用のファイルだけにすることで、LoRa のソースや実行ファイルとの
分離を保っています。

APPLaunch から旧来の組み込み LoRa ページを削除する際は、ランチャーの `lora`
表示順トークンを残してください。デスクトップエントリは `Name=LoRa` を使っており、
このトークンによって、この外部アプリケーションが以前の組み込みエントリと同じ位置
に表示されます。共有の cp0 LoRa ソースを削除する前に、APPLaunch の
`CONFIG_CP0_LVGL_INIT_LORA`(および、他に利用者がいなければその RadioLib
コンポーネント)を無効にしてください。

x86 Linux または WSL2 ホスト上で、Docker ラッパーを使って CardputerZero 向けの
`arm64` Debian パッケージをビルドします。

```bash
./packaging/docker/package_deb.sh
```

Docker によるパッケージングでは、CardputerZero の BSP を HTTPS でダウンロードし、
`v0.0.4` について公開されている SHA-256 を検証します。別の BSP リリースを使う
場合は、ラッパーを実行する前に `BSP_VERSION`/`BSP_URL` と、その 64 文字の
`BSP_SHA256` の両方を設定してください。検証されていないアーカイブはデフォルトで
拒否されます。`CAP_LORA_ALLOW_UNVERIFIED_BSP=1` は、信頼できるローカルミラーに
対してのみ使用してください。

代わりに CardputerZero 上でネイティブにパッケージを作成するには、次を実行します。

```bash
./packaging/deb/package_deb.sh
```

生成されたパッケージは `dist/` に出力されます。

```text
dist/m5cardputerzero-cap-lora-1262_<version>_m5stack1_arm64.deb
```

依存関係のライセンスについては [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)
を参照してください。
