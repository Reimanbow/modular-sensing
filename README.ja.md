# modular-sensing

[English](README.md) | 日本語

IEEE 1451.0-2024 に基づく、センサモジュールを差し替えて使う IoT センサネットワークの実装です。

TIM（センサをつなぐ側の機器）はセンサ固有のドライバを持ちません。センサの情報（TEDS）と、センサを読むための I2C 操作の手順（センサスクリプト）は、センサモジュール上の EEPROM に入っています。TIM は起動時にそれを読み、書かれたとおりに I2C を操作するだけです。そのため、ファームウェアを書き換えずに、新しい種類のセンサを使えます。

## 構成

```
NCAP（M5Stack CoreS3 + ESP32-H2 RCP）
  │ Thread（IEEE 802.15.4）
  ├── TIM（ESP32-H2、Sleepy End Device）
  │     └── TCA9548A（I2C マルチプレクサ、8 ポート）
  │           ├── センサモジュール（センサ + EEPROM AT24C32E @0x50）
  │           ├── センサモジュール
  │           └── ...
  └── TIM ...
```

- **NCAP**: Thread ネットワークを作り、TIM を見つけて TEDS を読み、定期的に測定値を取ります。生データは TEDS に書かれた単位と校正係数で物理量に変換します。
- **TIM**: 起動時に TCA9548A の全ポートを調べ、見つかったセンサモジュールにチャンネル番号を割り当てます。NCAP から読み出しを命じられると、EEPROM のセンサスクリプトを実行し、生データを返します。
- **センサモジュール**: 対応する I2C センサと、TEDS とセンサスクリプトを入れた EEPROM（アドレス 0x50）を載せた小基板です。

詳しくは [docs/architecture.ja.md](docs/architecture.ja.md) を見てください。

![TIM v1.0（DevKitM + TCA9548A、ユニバーサル基板。推奨）](docs/img/tim_v1.jpg)

![TIM v2.0（WTIM 基板、ESP32-H2 + TCA9548A、8 ポート。新規製作は非推奨）](docs/img/wtim.jpg)

![センサモジュール（AS5600、DS18B20、LSM6DSV16X、MCP9808、SHT30、ADS1115 + TMP36）](docs/img/sensor_modules.jpg)

## 対応するセンサ

対応するのは、次の 2 つを満たすセンサです。

- 読み出しまでの I2C 操作を、センサスクリプトの命令（[docs/sensor_script.ja.md](docs/sensor_script.ja.md)）で書ける
- 読んだ値を、線形の換算（値 = a0 + a1 × 生データ）で物理量にできる

`teds/sensors/` にある定義と、実機での確認状況は次のとおりです。`python3 teds/build.py --list` が表示するのは定義の一覧で、実機で確認したかどうかは表しません。

- 実機で物理量の値まで確認（専用基板）: SHT30、MCP9808、LSM6DSV16X、AS5600、ADS1115 + TMP36、DS2484 + DS18B20
- 実機で物理量の値まで確認（試作配線）: VEML7700、SCD41、MAX30102、MLX90614、LPS33HW、BH1750、MLX90393、VEML6075、INA260。VEML6075 の UVCOMP1/UVCOMP2 は換算式がないため、カウント値のまま返す
- 生データの取得まで確認: BMP388（個体ごとの補償係数を使う非線形の換算が要るため、物理量への変換は未対応）

## ディレクトリ

- `components/core/` — IEEE 1451.0 の中核（メッセージ、TEDS、コマンド処理、センサスクリプトの実行）。ESP-IDF に依存しない
- `components/thread_comm/` — Thread（OpenThread）上の通信モジュール
- `ncap/` — NCAP のファームウェア（ESP32-S3）
- `tim/` — TIM のファームウェア（ESP32-H2）
- `writer/` — センサモジュールの EEPROM に書き込むためのファームウェア（ESP32 系向け）
- `teds/` — センサごとの TEDS とセンサスクリプトの定義、EEPROM イメージの生成ツール
- `hardware/` — 基板の KiCad データ（センサモジュール、WTIM）
- `tools/dev.py` — ビルド・書き込み用の補助スクリプト

## 必要なもの

ハードウェア:

- NCAP: M5Stack CoreS3 と M5Stack Module Gateway H2（ESP32-H2、Thread の RCP として使う）
- TIM: ESP32-H2 と TCA9548A。`hardware/wtim/` の WTIM 基板、または ESP32-H2-DevKitM-1 と市販の TCA9548A ボード
  - WTIM 基板（v2.0）には設計上の問題があるため、新しく製作することは推奨しません。詳しくは [hardware/README.ja.md](hardware/README.ja.md) を見てください
