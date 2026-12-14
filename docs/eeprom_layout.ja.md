# センサモジュールの EEPROM の中身

[English](eeprom_layout.md) | 日本語

センサモジュールの EEPROM（AT24C32E、4 KB、I2C アドレス 0x50）には、チャンネルごとに TEDS が入っています。必須は 2 種類で、Calibration TEDS を使う場合は計 3 種類です。EEPROM イメージは `teds/build.py` で作り、writer で書き込みます（[adding_a_sensor.ja.md](adding_a_sensor.ja.md)）。

## 全体の並び

EEPROM の先頭から、エントリが順に並びます。最後に終端の印 `FF FF` を置きます。

```
[チャンネル番号 1B][TEDS の種類 1B][長さ 2B][TEDS 本体 ...]
[チャンネル番号 1B][TEDS の種類 1B][長さ 2B][TEDS 本体 ...]
...
[FF][FF]
```

- **チャンネル番号**: モジュール内の番号で、1 から始まります。TIM はこれを、TIM 全体で重ならないチャンネル番号に振り直します。
- **TEDS の種類**: IEEE 1451.0 の TEDS アクセスコードです。
  - 3: TransducerChannel TEDS（必須）
  - 5: Calibration TEDS（任意）
  - 7: End-Users' Application-Specific TEDS（センサスクリプト、必須）
- **長さ**: TEDS 本体のバイト数です（ビッグエンディアン）。

`build.py` は、存在する TEDS をチャンネル順に並べます。TIM は全体を先頭から読むので、順番は問いません。

Meta TEDS、PHY TEDS、User's Transducer Name TEDS のような TIM 全体の TEDS（チャンネル 0）は、センサモジュールには入れません。

## TEDS 本体

各 TEDS とも、IEEE 1451.0 の TEDS の形をしています。

```
[TEDS の長さ 4B][フィールド（TLV）...][チェックサム 2B]
```

- **TEDS の長さ**: フィールドとチェックサムを合わせたバイト数です（ビッグエンディアン）。
- **フィールド**: 種類（Type）、長さ（Length）、値（Value）の並びです。最初のフィールドは TEDS の識別子（Type 3）です。
- **チェックサム**: 先頭の「TEDS の長さ」とフィールドの全バイトを足し、その 16 ビットの 1 の補数をとったものです。

### TransducerChannel TEDS（種類 3）

チャンネルが何を返すかを表します。Length は 1 バイトです。NCAP は主に次のフィールドを使います。

- PhysicalUnits（Type 12）: 物理量の単位。SI の基本単位ごとの指数で表します。
- Sample（Type 18）: 生データの形
  - DatModel（Type 40）: 0 = 符号付き整数、1 = 符号なし整数
  - ModLenth（Type 41）: 1 サンプルのバイト数
  - SigBits（Type 42）: 有効なビット数

ほかのフィールド（測定範囲、誤差、時間など）も入れますが、NCAP は表示や変換には使いません。

### Calibration TEDS（種類 5）

生データを物理量に直す係数です。Length は 1 バイトです。この実装では、線形の補正（LinOnly）だけを使います。

```
[TEDS の長さ][識別子 (Type 3)][LinOnly (Type 20) [CoefSet (Type 51): Float32 × 2 = 切片 a0, 傾き a1]][チェックサム]
```

NCAP は `値 = a0 + a1 × 生データ` を計算します。Calibration TEDS がないチャンネルでは、a0 = 0、a1 = 1 として扱います。

### End-Users' Application-Specific TEDS（種類 7）

センサスクリプトを入れる場所です。IEEE 1451.0 では中身を利用者が自由に決めてよい TEDS で、この実装ではセンサスクリプトの入れ物として使います。

**この TEDS だけ、フィールドの Length を 2 バイト（ビッグエンディアン）にしています。** 255 バイトを超える長いスクリプトも入れられるようにするためです。識別子（Type 3）の最後のバイト（TupleLength）を 2 にして、これを示しています。

```
[TEDS の長さ 4B]
[Type 3 ][Length 2B][識別子: 00 FF 07 02 02]
[Type 10][Length 2B][EndUserData]
    [スクリプトの種類 1B][Length 2B][スクリプト本体]
    [スクリプトの種類 1B][Length 2B][スクリプト本体]
    ...
[チェックサム 2B]
```

スクリプトの種類と、TIM が実行するタイミングは次のとおりです。

- 0x01 INIT: TIM の起動時に 1 回。モジュールのチャンネル 1 の INIT だけが実行されます。
- 0x02 OPERATE: NCAP がチャンネルを Operating 状態にするとき（XdcrEither fn=1）
- 0x03 IDLE: NCAP がチャンネルを Idle 状態にするとき（XdcrEither fn=2）
- 0x20 READ: NCAP がデータを読むたび（XdcrOperate fn=1）
- 0x10 CONFIG、0xFF RESET: 予約（実行されません）

スクリプト本体の命令は [sensor_script.ja.md](sensor_script.ja.md) を見てください。

## 例: MCP9808（1 チャンネル）

`python3 teds/build.py mcp9808` で作ったイメージの先頭です。

```
01 03 00 65  00 00 00 61  03 05 00 FF 03 02 01  0A 01 01  ...
│  │  └───┘  └─────────┘  └──────────────────┘  └──────┘
│  │  長さ   TEDS の長さ  識別子 (TC TEDS)      CalKey = 1
│  └ 種類 3（TransducerChannel TEDS）
└ チャンネル 1
```

このあとにチャンネル 1 の Calibration TEDS（種類 5）、End-Users' Application-Specific TEDS（種類 7）のエントリが続き、最後に `FF FF` があります。
