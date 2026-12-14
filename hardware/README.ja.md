# ハードウェア

[English](README.md) | 日本語

> ⚠️ **注意:** `wtim/` の TIM 基板（v2.0）には設計上の問題があり、使うのに手間がかかります。新しく製作することは推奨しません。TIM を用意する場合は、v1.0 の構成（ESP32-H2-DevKitM-1 + TCA9548A）を使ってください（[wtim](#wtim) を参照）。

このシステムの基板の KiCad 10 プロジェクトです。ハードウェアの設計は CERN Open Hardware Licence Version 2 - Permissive（CERN-OHL-P-2.0、[LICENSE](LICENSE)）で公開しています。リポジトリ内のソフトウェアは Apache-2.0 です。

- `sensor_module/` — センサモジュール（センサ + EEPROM AT24C32E（0x50）+ Grove コネクタ）。8 種類を 100 × 70 mm の 1 枚のパネルに並べています
- `wtim/` — WTIM 基板（ESP32-H2-MINI-1 + TCA9548A + Grove ポート 8 個）

各ディレクトリには、KiCad プロジェクト、回路図の PDF、製造に出した Gerber ファイルが入っています。

## sensor_module

パネルに載っているモジュール（8 種類）:

- 動作を確認したもの: MCP9808、SHT30、LSM6DSV16X、ADS1115 + TMP36、DS2484 + DS18B20、AS5600
- 基板での動作を確認できていないもの: BH1750、MLX90393。組み立てた個体では動作を確認できなかったため、この 2 つのセンサは試作配線で確認しました。原因は特定しておらず、基板の設計の問題か、実装（はんだ付け）の問題かは分かっていません

注意:

- U9 の回路図シートには ISM330DHCX と書かれていますが、実際には同じ LGA-14 のフットプリントに LSM6DSV16X を実装しました。`teds/sensors/lsm6dsv16x/` のセンサ定義は LSM6DSV16X 用です。
- 各モジュールに SDA・SCL のプルアップ抵抗（4.7 kΩ）が載っています。

できあがったモジュールの EEPROM は、writer（`writer/`）で書き込みます。

## wtim

TIM のハードウェアの版:

- v1.0: ESP32-H2-DevKitM-1 と TCA9548A のブレイクアウトボードを、ユニバーサル基板で組んだ試作
- v2.0: 最初に製造した専用基板（このディレクトリ）。**欠陥があるため製作非推奨**。基板の表面に版の表記はありません
- v3: v2.0 の問題を直した改良版（別ブランチ）

![TIM v1.0（DevKitM + TCA9548A、ユニバーサル基板）](../docs/img/tim_v1.jpg)

![TIM v2.0（WTIM 基板）](../docs/img/wtim.jpg)

v2.0 の問題の詳細と回避策は [wtim/ERRATA.md](wtim/ERRATA.md)（英語）にあります。

TIM を新しく用意する場合は、次のどちらかを使ってください。

- **v1.0: ESP32-H2-DevKitM-1 と TCA9548A のブレイクアウトボード（推奨）**: 動作を確認済みの構成です。I2C のピンは `menuconfig` → TIM application → I2C bus で設定します（DevKitM は SDA = GPIO8、SCL = GPIO9）。
  - TCA9548A からセンサモジュールまでの接続（コネクタや配線）は、各自で用意してください。センサモジュールのコネクタのピン配置は [docs/adding_a_sensor.ja.md](../docs/adding_a_sensor.ja.md) にあります。
  - 動作を確認したのは、ユニバーサル基板で組み、TCA9548A のポートを 2 つだけ外に出した構成です。
- **v3: 改良版の基板**: v2.0 の問題を直した設計です。別ブランチで公開しますが、実機ではまだ確かめていません。確認できたら、ここにマージします。

## 外部ライブラリの部品

基板ファイルには、使っているフットプリントとシンボルがすべて埋め込まれています。そのため、3D モデルを除けば、追加のライブラリなしでプロジェクトを開けます。

- ESP32-H2-MINI-1（`wtim/`）: シンボル、フットプリント、3D モデルは Espressif の KiCad ライブラリのものです。3D モデルを表示するには、KiCad の Plugin and Content Manager から「Espressif KiCad Library」を入れてください。
- AS5600 のシンボルとフットプリント、BH1750 のフットプリント（`sensor_module/lib/`）、L1008 インダクタのフットプリント（`wtim/easyeda_parts.pretty/`）は、EasyEDA/LCSC のライブラリから easyeda2kicad で変換したものです。EasyEDA の 3D モデルは含めていません。AS5600 と L1008 は KiCad 標準の対応する 3D モデルを使い、BH1750 は 3D モデルなしです。
- それ以外は KiCad の標準ライブラリの部品です。
