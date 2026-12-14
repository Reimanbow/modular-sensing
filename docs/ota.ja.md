# UART 経由の TIM の更新（OTA）

[English](ota.md) | 日本語

このブランチの TIM は、動作中に UART0 からファームウェアを更新できます。ROM のダウンロードモードに入る必要はありません。ダウンロードモードに確実に入れない WTIM 基板 v2.0（[hardware/wtim/ERRATA.md](../hardware/wtim/ERRATA.md) の 1 番）のための機能です。ESP32-H2-DevKitM-1 でも同じように使えます。

新しい画像は、2 つある OTA スロットのうち使っていない方に書き込み、確認してから起動します。途中で失敗しても、TIM は今の画像のまま動き続けます。

## 準備

### パーティション

`tim/partitions.csv` には、アプリのスロットが 2 つ（ota_0 / ota_1、各 960 KB）あり、factory パーティションはありません。ブートローダのロールバック（`CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE`）を有効にしています。

別のブランチで作った `tim/sdkconfig` が残っている場合は、これらの設定が反映されるよう、消してからビルドしてください。

### 初回の書き込み

OTA の受信機能は TIM のファームウェアに入っているので、最初の 1 回だけは esptool（ダウンロードモード）で書き込みます。パーティション表が変わるので、flash 全体を消去してから書き込みます。

```
python3 tools/dev.py tim build
python3 tools/dev.py tim erase -p PORT
python3 tools/dev.py tim flash -p PORT
```

WTIM 基板 v2.0 では、ダウンロードモードに入るまで何度か試す必要があることがあります（ERRATA の 1 番）。

### 接続

OTA には ESP32-H2 の UART0（115200 bps）を使います。

- WTIM 基板 v2.0: 書き込み用ヘッダ J1 に USB-UART 変換器をつなぎます。TX と RX は交差させます（ERRATA の 2 番）。
- DevKitM: USB-UART ブリッジ側の USB ポート（通常 `/dev/ttyUSB*`）を使います。ESP32-H2 内蔵の USB（`/dev/ttyACM*`）は UART0 ではないので、OTA は通りません。

## 使い方

```
python3 tools/dev.py tim build
python3 tools/dev.py tim ota flash -p PORT
```

`ota flash` はビルド結果（`tim/build/tim.bin`）を送り、次の順に進めます。

1. TIM の状態を問い合わせる（HELLO）
2. 使っていないスロットを消去し、画像を送る（BEGIN、DATA）
3. 画像を検査する（END）。すべての検査に通ったときだけ、次回起動するスロットに選ぶ
4. TIM を再起動し（REBOOT）、新しい画像が応答するのを待つ
5. 新しい画像を確定する（CONFIRM）。以後はロールバックしない

1〜2 分ほどかかります。同じ画像がすでに動いている場合は何も送りません（`--force` で送ります）。

ほかのコマンド:

```
python3 tools/dev.py tim ota info    -p PORT   # 実行中のスロット、版、状態を表示
python3 tools/dev.py tim ota confirm -p PORT   # 実行中の未確定の画像を確定する
python3 tools/dev.py tim ota reboot  -p PORT   # 再起動する（未確定の画像なら元に戻る）
python3 tools/dev.py tim ota abort   -p PORT   # 更新を中止する
```

`--image PATH` で別の画像ファイルを送れます。`--no-confirm` を付けると、新しい画像を確定せずに終わります。

注意:

- OTA とモニタは、同じポートを同時に開けません。先にモニタを閉じてください。
- OTA のフレームが届くと（`ota info` も含む）、TIM は最後のフレームから 30 秒間、UART0 へのログ出力を止めます。

## 安全のしくみ

- **ロールバック:** 新しい画像は、ホストが更新経路で通信できたことを確かめて CONFIRM を送ったときにだけ確定します。それより前に再起動すると（電源断も含む）、ブートローダが元のスロットに戻します。
- **起動前の検査:**
  - 受信した長さと、受信データの SHA-256
  - ESP-IDF による画像の検査（`esp_ota_end()`）
  - flash から読み返した SHA-256
  - 画像のプロジェクト名が `tim` であること（`CONFIG_UART_OTA_PROJECT_NAME`）。NCAP など別のプロジェクトの画像は起動しない
  - 画像に OTA の受信機能が入っていること（更新経路を失わないため）
- **中断:** 転送の中断、CRC の不一致、タイムアウト（30 秒間フレームが来ない）では、更新を破棄し、TIM は今の画像のまま動き続けます。

## プロトコル

フレームはリトルエンディアンです。

```
magic(A5 51) | ver(1) | type(1) | seq(2) | len(2) | payload(len) | crc32(4)
```

crc32 は magic から payload の末尾までを対象にします（`zlib.crc32` と同じ）。応答は type | 0x80 と同じ seq を持ち、payload の先頭は `status(1) | esp_err(4)` です。CRC が合わないフレームには応答せず、ホストが同じ seq で送り直します。どのコマンドも、送り直しても結果は変わりません。

- `01` HELLO: プロトコルの版、画像の状態、セッションの状態、スロットの大きさ、最大データ長、実行中のスロット、版、プロジェクト名、実行中の画像の SHA-256 を返す
- `02` BEGIN: `size(4) | sha256(32)`。使っていないスロットを消去する
- `03` DATA: `offset(4) | data(≤1020)`
- `04` END: `size(4) | sha256(32)`。検査をして、起動するスロットに選ぶ
- `05` ABORT: 更新を破棄する
- `06` REBOOT: 応答を送ってから再起動する
- `07` CONFIRM: 実行中の画像を確定する

受信側は `tim/components/uart_ota/`、ホスト側のツールは `tools/uart_ota.py` です。
