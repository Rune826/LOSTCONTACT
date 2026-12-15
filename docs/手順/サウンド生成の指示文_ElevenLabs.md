# サウンド生成の指示文（ElevenLabs）

2026-12-08 に、利用者の依頼でまとめたもの。2026-12-11 に、実際に作って取り込んだ結果（下の「取り込んだ音」）と、作り直した指示文を足した。
ElevenLabs で SE（Sound Effects）と BGM（Eleven Music）を作る時に、そのまま貼れる指示文を集めてある。

- 指示文は英語のほうが狙いどおりの音が出やすいので、英語で書いた。
- 秒数は目安。数値の正本ではない。
- 企画書（26・43 枚目）では、初版で鳴らす音は**足音・銃声・弾倉の音・撃たれた音・警備兵が倒れる音・環境音・メニューの選択音・設定の値を切り替える音**（倒れる音・環境音・メニューの音は 2026-12-11 の `e78eabf` で足した。決める時の音は、同じ日の `bc59e17` で選択音と同じ音にした）。
  **BGM とそれ以外の効果音は対象外**のままなので、2 章のうち取り込んでいない音を入れる時は、`AGENTS.md` のとおり**企画書を先に直してから**作る。
- ElevenLabs の料金・規約は変わりやすい。配布版に入れる前に、作った音を作品に入れて配ってよいかを確かめる。

## 作る時のコツ

- **1 回ぶんの音を頼む。** ゲームは足音や銃声を 1 回ずつ鳴らすので、「single」「one shot only」と書いて、何歩・何発も続く音にしない。
- **長さは自分で決める。** 自動に任せると長くなりがちなので、下の秒数を目安に指定する。
- **余韻を残さない。** 屋内の響きは短めにする。長い反響が入っていると、連射した時に音が濁る。
- **何回か作って選ぶ。** 足音は、良い物を 3〜4 種類残しておくと後で使い回せる。
- **形式。** 無料プランでも WAV（48 kHz・ステレオ・16 bit）で落とせるので、WAV にする。下の「保存する名前」で `PortfolioGame/AssetSources/Sounds/`（コミットしない）へ置き、
  `python Tools/import_sounds.py` でゲームが読む形へ直す。新しい名前の音を足す時は、スクリプトの表（`RECIPES`）にも足す。
- **音量をそろえる。** 入れ替えた後は、今の音と音量がそろうかを、ゲームの中で鳴らして確かめる。

## 取り込んだ音（2026-12-11）

| 音 | 保存する名前（`AssetSources/Sounds/`） | ゲームの中の名前（`Assets/Sounds/`） | 状況 |
| --- | --- | --- | --- |
| 足音・歩き / 走り（最初の音） | `Footstep_Walk_1.wav` / `Footstep_Run_1.wav` | `Footstep_Walk.wav` / `Footstep_Run.wav` | 取り込み済み。2026-12-15 に、下の主人公と警備兵の足音へ替えた |
| 主人公の足音・歩き / 走り（裸足・厚い金属の床） | `Footstep_Player_Walk_1.wav` / `Footstep_Player_Run_1.wav` | `Footstep_Player_Walk_1`〜`_5.wav` / `Footstep_Player_Run_1`〜`_4.wav` | 取り込み済み（2026-12-15。10 秒ほど続けて歩いた音から、1 歩ずつ切り出した） |
| 警備兵の足音・歩き / 走り（革靴・厚い金属の床） | `Footstep_Enemy_Walk_1.wav` / `Footstep_Enemy_Run_1.wav` | `Footstep_Enemy_Walk_1`〜`_5.wav` / `Footstep_Enemy_Run_1`〜`_5.wav` | 取り込み済み（2026-12-15。同じく切り出した） |
| 警備兵の銃声 | `ShotSubMachineGun.wav` | 同じ | 取り込み済み |
| 麻酔銃の発射音 | `SleepGun.wav` | 同じ | 取り込み済み（2026-12-15 に、下の「作り直し」の指示文で作り直した。前の音は `SleepGun_Old.wav` として残してある） |
| 弾倉を外す音 / 入れる音 | `RemoveSubMachineGun.wav` / `SetSubMachineGun.wav` | 同じ | 取り込み済み |
| 撃たれた音 | `Hit.wav` | 同じ | 取り込み済み |
| 警備兵が倒れる音 | `EnemyCollapse.wav` | 同じ | 取り込み済み |
| 施設の環境音 | `Ambience_Facility.wav` | 同じ | 取り込み済み（ループの設定で作った 20 秒） |
| メニューの選択音 / 決定音 | `UI_Move.wav` / `UI_Confirm.wav` | 同じ | 取り込み済み（どちらも、下の低めの指示文で作り直した物。2026-12-11 に、作った 2 つを入れ替えて使うことにした。選択音は決定音の指示文で作った 140 Hz の音、決定音は選択音の指示文で作った 240 Hz の音。その後、決める時も選択音を鳴らすことにしたので、決定音（`UI_Confirm.wav`）は今は使っていない。ファイルは残してある） |
| 設定の値を切り替える音 | `UI_Change.wav`（最初に作った選択音を写した物） | 同じ | 取り込み済み（下の選択音の「最初の案」で作った高いクリック） |
| 警備兵が気づいた瞬間・麻酔弾が当たる音 | `EnemyAlert.wav` / `DartHit.wav` | — | 作っていない（納得のいく音が出なかった。入れるなら企画書が先） |
| BGM・クリア / ゲームオーバーの音 | `BGM_Normal.wav` など / `Jingle_Clear.wav` / `Jingle_GameOver.wav` | — | 作っていない（入れるなら企画書が先） |

