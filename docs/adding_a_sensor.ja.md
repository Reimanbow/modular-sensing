# 新しいセンサモジュールの作り方

[English](adding_a_sensor.md) | 日本語

新しいセンサを使うのに、TIM や NCAP のファームウェアを変える必要はありません。センサの定義ファイルを書き、EEPROM イメージを作って、センサモジュールの EEPROM に書き込むだけです。

## 1. ハードウェア

センサモジュールには、次のものを載せます。

- I2C センサ
- EEPROM: AT24C32E（4 KB）。I2C アドレスは 0x50 に固定します
- I2C のプルアップ抵抗（`hardware/sensor_module/` では SDA、SCL とも 4.7 kΩ）
- TIM につなぐコネクタ（Grove、4 ピン）

コネクタのピン配置（WTIM 基板の各ポートと同じ）:

- 1: SCL
- 2: SDA
- 3: 3.3 V
- 4: GND

注意点:

- センサの I2C アドレスは 0x50 と、TCA9548A のアドレス（既定 0x70）以外にしてください。
- ポートごとに TCA9548A で切り替えるので、別々のポートに挿したモジュールどうしは同じアドレスでも構いません。1 つのモジュールの中では、アドレスが重ならないようにしてください。
- 電源は 3.3 V です。

## 2. 定義ファイルを書く

`teds/sensors/<センサ名>/` を作り、チャンネルごとに次のファイルを置きます。N は 1 から始まる連番です。

- `tc_teds_chN.yaml` — TransducerChannel TEDS（必須）
- `cal_teds_chN.yaml` — Calibration TEDS（任意）
- `euasteds_chN.asm` — センサスクリプト（必須）

既存の `teds/sensors/mcp9808/`（1 チャンネル）や `teds/sensors/sht30/`（2 チャンネル）は記入例として参考になります。

### TransducerChannel TEDS（`tc_teds_chN.yaml`）

ひな形 `teds/sensors/tc_teds.yaml` から始めます。IEEE 1451.0 がセンサのチャンネルに求める必須項目はすべて入っていて、値を埋める箇所は `FILL` になっています。`FILL` をすべて値に置き換えてください。数値の項目でデータシートに値がなければ `.nan` と書きます。`FILL` を `null` にしてはいけません。`null` にするとその項目が TEDS から省かれます。`self_test` を 1 にした場合は `test_time` も埋めます。特に大事なのは次の項目です。

- `cal_key`: Calibration TEDS を付けるなら 1、付けないなら 0
- `physical_units`: 単位を SI の基本単位の指数で書きます。例えば温度（K）は `kelvins: 1`、圧力（Pa = m⁻¹·kg·s⁻²）は `meters: -1`、`kilograms: 1`、`seconds: -2` です。
- `sample`: NCAP が生データを読むときの形
  - `dat_model`: 0 = 符号付き整数、1 = 符号なし整数
  - `mod_lenth`: 生データのバイト数。スクリプトを `END rN` で終えるなら 8 です。
  - `sig_bits`: 有効なビット数。NCAP は生データの下位 sig_bits ビットだけを使い、符号付きならその最上位ビットを符号とみなします。

### Calibration TEDS（`cal_teds_chN.yaml`）

生データから物理量（SI 単位）への変換式 `値 = intercept + slope × 生データ` の係数を書きます。

```yaml
calibration:
  intercept: 273.15   # a0
  slope: 0.0625       # a1
```

例えば MCP9808 は 1 LSB が 0.0625 °C なので、ケルビンにするには slope = 0.0625、intercept = 273.15 です。

このファイルがないチャンネルでは、NCAP は生データをそのまま値として表示します。

### センサスクリプト（`euasteds_chN.asm`）

データシートの読み出し手順を、[sensor_script.ja.md](sensor_script.ja.md) の命令で書きます。

```
INIT:
    WRITE 0x18, 0x08, 0x03      # 分解能を 0.0625 °C に設定
    END none

READ:
    WRITE_READ r0, 0x18, 0x05, 2    # 温度レジスタ（0x05）を 2 バイト読む
    LOAD r1, 0xfff
    AND r0, r1                      # 下位 12 ビットだけ残す
    END r0
```

書くときの注意:

- INIT は、モジュールのチャンネル 1 のものだけが起動時に実行されます。センサ全体の初期化は、チャンネル 1 の INIT にまとめてください。
- 複数のチャンネルが同じ測定から値を取る場合（温度と湿度など）、READ はチャンネルごとに独立して実行されます。各チャンネルの READ で測定から読み出しまでを行い、自分の値だけを残してください。
- READ は `END r0`（8 バイト）か `END buffer` で返します。`mod_lenth` をそのバイト数に合わせてください。
- OPERATE と IDLE は、使わなければ `END none` だけにするか、省略します。

## 3. EEPROM イメージを作る

```
python3 teds/build.py <センサ名>
```

`teds/build/<センサ名>/eeprom.bin` ができます。PyYAML が必要です。`build.py` を直接実行する場合は、`.venv/bin/python teds/build.py <センサ名>`（`tools/dev.py` が作る `.venv/`）を使うか、システムの Python に PyYAML を入れてください。`python3 tools/dev.py writer image` はイメージを自分で作るので、EEPROM に書き込むだけならこの手順は要りません。

## 4. 書き込む

writer を一度ビルドして書き込んであれば（README の「センサモジュールの書き込み」）、次の 1 行で済みます。

```
python3 tools/dev.py writer image <センサ名>
```

ESP32 系以外のマイコンや EEPROM ライタで書き込む場合は、`teds/build/<センサ名>/eeprom.bin` を EEPROM の 0 番地から書き込んでください。

writer は、0x50 の EEPROM が 1 か所だけ見つかったときにだけ書き込みます。センサモジュールは、writer の I2C に直接つなぐか、TCA9548A 経由でつないでください。結果は `PASS` か `FAIL` で表示されます。

## 5. 確かめる

1. モジュールを TIM につなぎ、TIM を再起動します。
2. TIM のログに `TIM_MODULE ... channels=N` が出れば、EEPROM が読めています。
3. NCAP のログに各チャンネルの値と単位が出れば完成です。

値がおかしいときは、TIM の menuconfig で RAWDATA ログを有効にすると、センサから読んだ生のバイト列を確認できます。