- センサモジュール: I2C センサと AT24C32E（アドレス 0x50）。`hardware/sensor_module/` に基板データがあります
- EEPROM 書き込み用: ESP32 系のボード 1 台。EEPROM への書き込み自体は I2C が使えるマイコンなら何でもできますが、用意しているソフトウェア（`writer/`）は ESP32 系向けだけです

ソフトウェア:

- Docker（ESP-IDF v5.5 のコンテナでビルドするので、ESP-IDF のインストールは不要）
- Python 3

書き込みとモニタはホスト側で動きます。初回に `.venv/` が作られ、esptool、esp-idf-monitor、PyYAML が入ります。

確認済み: ESP-IDF v5.5。v5.4 では ESP32-H2 の v1.x チップ（DevKitM など）が不安定でした。

## 使い方

### 1. Thread ネットワークの設定

`sdkconfig.defaults` にあるネットワークキーなどは、公開されている見本の値です。そのまま使うと、誰でも同じネットワークに参加できます。

1. `sdkconfig.defaults.local.example` を `sdkconfig.defaults.local` にコピーし、自分の値を書きます。このファイルは git の管理外です。
2. NCAP と TIM は同じファイルを読むので、両方が同じ設定になります。

この設定は `sdkconfig` を作るときにしか読まれません。値を変えたら、`ncap/sdkconfig` と `tim/sdkconfig` を消してからビルドし直してください。

### 2. RCP の準備（初回のみ）