取り込む時の直し方（無音を切る・大きさをそろえる）は `docs/spec/01_プロジェクト概要.md` の「効果音」。

## 1. 企画書の範囲内（今ある音の作り直し）

見出しの名前は、ElevenLabs から落として保存する名前。

### 足音・歩き（0.5〜0.6 秒）— `Footstep_Walk_1.wav`

```
Single footstep, tactical combat boot on a concrete floor, indoor, close-mic, dry, very short tail, one step only
```

### 足音・走り（0.5〜0.6 秒）— `Footstep_Run_1.wav`

```
Single heavy running footstep, combat boot striking a concrete floor, quick impact with slight gear rattle, indoor, dry, one step only
```

2026-12-15 に、下の主人公と警備兵の足音へ替えた。

### 主人公の足音（裸足・厚い金属の床）— `Footstep_Player_Walk_1.wav` / `Footstep_Player_Run_1.wav`

靴を履いていない主人公の、柔らかく鈍い足音。肌のぺちゃっとした音が出ないよう、打ち消す言葉を入れる。
1 歩ぶんの音は軽くなりがちなので、長さを 10 秒にして続けて歩く音を作り、取り込む時に 1 歩ずつ切り出した。

```
Single soft padded footstep on solid thick steel floor, dry muffled low thump with a very faint metallic resonance, quiet and careful, no slap, no wet sound, no shoes, no rattle, close-mic, dry, no reverb, no music, under 0.5 seconds
```

```
Single fast soft padded footfall on solid thick steel floor, dry muffled heavier thump with a short low metallic resonance, no slap, no wet sound, no shoes, no rattle, close-mic, dry, no reverb, no music, under 0.4 seconds
```

まだぺちゃっと聞こえる時は、`soft padded` を `soft rubbery padded` に替える。

### 警備兵の足音（革靴・厚い金属の床）— `Footstep_Enemy_Walk_1.wav` / `Footstep_Enemy_Run_1.wav`

網目の床のカタカタではなく、厚い鉄板の重く詰まった音。これも 10 秒で作って切り出した。

```
Single footstep of a leather boot on solid thick steel floor, dense heavy heel thud with a short low metallic resonance, no rattle, no grating, steady walking pace, close-mic, dry, no reverb, no music, under 0.5 seconds
```

```
Single running footstep of a leather boot on solid thick steel floor, hard heavy impact with a slightly brighter short metallic resonance, no rattle, close-mic, dry, no reverb, no music, under 0.4 seconds
```

かかとの音が強すぎる時は `leather boot` を `rubber-soled boot` に、床の下が空洞のように鈍く響かせたい時は `solid` の後ろに `slightly hollow` を足す。
切り出しに使う歩（前に別の音がかぶっていない歩）の時刻は、`Tools/import_sounds.py` の表に書いてある。作り直したら、選び直す。

### 警備兵の銃声（0.6 秒）— `ShotSubMachineGun.wav`

4 発の連射はゲーム側で 1 発ずつ鳴らしている。

「submachine gun」と書くと連射の音になりやすい。その時の作り直し案（1 秒。後ろの余韻は取り込む時に切る）:

```
One isolated gunshot, 9mm pistol-caliber weapon fired indoors, loud punchy crack with a short concrete room reflection, close perspective, single shot, no follow-up shots
```

最初の案:

```
Single gunshot from a 9mm submachine gun in an indoor concrete room, sharp crack with a short punchy tail, one shot only, no echo trail
```

### 麻酔銃の発射音（0.4 秒）— `SleepGun.wav`

