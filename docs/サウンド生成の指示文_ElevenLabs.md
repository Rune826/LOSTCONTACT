# サウンド生成の指示文（ElevenLabs）

2026-12-08 に、利用者の依頼でまとめたもの。
ElevenLabs で SE（Sound Effects）と BGM（Eleven Music）を作る時に、そのまま貼れる指示文を集めてある。

- 指示文は英語のほうが狙いどおりの音が出やすいので、英語で書いた。
- 秒数は目安。数値の正本ではない。
- 企画書（26・43 枚目）では、初版で鳴らす音は**足音・銃声・弾倉の音・撃たれた音**だけで、**BGM とそれ以外の効果音は対象外**になっている。
  2 章の音を入れる時は、`AGENTS.md` のとおり**企画書を先に直してから**作る。
- ElevenLabs の料金・規約は変わりやすい。配布版に入れる前に、作った音を作品に入れて配ってよいかを確かめる。

## 作る時のコツ

- **1 回ぶんの音を頼む。** ゲームは足音や銃声を 1 回ずつ鳴らすので、「single」「one shot only」と書いて、何歩・何発も続く音にしない。
- **長さは自分で決める。** 自動に任せると長くなりがちなので、下の秒数を目安に指定する。
- **余韻を残さない。** 屋内の響きは短めにする。長い反響が入っていると、連射した時に音が濁る。
- **何回か作って選ぶ。** 足音は、良い物を 3〜4 種類残しておくと後で使い回せる。
- **形式。** WAV で落とせるなら WAV にする。MP3 なら、今と同じように `PortfolioGame/AssetSources/Sounds/` へ置いて変換する。
- **音量をそろえる。** 入れ替えた後は、今の音と音量がそろうかを、ゲームの中で鳴らして確かめる。

## 1. 企画書の範囲内（今ある音の作り直し）

今の `PortfolioGame/Assets/Sounds/` の物と対応させてある。

### 足音・歩き（0.5 秒）— `Footstep.wav`

```
Single footstep, tactical combat boot on a concrete floor, indoor, close-mic, dry, very short tail, one step only
```

### 足音・走り（0.5 秒）— `Footstep.wav`

```
Single heavy running footstep, combat boot striking a concrete floor, quick impact with slight gear rattle, indoor, dry, one step only
```

足音を数種類から選んで鳴らすには、コードの変更も要る。

### 警備兵の銃声（0.6 秒）— `ShotSubMachineGun.wav`

4 発の連射はゲーム側で 1 発ずつ鳴らしている。

```
Single gunshot from a 9mm submachine gun in an indoor concrete room, sharp crack with a short punchy tail, one shot only, no echo trail
```

### 麻酔銃の発射音（0.4 秒）— `SleepGun.wav`

```
Quiet tranquilizer dart gun firing, soft pneumatic puff with a small mechanical click, suppressed, no bang, one shot only
```

### 弾倉を外す音（0.6 秒）— `RemoveSubMachineGun.wav`

```
Removing a magazine from a submachine gun, metallic button click followed by the magazine sliding out, close-mic, dry
```

### 弾倉を入れる音（0.6 秒）— `SetSubMachineGun.wav`

```
Inserting a magazine into a submachine gun, metal sliding in and locking with a firm click and slap, close-mic, dry
```

### 撃たれた音（0.4 秒）— `Hit.wav`

```
Bullet impact hitting a person wearing tactical gear, dull heavy thud with a short crunch of fabric and plastic, close, punchy low end, no gore
```

## 2. 入れるなら企画書の更新が先

### 警備兵が気づいた瞬間（1 秒）

```
Short tense alert sting for a stealth game, a single sharp synth stab layered with a deep low hit, quick decay
```

### 麻酔弾が当たる音（0.3 秒）

```
Small dart hitting a person's clothing, soft quick thwip and muted tap, close, subtle
```

### 警備兵が倒れる音（1.5 秒）

```
Unconscious soldier in tactical gear collapsing onto a concrete floor, knees hitting first then the body falling forward, gear and equipment rattle, indoor
```

### 施設の環境音（20〜30 秒、ループの設定をオン）

```
Ambience of an empty underground facility at night, low ventilation hum, distant machinery drone, occasional faint metallic creak, steady, seamless loop
```

### メニューの選択音（0.2 秒）

```
Minimal UI cursor move sound, soft short digital tick, clean, military interface style
```

### メニューの決定音（0.2 秒）

```
Minimal UI confirm sound, short clean digital beep with a subtle low click, military interface style
```

### BGM・ふだん（Eleven Music）

```
Instrumental stealth game background music, dark ambient, low pulsing synth bass, sparse muted percussion, slow 80 BPM, tense but quiet, no big melody, steady loopable structure
```

### BGM・警戒中（Eleven Music）

```
Instrumental stealth game alert music, tense and restless, ticking hi-hat, low string ostinato, synth pulses, 100 BPM, rising suspense, loopable
```

### BGM・撃ち合い中（Eleven Music）

```
Instrumental action music for a tactical shooter, driving electronic drums, distorted low synth bass, aggressive staccato strings, 130 BPM, intense, loopable
```

### クリアの時（3〜5 秒）

```
Short mission complete jingle, instrumental, calm synth chords resolving upward, sense of relief, cinematic, ends cleanly
```

### ゲームオーバーの時（3〜5 秒）

```
Short mission failed sting, instrumental, low dark synth swell and a heavy final hit, ends cleanly
```
