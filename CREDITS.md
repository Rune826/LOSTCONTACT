# クレジット

このリポジトリに入っている外部のライブラリ・素材と、作者が作った素材の一覧です。
作者が作った部分の扱いは [LICENSE.md](LICENSE.md) を見てください。

## 外部のライブラリ

| ライブラリ | 版 | 使う所 | 置き場所 | ライセンス | ライセンスの文 |
| --- | --- | --- | --- | --- | --- |
| [DirectX Tool Kit for DirectX 11](https://github.com/microsoft/DirectXTK) | — | 数学（SimpleMath）・画像の読み込み・入力・音 | `ThirdParty/directxtk/` | MIT | [ThirdPartyLicenses/DirectXTK.txt](ThirdPartyLicenses/DirectXTK.txt) |
| [DirectXTex](https://github.com/microsoft/DirectXTex) | 内部の版番号 211 | 変換ツールでの画像の圧縮（BC7・BC5） | `ThirdParty/DirectXTex/` | MIT | [ThirdParty/DirectXTex/LICENSE](ThirdParty/DirectXTex/LICENSE) |
| [Open Asset Import Library (Assimp)](https://github.com/assimp/assimp) | 5.2.5 | 変換ツールでの FBX・OBJ の読み込み（ゲーム本体は使わない） | `ThirdParty/assimp/5.2.5/` | BSD 3-Clause | [ThirdPartyLicenses/Assimp.txt](ThirdPartyLicenses/Assimp.txt) |
| [JSON for Modern C++ (nlohmann/json)](https://github.com/nlohmann/json) | 3.12.0 | マップ・調整値・設定の読み書き | `ThirdParty/nlohmann/3.12.0/` | MIT | [ThirdParty/nlohmann/3.12.0/LICENSE.MIT](ThirdParty/nlohmann/3.12.0/LICENSE.MIT) |
| [Dear ImGui](https://github.com/ocornut/imgui) | 1.91.0（docking） | 開発用のエディタとデバッグ表示 | `PortfolioGame/Source/Library/Imgui/` | MIT | [ThirdPartyLicenses/DearImGui.txt](ThirdPartyLicenses/DearImGui.txt) |
| [ImGuizmo](https://github.com/CedricGuillemet/ImGuizmo) | 1.91.3 WIP | エディタで物を動かすギズモ | `PortfolioGame/Source/Library/ImGuizmo/` | MIT | [PortfolioGame/Source/Library/ImGuizmo/LICENSE](PortfolioGame/Source/Library/ImGuizmo/LICENSE) |

## 外部の素材（リポジトリに入っている物）

| 素材 | 作者 | 使う所 | 置き場所 | ライセンス |
| --- | --- | --- | --- | --- |
| [Modular Sci-Fi MegaKit](https://quaternius.com)（無料版） | Quaternius | ステージの壁・床・柱・箱 | `PortfolioGame/Assets/Stage/SciFiKit/` | CC0 1.0（同じフォルダーの `License.txt`） |
| [Ultimate Gun Pack](https://quaternius.itch.io/50-lowpoly-guns) | Quaternius | 麻酔銃と警備兵のライフル（部品を組み合わせて取り込んだ物） | `PortfolioGame/Assets/Weapons/` | CC0 1.0（同じフォルダーの `License.txt`） |

## 外部の素材（リポジトリに入っていない物）

| 素材 | 使う所 | 入っていない理由 |
| --- | --- | --- |
| [Mixamo](https://www.mixamo.com/)（Adobe）のキャラクター「Alien Soldier」「Gas Mask」と、そのモーション | Player と警備兵の姿と動き | 元のファイルのまま配る事が認められていないため。入れ方は [README.md](README.md#キャラクター素材の入れ方) |

## 作者が作った素材

| 素材 | 置き場所 | 作り方 |
| --- | --- | --- |
| 効果音・環境音 | `PortfolioGame/Assets/Sounds/` | [ElevenLabs](https://elevenlabs.io/) で生成した音を、`Tools/import_sounds.py` で切り出し・音量調整した物 |
| タイトル・メニュー・結果画面の絵 | `PortfolioGame/Assets/Texture/Title/` | `Tools/TitleArt/title_art.html` で組んだ絵を PNG に書き出した物。文字には Google Fonts の字体（Black Ops One・Big Shoulders Stencil Display・Barlow Condensed・Share Tech Mono・Zen Kaku Gothic New。いずれも SIL Open Font License）を使っている |
| 血しぶきの画像 | `PortfolioGame/Assets/Texture/blood.png` | 画像生成 AI で作った物 |
| マップ・調整値・エフェクトの定義・粒子の画像・箱のモデル | `PortfolioGame/Assets/Maps/`・`Prefabs/`・`Effects/`・`Models/` | 自作 |