```
Quiet tranquilizer dart gun firing, soft pneumatic puff with a small mechanical click, suppressed, no bang, one shot only
```

この指示文で作った音は、聞こえる所が 0.04 秒ほどの「プッ」だけで、ゲームの中で聞き逃しやすかった。2026-12-15 に、長さを 1 秒にして、下のどちらかで作り直した。

作り直し・案A（空気の「プシュッ」と金属の動き）:

```
Suppressed tranquilizer dart pistol firing, sharp compressed-air pfft followed by a crisp metallic slide click and short mechanical rattle, close-mic, dry, no reverb, no bang, no explosion, no music, one shot only
```

作り直し・案B（少し重く、銃らしく）:

```
Silenced pistol shot with a heavy suppressor, muffled thump and hiss of gas, followed by a quick metallic bolt cycling click, close-mic, dry, no reverb, no loud bang, no music, one shot only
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

## 2. 企画書の範囲の外だった音

倒れる音・環境音・メニューの選択音と決定音は、2026-12-11 に企画書へ入れて取り込んだ。ほかは、入れるなら企画書の更新が先。

思った音にならない時は、指示文を自動で書き足す機能（杖の印）を切り、指示への忠実さを 70% くらいに下げると良い。

### 警備兵が気づいた瞬間（1 秒）— `EnemyAlert.wav`（作っていない）

「synth」だと曲の一部のようになりやすい。効果音として言い直した作り直し案:

```
Sudden danger alert sound effect, a sharp high-pitched metallic ring layered with a deep impact boom, quick and startling, stealth game enemy spotted cue
```

最初の案:

```
Short tense alert sting for a stealth game, a single sharp synth stab layered with a deep low hit, quick decay
```

### 麻酔弾が当たる音（0.3〜0.5 秒）— `DartHit.wav`（作っていない）

小さすぎる音は聞こえにくくなりやすい。音の中身をはっきり書いた作り直し案:

```
Close-up foley of a small needle dart striking a padded jacket, a crisp short thwack followed by a tiny fabric rustle, clear and audible
```

最初の案:

```
Small dart hitting a person's clothing, soft quick thwip and muted tap, close, subtle
```

### 警備兵が倒れる音（1.5 秒）— `EnemyCollapse.wav`（取り込み済み）

```
Unconscious soldier in tactical gear collapsing onto a concrete floor, knees hitting first then the body falling forward, gear and equipment rattle, indoor
```

### 施設の環境音（20〜30 秒、ループの設定をオン）— `Ambience_Facility.wav`（取り込み済み）

```
Ambience of an empty underground facility at night, low ventilation hum, distant machinery drone, occasional faint metallic creak, steady, seamless loop
```

### メニューの選択音（0.5 秒）— `UI_Move.wav`（取り込み済み）

※ 下の作り直し案で作った音は、`UI_Confirm.wav` として書き出している（`Tools/import_sounds.py` で入れ替えて書き出す）。決める時も選択音を鳴らすことにしたので、今は使っていない。

最初の案で作った音は、9 kHz くらいの高いクリック（0.08 秒）で、低い決定音（下）と音色が合わなかった。
決定音（140 Hz くらいの丸い音と、その倍の 280 Hz。0.3 秒くらいで消える）に合わせて、同じ音色で短く・小さくした作り直し案（2026-12-11 に、これで作った 240 Hz くらいの音を取り込んだ）:

```
Game menu cursor move sound, a single very short soft low-mid digital blip, warm and rounded, muted, quieter and shorter than a confirm sound, not high-pitched, no click, military interface
```

決定音と並べて聞き分けにくい時は、「low-mid」を「mid」にして、少しだけ高くする。0.5 秒より短くは作れないので、後ろの無音は取り込む時に切る。

最初の案:

```
Minimal UI cursor move sound, soft short digital tick, clean, military interface style
```

### メニューの決定音（0.5 秒）— `UI_Confirm.wav`（取り込み済み）

※ 下の案で作った音は、今は選択音（`UI_Move.wav`）に使っている。

最初の案は音が高すぎた（「ascending」「bright」「crisp」は音を高くする）。低く落ち着いた音にした案（これで作った今の音は、140 Hz くらい）:

1 音で、落ち着いた決定音:

```
Game menu confirm sound, a single soft low-mid digital tone with a gentle click at the start, warm and rounded, not high-pitched, short, military interface
```

2 音で、決まった感じを出す:

```
Game menu confirm sound, two quick low-mid digital tones at the same pitch, soft and solid, muted, not high-pitched, short, military interface
```

まだ高く感じたら、「low-mid」を「low」に変える。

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
