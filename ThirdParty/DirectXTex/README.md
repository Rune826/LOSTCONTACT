# DirectXTex（may2026）

Microsoft の画像ライブラリ。変換ツール（`Tools/AssetConverter`）だけが使う（ゲーム本体には入らない）。
PNG を、縮小画像（ミップマップ）付きの圧縮画像（DDS。BC7・BC5）へ変換するために置いた。ライセンスは MIT（`LICENSE`）。

- 出どころ: https://github.com/microsoft/DirectXTex のタグ `may2026`（コミット `4feb3e11a020f35b796fc769a74216a555d4f5ef`）
- 置いた物: `DirectXTex/` の `.cpp`・`.h`・`.inl`、`DirectXTex/Shaders/` の `.hlsl` と `CompileShaders.cmd`。プロジェクトファイル（`.vcxproj`）は置いていない
  （変換ツールのプロジェクトが、必要な `.cpp` を直接コンパイルする）。
- `DirectXTex/Shaders/Compiled/*.inc`: GPU で BC7 に圧縮するシェーダーを、元のリポジトリには入っていないので、
  Windows SDK 10.0.26100.0 の `fxc.exe` でコンパイルした物（`CompileShaders.cmd` と同じ引数。デバッグ情報の `.pdb` は出していない）。
  シェーダーを作り直す時は、`Shaders` のフォルダで `CompileShaders.cmd` を実行する。
- 書き換えた所: 無い。