Module Gateway H2 に、ESP-IDF の `examples/openthread/ot_rcp` をビルドして書き込みます。書き込みには M5Stack の ESP32 Downloader を使います。手順は M5Stack の [Module Gateway H2 のページ（Learn）](https://docs.m5stack.com/en/module/Module_Gateway_H2#learn) を見てください。

NCAP と RCP は UART でつながっています（460800 bps、CoreS3 側 RX GPIO10 / TX GPIO17、RCP のリセット GPIO7）。

### 3. NCAP と TIM のビルドと書き込み

```
python3 tools/dev.py ncap run          # ビルド → 書き込み → モニタ
python3 tools/dev.py tim run
```

個別に実行することもできます。

```
python3 tools/dev.py <ncap|tim|writer> build
python3 tools/dev.py <ncap|tim|writer> flash   [-p PORT]
python3 tools/dev.py <ncap|tim|writer> monitor [-p PORT]
python3 tools/dev.py <ncap|tim|writer> menuconfig
python3 tools/dev.py <ncap|tim|writer> erase   [-p PORT]   # flash 全体を消去
```

このブランチの TIM は、動作中に UART 経由で更新することもできます（OTA）。[docs/ota.ja.md](docs/ota.ja.md) を見てください。

TIM は Light Sleep に入るので、ESP32-H2 内蔵の USB（`/dev/ttyACM*`）では接続が切れます。DevKitM なら UART 側の USB ポートを使ってください。

### 4. センサモジュールの書き込み

1. writer を一度だけビルドして書き込みます。
   ```
   python3 tools/dev.py writer build
   python3 tools/dev.py writer flash
   ```
   既定は ESP32 です。別のチップなら、先に `python3 tools/dev.py writer idf set-target esp32h2` のように指定します。
   writer の SDA・SCL のピンは menuconfig（`python3 tools/dev.py writer menuconfig`）で設定できます。使う ESP32 ボードのピン配置を確認してください。
2. 設定した SDA・SCL と、3.3 V・GND をセンサモジュールにつなぎ、書き込むセンサ定義（`teds/sensors/` のディレクトリ名）を指定します。
   ```
   python3 tools/dev.py writer image sht30
   ```
   `teds/sensors/sht30/` から EEPROM イメージを作り、writer に転送します。writer は再起動すると 0x50 の EEPROM に書き込み、読み返して確認し、結果を `PASS` か `FAIL` で表示します。

センサを変えるときは、`writer image` だけを実行し直します。writer の再ビルドは要りません。

定義のあるセンサの一覧は `python3 teds/build.py --list` で見られます（実機での確認状況は「対応するセンサ」を見てください）。新しいセンサを追加する方法は [docs/adding_a_sensor.ja.md](docs/adding_a_sensor.ja.md) にあります。

### 5. 動かす

1. センサモジュールを TIM の TCA9548A につなぎます。
2. NCAP の電源を入れ、次に TIM の電源を入れます。センサモジュールは TIM の起動時にしか読まれないので、モジュールを差し替えたら TIM を再起動してください。
3. NCAP のモニタに、各チャンネルの値が 5 秒ごとに表示されます。

## 主な設定（menuconfig）

TIM（`python3 tools/dev.py tim menuconfig` → TIM application）:

- Dummy mode: センサなしで、固定値を返すチャンネルで通信だけを試す
- I2C bus: SCL / SDA のピン（既定は WTIM 基板の 11 / 10。DevKitM なら 9 / 8）、クロック、TCA9548A のアドレス
- Sensor READ implementation: モジュールの SCRIPT_READ を実行する（既定）か、比較用にファームウェアへ組み込んだハードコードのドライバを使うかを選ぶ。ドライバは MCP9808 / SHT30 / ADS1115 + TMP36 / DS2484 + DS18B20 のうち 1 つをビルド時に選ぶ。スクリプトと同じ I2C 通信・待機・ポーリングを行い、同じ生データを返す。選んだセンサ以外は読めない
- SCRIPT_READ のキャッシュ: 起動時にセンサスクリプトを RAM に読み込んでおく（既定で有効）
- RAWDATA ログ: センサから読んだ生データをログに出す
- 計測用 GPIO: 読み出し中だけ GPIO を HIGH にする（ロジックアナライザ用）

NCAP（`python3 tools/dev.py ncap menuconfig` → NCAP application）:

- LCD 表示: CoreS3 の画面に状態を表示する（既定で有効）
- 自動ポーリング: TIM の発見、TEDS の読み出し、定期測定を自動で行う（既定で有効）
- 計測用 GPIO: 読み出しコマンドの送信から応答までの間 GPIO を HIGH にする

### NCAP の画面

![NCAP の画面（CoreS3）](docs/img/ncap.jpg)

TIM ごとに状態を表示します。

- `SETUP`: TIM を見つけ、TEDS を読んでいる
- `OK`: 定期測定中
- `LOST`: 応答がなくなり、測定を止めた。TIM から再び通知（TimAnnouncement か Heartbeat）が届くと再開する
- `FAILED`: TIM のチャンネル一覧を取得できなかった
- `GONE`: TIM が離脱を通知した（このリポジトリの TIM は離脱を通知しないため、通常は表示されない）

## ドキュメント

- [docs/architecture.ja.md](docs/architecture.ja.md) — 全体の構成と動作の流れ
- [docs/eeprom_layout.ja.md](docs/eeprom_layout.ja.md) — センサモジュールの EEPROM の中身
- [docs/sensor_script.ja.md](docs/sensor_script.ja.md) — センサスクリプトの命令
- [docs/adding_a_sensor.ja.md](docs/adding_a_sensor.ja.md) — 新しいセンサモジュールの作り方
- [docs/ieee1451_scope.ja.md](docs/ieee1451_scope.ja.md) — 実装している IEEE 1451.0 の範囲
- [docs/ota.ja.md](docs/ota.ja.md) — UART 経由の TIM の更新（OTA）
- [hardware/README.ja.md](hardware/README.ja.md) — 基板

## 関連論文

このリポジトリには、次の論文で使った実装が入っています。

> Reima Yamazaki and Masayuki Iwai, "Sensor Replacement Without Firmware Changes Using Self-Describing Sensor Modules", 投稿準備中

- 論文で評価した 16 構成は、「対応するセンサ」に挙げたものです。
- 評価に使った TIM のファームウェアは、`feat/ota` ブランチのものです。`main` の TIM との違いは UART 経由のファームウェア更新（受信部、その設定、パーティション）だけで、センサの読み出しとセンサスクリプトの実行は同じです。TIM のファームウェア以外は `main` のものを使いました。
- 論文でスクリプトと比較しているドライバ組み込み版は、`tim menuconfig` → Sensor READ implementation で選べます。
- 評価の後に、SHT30 の湿度チャンネルの校正係数を、TEDS の単位に合わせて 100/65535（%）から 1/65535（0〜1 の比）に直しました。生データには影響しません。

このリポジトリを引用するときは、[CITATION.cff](CITATION.cff) を参照してください。

## ライセンス

- ソフトウェア: Apache-2.0（[LICENSE](LICENSE)）
- ハードウェア（`hardware/`）: CERN-OHL-P-2.0（[hardware/LICENSE](hardware/LICENSE)）
