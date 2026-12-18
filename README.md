# LOST CONTACT

DirectX 11 の上に自作のエンジンを載せた、3 人称のステルスアクションゲームです。コンセプトは「かくれんぼ」。
見回る警備兵の視界と物音を避け、物陰やロッカーでやり過ごし、麻酔銃で眠らせながら施設の奥を目指す。1 人用。

就職活動の作品として、ソース一式とコミットの履歴を公開しています。

- 就職作品資料（Google サイト）: https://sites.google.com/view/lost-contact
- 言語とライブラリ: C++20 / Direct3D 11 / DirectXTK / Dear ImGui（開発用のエディタ）
- 動作環境: Windows 10 / 11（64 ビット）、キーボードとマウス

## 見てほしい所

| 内容 | 場所 |
| --- | --- |
| 警備兵の AI（ビヘイビアツリー・視界・聴覚・仲間との連携） | `PortfolioGame/Source/Game/Component/EnemyController/` |
| 姿勢の切り替え（立つ・しゃがむ・伏せる）とモーションのつなぎ | `PortfolioGame/Source/Game/Component/CharacterFigure/` |
| カバーアクション | `PortfolioGame/Source/Game/Component/PlayerCover/` |
| 自作エンジン（描画・当たり判定・リソース・エディタ） | `PortfolioGame/Source/Engine/` |
| シェーダー | `PortfolioGame/Shaders/` |
| 技術資料（どのコードがどう実現しているか） | [docs/spec/](docs/spec/README.md) |
| 使っている技術の一覧 | [docs/使用技術一覧.md](docs/使用技術一覧.md) |
| 工夫した所・デバッグ・最適化の読み物 | [docs/企業向け/](docs/README.md#企業向け) |

## ビルドのしかた

必要な物

- Visual Studio 2026（「C++ によるデスクトップ開発」。プラットフォーム ツールセット v145、Windows 10/11 SDK）
- 外部ライブラリは `ThirdParty/` と `PortfolioGame/Source/Library/` に入れてあるので、別に入れる物は無い

手順

1. `PortfolioGame.slnx` を Visual Studio で開く。
2. 構成を `x64` にする（`Debug` / `Release` のどちらでもよい。Win32 ではリンクできない）。
3. **ソリューション全体**をビルドする。素材の変換ツール（`Tools/AssetConverter`）が先にビルドされ、
   ゲームのビルドの後で、モデルと画像をゲームが読む形式へ変換する。ゲームのプロジェクトだけをビルドすると失敗します。
4. 実行する。タイトル画面が出て、GAME START で始まる。

キャラクターの素材（Mixamo）はリポジトリに入れていません。入れなくてもビルドと起動はでき、ステージの中を動けるが、
Player と警備兵の姿が出ず、ロッカーに隠れる操作も働かない。遊ぶ時は下の「キャラクター素材の入れ方」の手順で入れてください。

## 操作

| 操作 | 動き |
| --- | --- |
| マウス | カメラを回す |
| W A S D | 移動 |
| Shift（押している間） | ダッシュ |
| Ctrl（短く押す） | 姿勢を変える（立つ ⇔ しゃがむ） |
| Ctrl（長押し） | 伏せる |
| F | 視点を左右で替える |
| 右クリック（長押し） | 銃を構える |
| 左クリック（構えている間） | 銃を撃つ |
| E | ロッカーの正面で、入る・出る |
| Esc | ポーズ画面 |

起動の引数（主な物）

| 引数 | 動き |
| --- | --- |
| `--mute` | 音を鳴らさない |
| `--display=windowed` | 窓で起動する（`borderless` / `fullscreen` も選べる） |
| `--quality=high` | 描画の質を選ぶ（`high` / `standard` / `low`） |
| `--selftest` | 自己検証を全項目走らせ、結果を `selftest_result.txt` に書いて終わる（Debug ビルドだけ） |

Debug ビルドでは、`F1` でシーンエディタが開きます（物を選んで動かす・値を変える・保存する）。

## キャラクター素材の入れ方

Player と警備兵のモデルとモーションは [Mixamo](https://www.mixamo.com/) の物を使っています。
Mixamo の素材は、元のファイルのまま配る事が認められていないので、このリポジトリには入れていません。
Adobe のアカウント（無料）でログインして、自分で落として置いてください。

1. モデルを落とす。Mixamo の Characters で下の 2 体を選び、Format は「FBX Binary(.fbx)」、Pose は「T-pose」で落とす。

   | 役 | Mixamo のキャラクター | 落としたファイルに付ける名前 |
   | --- | --- | --- |
   | Player | Alien Soldier | `AlienSoldier.fbx` |
   | 警備兵 | Gas Mask | `GasMask.fbx` |

2. 落としたモデルは 100 MB 前後あり、画像が埋め込まれている。道具で画像を分けて軽くする（Python と Pillow が要る）。
   リポジトリの直下で、次のように実行する。

   ```
   python Tools/import_mixamo_character.py <落とした AlienSoldier.fbx> PortfolioGame/Assets/Characters/AlienSoldier --maps diffuse,normal,emissive --orm
   python Tools/import_mixamo_character.py <落とした GasMask.fbx> PortfolioGame/Assets/Characters/GasMask --maps diffuse,normal --orm
   ```

3. モーションを落とす。**キャラクターごとに**そのキャラクターを選んだ状態で落とす（Mixamo は骨の長さに合わせて書き出すので、
   別のキャラクター用の物を使うと体が歪む）。Format は「FBX Binary(.fbx)」、Skin は「Without Skin」。「In Place」には印を付けない。
   落としたファイルを、下の表の名前で置く。変換は要らない。

4. ソリューション全体をビルドし直す（ビルドの後の処理が、置いたファイルをゲームが読む形式へ変換する）。
   Visual Studio が「最新の状態」と見てビルドを飛ばす時は、ソリューションをリビルドする。

モーションの一覧（置き場所は `PortfolioGame/Assets/Characters/` の下）。
ファイルの名前は、Mixamo の名前のままの物と、こちらで付け直した物がある。右の欄には、付け直した事が記録に残っている物だけ元の名前を書いた。
空の欄の物は、同じ名前のモーションを Mixamo で探してください。
読めないモーションがあっても、近いモーションで代わりをするので、全部そろっていなくても動く。

Player（`AlienSoldier/`）

| ファイル | 使う所 | Mixamo での名前（ファイルと違う物） |
| --- | --- | --- |
| `Idle.fbx` | 立って止まる | |
| `Walking.fbx` | 歩く | |
| `Running.fbx` | 走る | |
| `Crouch Idle Unarmed.fbx` | しゃがんで止まる | |
| `Crouch Walking Unarmed.fbx` | しゃがんで歩く | |
| `Stand To Crouch.fbx` | 立つ → しゃがむ | Standing To Crouched |
| `Crouch To Stand.fbx` | しゃがむ → 立つ | Crouched To Standing |
| `Prone Idle.fbx` | 伏せて止まる | |
| `Prone Forward.fbx` | 這って進む | |
| `Crouch To Prone.fbx` | しゃがむ → 伏せる | |
| `Prone To Crouch.fbx` | 伏せる → しゃがむ | Prone To Crouch Transition |
| `Pistol Idle.fbx` | 構えて止まる | |
| `Pistol Kneeling Idle.fbx` | しゃがんで構える | |
| `Pistol Walk.fbx` | 構えて前へ歩く | |
| `Pistol Walk Backward.fbx` | 構えて後ろへ歩く | |
| `Cover Stand Look Left.fbx` / `Cover Stand Look Right.fbx` | 高い壁のカバーで止まる | Cover Idle（立った姿勢で左・右を見る物） |
| `Cover Crouch Look Left.fbx` / `Cover Crouch Look Right.fbx` | 低い物陰のカバーで止まる | Cover Idle（しゃがんだ姿勢で左・右を見る物） |
| `Cover Sneak Left.fbx` / `Cover Sneak Right.fbx` | カバーのまま横へ歩く | Left Cover Sneak / Right Cover Sneak |
| `PlayerDying.fbx` | 倒れる | Dying |

警備兵（`GasMask/`）

| ファイル | 使う所 | Mixamo での名前（ファイルと違う物） |
| --- | --- | --- |
| `Rifle Idle.fbx` | 立って止まる | |
| `Walk With Rifle.fbx` | 歩く（巡回） | |
| `Rifle Run Slow.fbx` | 走る（追跡） | Rifle Run（同じ名前で 2 つあるうち、進むのが遅い方） |
| `Idle Crouching.fbx` | 物陰でしゃがむ | |
| `Rifle Aiming Idle.fbx` | 構える | |
| `Firing Rifle.fbx` | 撃つ | |
| `Slim Shooter Pack/reloading.fbx` | 弾倉を替える | Slim Shooter Pack の reloading |
| `Rifle Turn Left 90.fbx` / `Rifle Turn Right 90.fbx` | その場で 90° 回る | Turn 90 Left / Turn 90 Right |
| `EnemySleep.fbx` | 麻酔で眠って倒れる | 記録なし（膝から崩れてうつ伏せに倒れるモーション） |

## フォルダーの構成

```
PortfolioGame.slnx          ソリューション（ゲームと変換ツールの 2 プロジェクト）
PortfolioGame/
  Source/Engine/            自作エンジン（描画・当たり判定・リソース・入力・音・エディタ）
  Source/Game/              ゲームの実装（Player・警備兵・ステージ・UI・自己検証）
  Source/Library/           外部ライブラリ（Dear ImGui・ImGuizmo）
  Shaders/                  シェーダー（HLSL。実行時にコンパイルする）
  Assets/                   素材（ステージ・音・画像・マップ・調整値）
Tools/
  AssetConverter/           モデルと画像を、ゲームが読む形式へ変換するツール（ビルドの時に走る）
  *.py                      素材を取り込む時に使ったスクリプト
ThirdParty/                 外部ライブラリ（Assimp・DirectXTK・DirectXTex・nlohmann/json）
ThirdPartyLicenses/         外部ライブラリのライセンスの文
docs/                       資料（技術資料・使用技術一覧・企業向けの読み物・記録）
就職作品企画書.pptx          企画書（ゲームの仕様の正本。ファイル名は仮題だった時の名残）
AGENTS.md                   開発の決まり
```

ソースの説明書（クラス・関数ごとの HTML）は、リポジトリの直下で `doxygen Doxyfile` を実行すると `docs/doxygen/html/` に作られます。

## ライセンスと素材

- 自作の部分（ソース・シェーダー・資料・自作の素材）の扱いは [LICENSE.md](LICENSE.md) のとおり。
- 外部の素材とライブラリの出どころ・ライセンスは [CREDITS.md](CREDITS.md) にまとめてある。
