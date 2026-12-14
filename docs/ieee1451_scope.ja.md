# 実装している IEEE 1451.0 の範囲

[English](ieee1451_scope.md) | 日本語

この実装は IEEE 1451.0-2024 のうち、センサの値を NCAP からの命令で読み出すのに必要な部分に絞っています。規格のすべてを実装しているわけではありません。

## 動作のモード

- TEDS は静的です。動作中に TEDS は変わりません。
- サンプリングは Immediate（命令を受けたときに測る）だけです。
- データは命令されたときにだけ送ります（自発的な送信やストリーミングはしません）。
- バッファリングはしません（1 回の命令で 1 サンプル）。
- センサモジュールは TIM の起動時にだけ認識します（コールドプラグ）。

## TIM が受け付けるコマンド

ここにないコマンドには、TIM は CommandRejected（ILLEGAL_MODE）を返します。

CommonCmd（クラス 1）:

- fn=1 Query TEDS
- fn=2 Read TEDS segment
- fn=3 Write TEDS segment — 受け付けますが、TEDS は読み出し専用なので常にエラーを返します
- fn=4 Update TEDS — fn=1 と同じ情報を返します
- fn=5 Run self-test — 自己診断は用意していないので、エラーを返します
- fn=6〜12 Status 関係（SRMask、status-event / status-condition レジスタ、SEProtocol の読み書き）
- fn=13 TIM discovery
- fn=14 Transducer discovery

XdcrOperate（クラス 3）:

- fn=1 Read TransducerChannel data-set segment

XdcrEither（クラス 4）:

- fn=1 TransducerChannel Operate
- fn=2 TransducerChannel Idle
- fn=4 Read trigger state
- fn=7 Read AddressGroup assignment

TIMActive（クラス 6）:

- fn=1 Read TIM version
- fn=3 / fn=4 Store / Recall operational setup — 保存先を用意していないので、エラーを返します
- fn=5 Read IEEE 1451.0 version
- fn=6 / fn=7 Transducer event notification / Set event threshold — 受け付けますが、何もしません

AnyState（クラス 7）:

- fn=1 Reset — チャンネルの状態をリセットします（TIM の再起動はしません）

## TIM から NCAP への通知

- TimAnnouncement（AnyState fn=2）: 起動時に送ります。NCAP からの最初のコマンドが届くまで、30 秒ごとに送り直します。
- TimHeartbeat（AnyState fn=3）: 30 秒ごとに送ります。

TimDeparture、TransducerAnnouncement、TransducerDeparture は送りません。

## TEDS

センサモジュールの EEPROM に、チャンネルごとに次の TEDS を入れます（[eeprom_layout.ja.md](eeprom_layout.ja.md)）。

- TransducerChannel TEDS（アクセスコード 3）
- Calibration TEDS（アクセスコード 5）: 線形の補正（LinOnly）のみ
- End-Users' Application-Specific TEDS（アクセスコード 7）: センサスクリプトの入れ物

規格からの違い:

- End-Users' Application-Specific TEDS だけ、フィールドの長さを 2 バイトにしています。

TIM 全体の TEDS（チャンネル 0）は提供していません。

- Meta TEDS、PHY TEDS: なし
- User's Transducer Name TEDS: なし。TIM の名前は「WTIM」に固定で、TIM どうしは UUID で区別します

## NCAP

NCAP は、上のコマンドのうち次のものを使って TIM を管理します。

- TIM の発見: TimAnnouncement を受け、fn=13、fn=14 で TIM とチャンネルを調べる
- TEDS の読み出し: fn=2 で TransducerChannel TEDS と Calibration TEDS を読む
- 測定: XdcrEither fn=1 で Operating にしてから、XdcrOperate fn=1 で 5 秒ごとに読む

NCAP の自動処理（menuconfig の自動ポーリング）を切ると、NCAP のサービスと受信処理だけが残ります。独自の処理を書く場合に使います。

## 通信

IEEE 1451.0 の通信モジュールのインタフェースを、Thread（OpenThread）上の UDP（ポート 1451）で実装しています。

## 準拠に必須で実装していないもの

IEEE 1451.0-2024 の 1.4（Conformance）は、TIM、NCAP、APP がそれぞれ準拠とみなされる条件を定めています。この実装は、そのうち次のものを満たしていません。したがって、規格に準拠した実装ではありません。

TIM:

- 必須の TEDS: Meta TEDS（1）、User's Transducer Name TEDS（12）、PHY TEDS（13）
- 必須のコマンド
  - CommonCmd fn=3 Write TEDS segment、fn=5 Run self-test（受け付けるが、常にエラー）
  - XdcrIdle fn=3 AddressGroup definition
  - XdcrOperate fn=3 Trigger
  - TIMActive fn=3 / fn=4 Store / Recall operational setup（受け付けるが、常にエラー）
  - TIMActive fn=6 / fn=7 Event Notification / Set transducer event threshold（受け付けるが、何もしない）
  - AnyState fn=4 TIMDeparture、fn=5 TransducerAnnouncement、fn=6 TransducerDeparture（送らない）
- UUID（7 章）: 形式は 7 章の構造に合わせていますが、中身は位置と時刻ではなく MAC アドレスから作っています
- セキュリティ（8 章）: なし（Security TEDS も含む）
- 時刻同期（9 章）: なし（Time Synchronous TEDS も含む）
- 通信: NCAP との通信は Thread 上の UDP で独自に実装していて、IEEE 1451 ファミリの別の規格（IEEE 1451.5 など）で定められた方式ではありません

NCAP:

- セキュリティ（8 章）、時刻同期（9 章）: なし
- ネットワークサービス（10 章）: なし。APP とつながる口がありません
- APP との通信方式（IEEE P1451.1.6 など）: なし

APP: 実装していません。
