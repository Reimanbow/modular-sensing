# 全体の構成と動作の流れ

[English](architecture.md) | 日本語

## 3 つの役割

- **NCAP**（Network Capable Application Processor）: M5Stack CoreS3（ESP32-S3）。Thread のネットワークを作り（Leader になる）、TIM を管理します。Thread の無線は、UART でつないだ ESP32-H2（RCP）が担当します。
- **TIM**（Transducer Interface Module）: ESP32-H2。Thread の Sleepy End Device として NCAP の子になります。TCA9548A の 8 つのポートにセンサモジュールをつなぎます。
- **センサモジュール**: I2C センサと EEPROM（AT24C32E、アドレス 0x50）を載せた基板です。EEPROM には、チャンネルごとの TEDS とセンサスクリプトが入っています。

TIM にはセンサ固有のコードがありません。どのセンサをどう読むかは EEPROM のセンサスクリプトに書かれていて、TIM はそれを実行するだけです。読んだ生データの意味（単位、符号、校正係数）は TEDS に書かれていて、NCAP がそれを使って物理量に変換します。

## ソフトウェアの層

```
ncap/ , tim/            アプリケーション（起動処理、ポーリング、センサの読み出し）
components/core/        IEEE 1451.0（メッセージ、TEDS、コマンド処理、センサスクリプト）
components/thread_comm/ IEEE 1451.0 の通信モジュールの Thread 実装（UDP ポート 1451）
ESP-IDF / OpenThread
```

`components/core/` は ESP-IDF の API を使いません。I2C や EEPROM の読み出しは、アプリケーション側からコールバックで渡します。

## TIM の起動

1. NVS から UUID を読みます。初回は MAC アドレスから作って保存します。TIM はこの UUID で区別されます。
2. TCA9548A のポート 0〜7 を順に開き、0x50 に EEPROM があるかを調べます。
3. EEPROM が見つかったら、中身を先頭から読んでチャンネル数を数え、空いている番号の小さい順に TIM 全体のチャンネル番号を割り当てます（ポート 0 のモジュールから順に 1, 2, ...）。
4. 各モジュールのセンサスクリプト（INIT）を 1 回実行して、センサを初期化します。
5. 既定では、各チャンネルの READ スクリプトを RAM に読み込んでおきます（キャッシュ）。
6. Thread のネットワークに参加し、NCAP に TimAnnouncement を送ります。
7. あとは NCAP からのコマンドを待ちます。30 秒ごとに Heartbeat を送ります。NCAP から最初のコマンドが届くまでは、Heartbeat の代わりに TimAnnouncement を送り直します。

センサモジュールを読むのは起動時だけです（コールドプラグ）。動作中にモジュールを抜き差ししても反映されません。センサモジュールが 1 つも見つからないと、TIM はそこで止まります。

## NCAP の起動と TIM の発見

1. RCP をリセットし、Thread のネットワークを作ります。
2. TimAnnouncement を受け取ると、その TIM 用の処理を始めます。
   1. TIM Discovery（CommonCmd fn=13）で TIM の名前を読む
   2. Transducer Discovery（CommonCmd fn=14）でチャンネル番号の一覧を読む
   3. 各チャンネルの TransducerChannel TEDS と Calibration TEDS を読む（CommonCmd fn=2）
   4. 全チャンネルを Operating 状態にする（XdcrEither fn=1）
   5. 定期測定を始める
3. 定期測定では、5 秒ごとに各チャンネルのデータを読みます（XdcrOperate fn=1）。

全チャンネルの読み出しが何回か続けて失敗すると、その TIM の測定を止めます。TIM から TimAnnouncement か Heartbeat が届くと、発見からやり直します。

## 1 回の測定の流れ

```
NCAP                                  TIM
 │ XdcrOperate fn=1（チャンネル N）     │
 │ ───────────────────────────────▶ │ チャンネル N → TCA9548A のポートと
 │                                    │ モジュール内のチャンネル番号を引く
 │                                    │ ポートを開く
 │                                    │ READ スクリプトを実行（I2C の読み書き）
 │            生データ（バイト列）       │
 │ ◀─────────────────────────────── │
 │ TEDS の情報で物理量に変換して表示    │
```

NCAP は、生データを次のように変換します。

1. 生データを、先頭が上位のバイトになるように並べて整数にします。
2. TransducerChannel TEDS の SigBits（有効ビット数）で下位のビットだけを残します。DatModel が 0 なら符号付き、それ以外は符号なしとして扱います。
3. Calibration TEDS の係数で `値 = a0 + a1 × 生データ` を計算します。Calibration TEDS がなければ、生データをそのまま値とします。
4. TransducerChannel TEDS の PhysicalUnits から SI 単位の表記を作り、値と一緒に表示します。

物理量の名前（温度、湿度など）は TEDS にないので、表示しません。

## 通信

- NCAP と TIM の間は、Thread 上の UDP（ポート 1451）で IEEE 1451.0 のメッセージをやり取りします。
- TIM は Sleepy End Device です。無線は普段止まっていて、1 秒ごと（menuconfig で変更可）に NCAP に溜まっているデータを取りに行きます。そのため、NCAP が送ったコマンドを TIM が受け取り始めるまでに、このポーリング周期に応じた待ちが加わります。応答にかかる時間には、これに加えて、センサの変換待ちや、チャンネルを順に読む時間がかかります。
- TIM は、実行する処理がない間は自動で Light Sleep に入ります。
