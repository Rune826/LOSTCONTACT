# 06. Component（Engine 側）

対象コミット: `ca191d9`（`CameraController` の露出と、`LocalLight` の色をリニアへ直す記述は `ea929dd`、2026-11-17。一覧の `LooseEffectLayer` の行と、`EffectEmitter` の節の持ち主の居ない粒子は `e0b6b62`、2026-11-24。`Animator` の節で挙げるレイヤーの使い道（上半身の構え・構えて歩く 2 本目）は `65e0aee`、2026-11-24）

`Source/Engine/Component` のうち、Collider 系は → [07 衝突判定](07_衝突判定.md)。
Game 側の Component は → [09 ゲーム実装](09_ゲーム実装.md)。

基底クラスとライフサイクルの契約は → [04 Component](04_エンジン基盤.md#componentsourceenginecomponentcomponenth--56-行)。

## 一覧

| Component | 行数（h / cpp） | 役割 | 描画パス |
| --- | --- | --- | --- |
| `Transform` | 58 / 155 | 位置・回転・スケールと合成行列 | − |
| `ModelRenderer` | 127 / 362 | 共有モデルの描画、透明度・演出パラメータ・シェーダー差し替え | 不透明度で自動切替 |
| `TextureRenderer` | 52 / 111 | 共有テクスチャの提供（自身は描かない） | − |
| `SkinnedModelRenderer` | 74 / 149 | 骨で動かすモデルの描画。姿勢は `Animator` から受け取る | 不透明度で自動切替 |
| `Animator` | 225 / 716 | アニメーションクリップの再生・切り替え（慣性補間）・レイヤーの重ね合わせ、腕を曲げて手を届かせる（2 ボーン IK） | −（`LateUpdate` で姿勢を作る） |
| `DebugRenderer` | 60 / 433 | Collider のワイヤーフレーム可視化 | `Opaque` |
| `EffectEmitter` | 54 / 162 | JSON定義のCPU粒子EmitterをManagerへ登録・再生 | `Transparent` |
| `LooseEffectLayer` | 16 / 12 | 持ち主の居ない粒子（`EffectManager::SpawnBurst` / `SpawnStreak` で出した火花・弾の筋）を描くだけ（`EffectManager::DrawLoose`）。Scene が 1 つ置く（名前と種類を付けないので、保存もヒエラルキーへの表示もしない）。`e0b6b62` | `Transparent` |
| `CameraController` | 85 / 212 | View / Projection 行列の生成と転送 | `Opaque`（行列転送のみ） |
| `LocalLight` | 77 / 187 | 場所ごとの明かり（点光源・スポットライト）。位置は `Transform`、値は `Reflect` | − |
| `ReflectionProbe` | 57 / 112 | 反射のプローブ（IBL）。位置から周りを撮り、箱の中の物の環境光と映り込みに使う | − |
| `DirectionalLight` | 38 / 83 | `Renderer` の平行光源を、インスペクターと保存データから調整する（→ [13](13_シーンエディタと保存データ.md#directionallightsourceenginecomponentdirectionallight--33--78-行)） | − |

`Transform` / `ModelRenderer` / `CameraController` / `DirectionalLight` と Collider 3 種は、`GetTypeName` と `Reflect` を持ち、
シーンエディタのインスペクターと保存データ（JSON）に出る（→ [13 Reflect](13_シーンエディタと保存データ.md)）。
`Transform` の位置・回転・拡大率は 1 体ごとの置き方、`ModelRenderer` の透明度・色の置き換えと `CameraController` の画角・描画距離は種類ごとの調整値。
Collider は表示だけ（大きさは `Transform` の拡大率で変える）。行数は対象コミット時点のもの。

---

## Transform（`Component/Transform/` — 58 / 155 行）

- **役割**: 位置・回転（Quaternion）・スケールと、それらを合成した変換行列を保持する。
  各 Setter で行列を即時再計算するため `GetMatrix()` は追加計算を行わない。
- **公開 API**
  - `Transform() noexcept = default` / `explicit Transform(const Vector3& position) noexcept` /
    `Transform(const Vector3&, const Quaternion&, const Vector3&) noexcept`
  - `SetPosition(const Vector3&)` / `SetPosition(float, float, float)` / `const Vector3& GetPosition() const`
  - `SetRotation(const Quaternion&)` / `const Quaternion& GetRotation() const`
  - `SetEulerAngles(const Vector3&)` / `SetEulerAngles(float, float, float)` / `Vector3 GetEulerAngles() const`
  - `SetScale(const Vector3&)` / `SetScale(float, float, float)` / `SetScale(float uniformScale)` /
    `const Vector3& GetScale() const`（各軸 0.001 未満は 0.001 に、有限でない値は 1 にする。0 だと行列を分解できない）
  - `bool SetMatrix(const Matrix4x4&)` / `const Matrix4x4& GetMatrix() const`
  - `void Reset()`
- **依存**: `Component.h` / `Utility/CommonTypes.h`、cpp で `<algorithm> <cmath>`
- **被参照**: `Collider`（`GetTransform()`）、`ModelRenderer`、`CameraController`、
  `CollisionSolver`（押し戻し）、各 Collider の `SyncBounds`、`GameScene`、Game 側 Component 多数
- **設計意図 / 注意点**
  - **親子階層はない。dirty flag もない。** 全 Setter が末尾で `RebuildMatrix()` を呼ぶ
    **即時再計算方式**（`Transform.cpp:42, 61, 71, 102`）。
    理由はコードのコメントどおり「個別値とキャッシュ行列が食い違わないよう」（`Transform.cpp:40`）。
  - **行列の合成順**（`Transform.cpp:146-152`）

    ```cpp
    m_matrix = Matrix4x4::CreateScale(m_scale)
             * Matrix4x4::CreateFromQuaternion(m_rotation)
             * Matrix4x4::CreateTranslation(m_position);
    ```

    行ベクトル規約（DirectXTK SimpleMath）なので、頂点には Scale → Rotation → Translation の順に適用される。
  - `RotationEpsilon = 1.0e-8f`（`Transform.cpp:10`）。長さがほぼ 0 の Quaternion は `Identity` へ差し替える。
  - `SetEulerAngles` は `Quaternion::CreateFromYawPitchRoll(y, x, z)`（`Transform.cpp:67-70`）。**引数順に注意。**
  - `GetEulerAngles()` は手書きの逆変換で **`Vector3(pitch, yaw, roll)`**（= x, y, z）を返す。
    `asin` の入力は `std::clamp(-1, 1)` している（`Transform.cpp:79-97`）。
  - `SetMatrix` は `Matrix::Decompose` を使うが、DirectXTK の `Decompose` が非 const なので
    **行列を複製してから**分解する（`Transform.cpp:122`）。失敗時は何も変更せず `false` を返し、
    部分適用を防ぐ（`Transform.cpp:125-127`）。
  - `noexcept` を全面的に付けている。

---

## ModelRenderer（`Component/ModelRenderer/` — 127 / 405 行）

- **役割**: 共有 `ModelResource` を、所有 `GameObject` の Transform に合わせて描画する。
  既定では Engine 内蔵の標準シェーダー（平行光源付きの `ModelLit`）を使い、透明度や演出パラメータなど**個体固有の状態だけ**を持つ。
- **公開 API**
  - `ModelRenderer() = delete`（モデル指定なしでは作れない）
  - `explicit ModelRenderer(std::filesystem::path)` /
    `explicit ModelRenderer(std::shared_ptr<Resource::ModelResource>) noexcept`
  - `Init()` / `Draw()` / `Uninit()` override
  - **`RenderPass GetRenderPass() const noexcept override`** → `m_opacity < 1.0f ? Transparent : Opaque`
    （`ModelRenderer.h:33-37`）
  - モデル: `bool SetModel(const std::filesystem::path&)` /
    `bool SetModel(std::shared_ptr<ModelResource>)` / `GetModel()` / `GetModelFilePath()`
  - 回転補正: `SetRotationOffset(const Quaternion&)` / `GetRotationOffset()` /
    `SetRotationOffsetEuler(const Vector3&)` / `GetRotationOffsetEuler()`
  - 見た目用の追加行列: `SetPoseOffset(const Matrix4x4&)` / `GetPoseOffset()` / `ClearPoseOffset()`
    （`ModelRenderer.h:56-66`、既定は `Matrix4x4::Identity`）
  - 透明度: `SetOpacity(float)`（0〜1 にクランプ、非有限は無視）/ `GetOpacity()`
  - 拡散色の置き換え: `SetDiffuseColorOverride(const Color&)` / `ClearDiffuseColorOverride()` /
    `HasDiffuseColorOverride()` / `GetDiffuseColorOverride()`（`ModelRenderer.h:75`）。
    設定中は全メッシュの `MaterialData::Diffuse` の RGB だけを指定色に置き換える（`ModelRenderer.cpp:111`）。
    α は元のマテリアルと透明度に従う。共有 `ModelResource` は書き換えないので、同じモデルを個体ごとに色分けできる。
    `Uninit()` で解除される
  - 金属・粗さの置き換え: `SetSurfaceOverride(metallic, roughness)` / `ClearSurfaceOverride()` / `HasSurfaceOverride()`。
    設定中は全メッシュの `MaterialData::Surface` の x（金属）・y（粗さ）を 0〜1 に収めて置き換える。調整値は `hasSurfaceOverride`（金属・粗さを置き換える）/
    `metallic` / `roughness`（種類ごと）。材質の情報を持たない立方体（隠れ場所・目標地点）に使う。`Uninit()` で解除される
  - 演出: `SetEffectParameters(const Vector4&)` / `GetEffectParameters()` /
    `SetEffectHeightBounds(const Vector2&)` / `GetEffectHeightBounds()` / `ClearEffectParameters()`
  - シェーダー差し替え: `bool SetShaderOverride(std::shared_ptr<ShaderResource>)` /
    `bool ClearShaderOverride()` / `GetShaderOverride()` / `GetActiveShader()` / `IsUsingDefaultShader()`
  - 状態: `bool IsReady()` / `const std::string& GetLastError()`
- **依存（cpp）**: `TextureRenderer.h` / `Transform.h` / `GameObject.h` / `ModelManager.h` /
  `ShaderManager.h` / `Renderer.h` / `MaterialResource.h` / `ModelResource.h` / `ShaderResource.h` / `Debug.h`
- **被参照**: `BoxCollider` / `CapsuleCollider`（境界の自動フィット）、`GameScene`
- **内蔵シェーダー**: キー `"__engine_builtin_model_lit"`、パス `"Shaders/Builtin/ModelLit.hlsl"`
  （`ModelRenderer.cpp:22-23`）。入力レイアウトは `ModelResource::GetInputLayout()`。

### `Draw()` の手順（`ModelRenderer.cpp:63-122`）

1. ワールド行列を作る（`ModelRenderer.cpp:79-82`）

   ```cpp
   worldMatrix = Matrix4x4::CreateFromQuaternion(m_rotationOffset) * m_poseOffset * m_transform->GetMatrix();
   ```

   **モデル補正回転 → 見た目用の追加行列 → Transform** の順に掛ける。
   FBX の向きが違うモデルを Transform の回転とは独立に直せる。
   `m_poseOffset` は補正回転で向きをそろえた後の GameObject ローカル空間（+Z = 前）で掛かるため、
   前傾・旋回傾き・伸縮・上下の揺れをモデルの元の向きを気にせず書ける。
   Transform・Collider・カメラには影響せず、`Uninit()` で Identity に戻る。
   人型が構えた時に持つ麻酔銃は、`CharacterFigure` が毎フレーム「銃の形 × 持ち方 × 右手の骨の行列 × 縮尺」を設定して手に付けている
   （Transform の Scale は 1 のまま）。1 つの `GameObject` に複数の `ModelRenderer` を付けられるので、人型は 1 体で 17〜19 個を持つ。
2. `IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST)`
3. **毎 Draw で `m_owner->GetComponent<TextureRenderer>()` を取り直す**（`ModelRenderer.cpp:89-91`）。
   Component の追加順に描画結果が左右されないようにするため（`GetComponent` が
   `dynamic_cast` の線形検索であることを承知の上での判断）。
   テクスチャが無ければ `TextureRenderer::Unbind(0)` で前の物体のテクスチャを消す。
   **`TextureRenderer` が無い（または無効な）時は、モデルが材質ごとに持つ画像（`ModelResource::GetDiffuseTexture`）をメッシュごとに貼る。**
   その時は材質の拡散色を白にして、画像の色をそのまま出す（スキンモデルと同じ扱い）。どちらも無ければ材質の色だけで描く。
   材質の画像を貼った時は、添える画像（法線・ORM・発光）も `Resource::BindCompanionTextures` で `t3`〜`t5` へ貼り、貼った画像を `TextureEnabled` のビットで伝える
   （ORM・発光を貼った時は、送る材質の写しの金属・粗さ・発光の色も、ここで「画像の値をそのまま使う」値にする）
   （`TextureRenderer` の画像を貼った物は、添える画像を外す）。`SkinnedModelRenderer` も同じ。
   `TextureRenderer` の画像が優先なので、今までのモデル（1 枚の画像を全体に貼る Kenney のキットなど）の見た目は変わらない。
4. メッシュごとのループ（`ModelRenderer.cpp:101-121`）
   - `IASetVertexBuffers`（stride = `sizeof(ModelVertex)` = 48）
   - `IASetIndexBuffer(DXGI_FORMAT_R32_UINT)`
   - **`MaterialData` をコピーして個体値を差し込む**

     ```cpp
     material.TextureEnabled      = textureEnabled ? 1 : 0;
     material.Diffuse.w           = clamp(material.Diffuse.w * m_opacity, 0.0f, 1.0f);
     material.EffectParameters    = m_effectParameters;
     material.EffectHeightBounds[0] = m_effectHeightBounds.x;
     material.EffectHeightBounds[1] = m_effectHeightBounds.y;
     Renderer::SetMaterial(material);
     ```

     **共有 `MaterialResource` は書き換えない。** この描画だけへ反映する（`ModelRenderer.cpp:111, 116`）。
   - `DrawIndexed(mesh.IndexCount, 0, 0)`

### 設計意図 / 注意点

- `ResolveTransform()`（`ModelRenderer.cpp:299-311`）は Transform が無ければ
  `AddComponent<Transform>()` で**自動補完する**。`Collider` と `CameraController` も同じパターン。
- エラーは例外を投げず `m_lastError` に文字列で蓄積し、`Debug::LogError` へ出す。
- `GetRenderPass()` の自動切替により、`SetOpacity(0.9f)` としただけで半透明パスへ移る。

---

## TextureRenderer（`Component/TextureRenderer/` — 52 / 111 行）

- **役割**: 同じ `GameObject` の `ModelRenderer` へ共有 `TextureResource` を提供する。
  **自身は `Draw()` を持たない。**
- **公開 API**
  - `TextureRenderer() = default` / `explicit TextureRenderer(std::filesystem::path)`
  - `Init()` / `Uninit()` override
  - `bool SetTexture(const std::filesystem::path&)` /
    `void SetTexture(std::shared_ptr<TextureResource>)` / `void ClearTexture() noexcept`
  - `GetTexture()` / `GetFilePath()` / `uint32_t GetWidth()` / `GetHeight()`
  - `bool IsReady()` / `GetLastError()`
  - `bool Bind(uint32_t slot = 0) const noexcept` / **`static void Unbind(uint32_t slot = 0) noexcept`**
- **依存（cpp）**: `TextureManager.h` / `TextureResource.h` / `Debug.h`
- **被参照**: `ModelRenderer::Draw`（`ModelRenderer.cpp:89-96`）、`GameScene`
- **設計意図**: D3D の実設定は `TextureResource` へ委譲し、Component 側は準備状態の判定のみ担当する。
  描画の主体を `ModelRenderer` に一本化することで、テクスチャだけが独立して描かれる事故を防いでいる。

---

## SkinnedModelRenderer（`Component/SkinnedModelRenderer/` — 74 / 149 行）

- **役割**: 骨で動かすモデル（`SkinnedModelResource`）を、所有 `GameObject` の `Transform` に合わせて描く。
  **姿勢は自分では決めない。** `Animator` が毎フレーム渡す骨ごとのスキン行列で描く（渡されるまでは単位行列＝読み込んだままの形）。
- **公開 API**: `explicit SkinnedModelRenderer(path)` / `Init` / `Draw` / `Uninit` / `GetRenderPass`（透明度 1 未満で `Transparent`）/
  `GetModel()` / `SetModelOffset(matrix)`（見た目だけの縮尺・向きの補正）/ `SetOpacity` / `SetColorTint`（材質と画像の色へ掛ける色）/
  `SetSkinMatrices(matrices)`（数が骨の数と違えば受け取らない）/ `IsReady()` / `GetLastError()`
- **`Draw()` の手順**: シェーダー（キー `__engine_builtin_model_skinned`）を Bind → `World = ModelOffset × Transform` を b0 へ →
  `Renderer::SetBoneMatrices` でスキン行列を b5 へ → メッシュごとに、材質の画像を t0 へ Bind（無ければ `Unbind`）、
  `MaterialData` へ色と透明度を差し込んで b3 へ、`DrawIndexed`。
- **依存**: `AnimationManager`（モデル）/ `ShaderManager` / `Renderer` / `Transform` / `TextureResource`
- **被参照**: `Animator`（`SetSkinMatrices`）、`Game::Component::CharacterFigure`（縮尺・表示・暗くする色）、`CharacterPrefabs.cpp`
- **設計意図 / 注意点**:
  - 材質の画像はモデルが材質ごとに持つので、`ModelRenderer` と違って `TextureRenderer` は要らない（1 体に画像が 2〜3 枚ある）。
  - `GetTypeName` を持たないので、インスペクターと保存データには出ない。
  - モデルの縮尺と向きは `SetModelOffset` で合わせ、`Transform` の Scale は 1 のままにする（当たり判定などへ影響させない）。
    Mixamo のモデルは左手座標系へ直すと -Z を向くので、`CreateScale(背丈 ÷ モデルの背丈) × CreateRotationY(π)` を渡す。

## Animator（`Component/Animator/` — 171 / 592 行）

- **役割**: 同じ `GameObject` の `SkinnedModelRenderer` へ、アニメーションクリップから作った姿勢を毎フレーム渡す。位置は動かさない。
- **公開 API**: `Init` / `LateUpdate` / `Uninit` / `AddLayer(maskRootBone, keepModelOrientation = false)` / `SetLayerWeight(layer, weight)` / `GetLayerWeight` /
  `Play(clip, PlayOptions, layer = 0)` / `SetSpeed` / `SetTime(seconds, layer = 0)`（再生位置を秒で決める。繰り返すクリップは 0〜長さへ折り返す。
  別のレイヤーの再生位置に合わせる時に使う）/ `GetClip` / `GetNormalizedTime` / `IsFinished` /
  `FindBone(name)` / `GetBoneModelMatrix(bone)` / `Evaluate()` / `ReachWithLimb(upperBone, middleBone, endBone, target, weight)` /
  `RotateBoneAroundUp(bone, radians)`
- **`PlayOptions`**: `FadeSeconds`（切り替える直前の姿勢との差を 0 まで縮める秒数。既定 0.1。0 なら即座）/ `Loop`（既定 true）/ `Speed`（既定 1）/
  `KeepPhase`（前のクリップと同じ割合の位置から始める。歩き→走りで出ている足の左右を合わせる）/ `Restart`（同じクリップでも頭から）
- **`Play` の動き**: 同じクリップを再生中なら、速さと繰り返しだけを更新して続ける（毎フレーム呼んでも頭へ戻らない）。
  違うクリップなら、**慣性補間で切り替える**（`BeginTransition`）。切り替える直前のそのレイヤーの姿勢（`Pose`。画面に出ていた姿勢）と、
  その 1 フレーム前の姿勢（`PreviousPose`）を覚える。差は、次に姿勢を作る時（`EvaluateLayer`）に、新しいクリップの姿勢と比べて求める
  （`ComputeInertialOffsets`。切り替えた直後に `SetTime` で再生位置を決め直しても、決め直した位置の姿勢と比べられる）。
  姿勢を持っていない（`HasPose` が false）か `FadeSeconds` が 0 なら、差を持たずに即座に切り替える。
  クリップのトラックと骨の対応（`TrackBones`）は、ここで 1 回だけ名前から引く。
- **1 フレームの流れ**（`LateUpdate` → `Evaluate`）:
  1. 各レイヤーの、前のフレームの姿勢を 1 フレーム前の姿勢（`PreviousPose`）と入れ替え、その秒数（`PreviousDeltaTime`）を覚える。
     再生時刻を `deltaTime × Speed` 進める（繰り返しは `fmod`、繰り返さないクリップは最後で止めて `IsFinished`）。切り替えの経過時間も進める
  2. レイヤーごとに、バインド姿勢から始めてクリップにキーがある骨だけを上書きする（**今のクリップだけを再生する。古いクリップは再生し続けない**）。
     切り替えた後の初めての姿勢づくりなら、骨ごとの差を求める。切り替えの途中なら、その差を、縮めた量だけ足す（`ApplyInertialOffsets`）
  3. レイヤー 0（全身）の姿勢を土台にし、上のレイヤーを、**効く骨（`Mask`）にだけ**重み（`Weight`）で重ねる。
     **重みが 0 のレイヤーは、2 の姿勢づくりから飛ばす**（使っていない間の上半身の構え・構えて歩く 2 本目を計算しない）。
     飛ばしたレイヤーは姿勢を持っていない扱い（`HasPose = false`）にし、その間に `Play` で切り替えても古い姿勢から混ぜない（混ぜずに切り替わる。重みが 0 なので見えない）。
     以前は重み 0 でも毎フレーム姿勢を作っていて、しゃがみの素手の腕のレイヤー 2 つ（今は無い。`be2583d` で消した）を足した時に、Debug で 1 フレームの CPU が約 0.25 ms 増えた
  4. 親から見た姿勢を、根から順に掛けてモデルの座標の行列にする（`自分 × 親`。親は必ず前にあるので 1 回の走査で済む）
  5. スキン行列 `Offset × モデルの座標の行列` を作り、`SkinnedModelRenderer::SetSkinMatrices` へ渡す
- **慣性補間**（クリップの切り替え。以前のクロスフェードを置き換えた。→ [12](12_開発経緯と課題.md) 第 88 段階）:
  - 骨ごとに、**位置・拡大率は「直前の値 − 新しいクリップの値」のベクトル**、**回転は「新しいクリップの回転のあとに掛けると直前の回転になる回転」**を差にする。
    位置・拡大率は差の向きを軸、回転は差の回転軸を軸にして、その軸に沿った長さ（角度）`x0` だけを縮める
  - 差が変わっていた速さ `v0` は、1 フレーム前の姿勢の差を同じ軸へ写した値から `(x0 − 1 フレーム前) ÷ 秒数` で求める（1 フレーム前が無ければ 0）。
    **差が広がる向きの速さ（`v0 > 0`）は捨てる**（引き継ぐと、差がいったん広がってから戻り、行き過ぎて見える）
  - 縮み方は 5 次式（`InertialCurve`）。始めの差・速さ・加速度（`a0 = max(0, (−8 v0 t1 − 20 x0) ÷ t1²)`）から、
    `t1` 秒で差・速さ・加速度が 0 になる。`t1` は `FadeSeconds`。ただし縮む向きへ速く動いていた時は、`−5 x0 ÷ v0` まで短くする（0 を越えないため）。
    止まっていた時は `x0 × (1 − 10s³ + 15s⁴ − 6s⁵)`（`s = 経過 ÷ t1`）
  - 差が 1e-5 より小さい骨・軸は縮めない（そのまま新しいクリップ）
  - 切り替えの途中でまた切り替えても、その時に画面に出ている姿勢（差を足した後）と、そのフレームまでの動きの速さから始めるので、姿勢も動きの速さも飛ばない
  - **重みでレイヤーを重ねる処理（上半身の構え・構えて歩く 2 本目の割合）は、クリップの切り替えではないので変えていない**（重みはゲーム側が一定の速さで動かす）
  - 確かめ用の再生（エディタ）を始める時は、今見えている全身の姿勢から、止まっていたとみなして（`v0 = 0`）慣性補間で移る
- **レイヤー**: `AddLayer("mixamorig:Spine")` のように骨を渡すと、その骨から先（子孫）だけを別のクリップで上書きできる
  （歩きながら上半身だけ構える、など）。足した直後の重みは 0。レイヤー 0 の重みは常に 1。
  - **`keepModelOrientation`**: `true` にすると、上書きし始める骨（`maskRootBone`）の向きを、「このレイヤーのクリップを単独で再生した時の、
    モデルの座標での向き」に合わせる（`MakeRotationKeepingModelOrientation`。レイヤーの姿勢で根からその骨までの回転を掛けた向きを、
    最終姿勢の親の向きの逆で割り、親から見た回転へ直す）。`false`（既定）は、親から見た角度をそのまま写す。
    下のレイヤーで腰が傾いても、上半身はクリップどおりの向きを保つ。`CharacterFigure` の構えのレイヤーが使う:
    親から見た角度のまま重ねると、しゃがんで腰が後ろへ傾いた時に、上半身が後ろへ反って腕が上を向いていた。
- **腕を曲げて手を届かせる**（`ReachWithLimb`。2 ボーン IK）: つながった 2 本の骨（上腕 → 前腕）を曲げて、その先の骨（手）の原点を、
  モデルの座標の `target` へ届かせる。3 つの骨は親子で直接つながっている事（違えば何もしない）。
  1. 肘の角度を変えて、肩から手までの距離を、肩から目標までの距離にする（三角形の 3 辺から角度が決まる。余弦定理）。
     曲げる軸は、今の「肩・肘・手」が作る面に垂直な向き＝**今の肘の曲がり方を保つ**。届かない距離なら、伸ばし切る少し手前（99.9%）で止める
  2. 腕全体を肩で回して、手を目標の方向へ向ける（一番小さい回転。`MakeRotationBetween`）
  3. 腕を回した分だけ手も回るので、手（と指）の向きを元へ戻す（**手の向きはモーションのまま**）
  - `weight`（0〜1）は効かせる度合い。途中の値は、今の位置と目標の間へ届かせる（添え始め・離す時に滑らかに移る）。
  - **姿勢を作った後に、骨の行列を直接直す**（`m_modelMatrices`・`m_skinMatrices` を書き換えて `SetSkinMatrices` をやり直す。`RotateSubtree` が、
    ある骨とその先の全部の骨を、1 点を中心に回す）。クリップの姿勢・レイヤーの姿勢は変えないので、次に姿勢を作ると消える。**効かせたい間は、毎フレーム姿勢を作った後に呼ぶ。**
  - 回す向き（右ねじか左ねじか）は、行列の作り方の決まりに頼らず、実際に両方へ回して、目標へ近い方を選ぶ。
  - 使うのは `CharacterFigure`（左手を銃へ添える）。銃の位置は右手の骨の行列から決まるので、姿勢を作った後でないと目標が分からない。そのため、クリップの評価の中ではなく後処理にした。
- **骨から先を横へ回す**（`RotateBoneAroundUp(bone, radians)`）: `bone` とその先の全部の骨を、`bone` の位置を通るモデルの上向き（+Y）の軸まわりに `radians` だけ回す
  （`RotateSubtree(bone, 骨の位置, CreateRotationY(radians))` の後に `SetSkinMatrices` をやり直す）。`ReachWithLimb` と同じく後処理で、次に姿勢を作ると消える。
  - 向きは `Transform` のヨーと同じ（+Z から +X へ回すと正）。モデルの前は -Z だが、`ModelOffset` の Y 軸まわりの半回転と、Y 軸まわりの回転は入れ替えても同じなので、ワールドでも同じ向きに回る。
  - 番号が範囲外・角度が 0 や非有限・姿勢をまだ作っていない時は何もしない。
  - 使うのは `CharacterFigure`（警備兵の頭の向きを、背骨・首・頭へ配分して回す。→ [09](09_ゲーム実装.md)）。脚と腰はモーションのまま。
- **依存**: `SkinnedModelRenderer` / `SkinnedModelResource` / `AnimationClipResource`
- **被参照**: `Game::Component::CharacterFigure`（プレイヤーと警備兵）、`Game::Component::CharacterPreview`
- **設計意図 / 注意点**:
  - **`SkinnedModelRenderer` の後に追加する**（`Init` でモデルを受け取る）。押し戻し後の状態で決めた動きを映すため `LateUpdate` で動く。
    どのクリップを再生するか `LateUpdate` で決める Component を `Animator` より先に追加すれば、同じフレームに反映される。
    `CharacterFigure` は骨の位置（頭の高さ・右手）を読むので `Animator` の**後**に追加している。クリップの切り替えが 1 フレーム遅れる代わりに、
    そのフレームの骨の行列を読めるので、手に持たせた物が手とずれない。
  - 切り替えは「直前の姿勢の 1 枚」から混ぜる方式で、前のクリップは切り替え中に進まない。0.1〜0.3 秒の切り替えでは気にならないが、
    長い切り替えでは前の動きが止まって見える。途中で何度切り替えても、その時に見えている姿勢から始まるので姿勢は飛ばない。
  - `GetBoneModelMatrix` はモデルの座標（`ModelOffset` と `Transform` を掛ける前）。手に物を持たせる時は
    `骨の行列 × ModelOffset × Transform` でワールドの行列になる。
  - シーンエディタで止めている間は `LateUpdate` が呼ばれないので、姿勢は止まったまま描かれる。
- **確かめ用の再生**（シーンエディタの「モーション」の窓。→ [13](13_シーンエディタと保存データ.md)）:
  `BeginPreview(clip)` / `AdvancePreview(deltaTime, loop)` / `SetPreviewTime(seconds)` / `EndPreview()` / `IsPreviewing()` /
  `GetPreviewClip()` / `GetPreviewTime()` / `SetPreviewFadeSeconds(seconds)`。
  確かめている間は、専用のレイヤー（`m_preview`）1 つだけで全身の姿勢を作り、元のレイヤー（再生位置・切り替えの途中・重み）には触らない
  （`Evaluate` が、確かめ中は元のレイヤーを飛ばす）。`BeginPreview` は、今見えている姿勢（`m_finalPose`）から `SetPreviewFadeSeconds` の秒数で混ぜて始める。
  `EndPreview` で元のレイヤーの姿勢へ戻る。**ゲームが進むと（`LateUpdate` が呼ばれると）自動で終わる。**
  エディタ用に `GetModel()` / `GetLayerCount()` / `GetTime(layer)` / `GetSpeed(layer)` も持つ。

## LocalLight（`Component/LocalLight/` — 45 / 92 行）

- **役割**: 場所ごとの明かり（点光源・スポットライト）。同じ `GameObject` の `Transform` の位置から照らす。
  自分では描かず、`Game::Draw` が毎フレーム全ての `LocalLight` を集めて `Renderer::SetLocalLights` へ渡す（→ [08](08_描画とシェーダー.md)）。
  スポットライトは影を落とす。`Init` で `Renderer` から影の地図の番号を 1 つ借り、`Uninit` で返す（→ [08](08_描画とシェーダー.md)「明かりごとの影」）。
- **公開 API**: `Init` / `Uninit` / `bool BuildLightData(LocalLightData&) const`（Renderer へ渡す形にする。無効・明るさ 0 なら false）/
  `GetPosition()` / `OnDrawGizmos()` / `GetTypeName()`（`"LocalLight"`）/ `Reflect` /
  影: `GetShadowSlot()` / `bool BuildShadowView(view, projection) const`（影を落とさない明かりは false）/ `NeedsShadowUpdate(配置の版)` /
  `MarkShadowDrawn(配置の版)` / `HasMovingShadow()` / `SetHasMovingShadow(bool)` / `IsNearCone(point, margin)`（照らす円すいの近くか）/
  `GetLitSphere(center, radius)`（照らす範囲を全部包む一番小さい球。画面に映っているかを調べるのに使う）/
  `static ComputeLitSphere(位置, 向き, 届く距離, 角度, スポットか, center, radius)`（その計算だけ。自己検証が使う）
- **向き**: スポットライトは、`Transform` を回していない時に真下（−Y）を照らし、回転で傾ける（天井の照明を想定）。
- **値**（`Reflect`）

  | 層 | キー | 表示名 | 初期値 |
  | --- | --- | --- | --- |
  | 種類ごと | `color` | 色 | (1.0, 0.95, 0.85) |
  | 種類ごと | `intensity` | 明るさ（全部の照明。0〜20） | 1.6（`Prefabs.json` の `Lamp` は 6.0） |
  | 種類ごと | `range` | 届く距離 | 420 |
  | 種類ごと | `spot` | スポットライト | はい（いいえなら全方向を照らす点光源） |
  | 種類ごと | `spotAngle` | スポットの広がり（照らす向きから縁までの角度） | 約 38° |
  | 種類ごと | `spotSoftness` | 縁のぼかし（0 でくっきり、1 で中心からなだらか）。0 でも、ぼかしが始まる角度を縁より 0.002 ラジアン内側にする（シェーダーの `smoothstep` は両端が同じだと結果が決まらない） | 0.3 |
  | 種類ごと | `shadow` | 影を落とす（スポットライトだけ。点光源は落とさない） | はい |
  | 1 つごと | `brightness` | 明るさの倍率（この照明だけ。0〜10。0 で消える） | 1.0 |

  色は sRGB の値（画面で見た通り）で持ち、`BuildLightData` が `Renderer::SrgbToLinear` でリニアへ直してから明るさ（リニアの倍率）を掛けて送る。
  明るさの初期値はコードの値で、`Prefabs.json` の `Lamp` は 6.0（光の計算をリニアにした時に合わせ直し、床を非金属にした時に上げた）。
  照明ごとの明るさは、エディタで照明を選び、インスペクターの「明るさの倍率（この照明だけ）」で変える（マップに 1 つずつ保存する）。
  色や明るさを種類ごとの値にしてあるので、1 つ変えると全ての照明が変わる（全体の雰囲気をまとめて変えられる）。
  1 つだけ暗くする・消す時は「明るさの倍率」を使う。位置は `Transform`（1 つごと）。
- **ギズモ**: 明かりの位置の印、床までの線、床に照らす範囲の円（スポットは真下を向いている時に床へ落ちる円、点光源は届く距離の円）。
- **依存**: `Transform` / `Renderer`（`LocalLightData`）/ `Editor::Gizmos`
- **被参照**: `Game.cpp`（`UpdateLocalLights`）、`StagePrefabs.cpp`（`CreateLamp`）

## ReflectionProbe（`Component/ReflectionProbe/` — 57 / 112 行）

- **役割**: 反射のプローブ（IBL）。同じ `GameObject` の `Transform` の位置から周りの景色（動かない物）を撮り、その位置を中心にした箱の中の物の、
  環境光と映り込みに使う。自分では描かず、`Game::Draw` の `UpdateReflectionProbes` が撮って、`ReflectionProbeRenderer::SetProbes` へ渡す（→ [08](08_描画とシェーダー.md)「反射のプローブ」）。
- **公開 API**: `Init`（`ReflectionProbeRenderer` から配列の番号を借りる。借りられなければ警告）/ `Uninit`（返す）/ `GetPosition()` / `NeedsCapture(environmentKey)`（使える画像が無い・
  景色の値が変わった・動かした）/ `HasImage()`（一度撮っていて、その後に画像の配列が作り直されていない。撮った時の `ReflectionProbeRenderer::GetGeneration()` を覚えて比べる）/
  `MarkCaptured(environmentKey)` / `GetSlot()` / `BuildProbeData(out)`（使える画像が無い・番号なし・無効なら false）/
  `OnDrawGizmos()`（位置の印と、効く箱の 12 本の辺）/ `GetTypeName()`（`"ReflectionProbe"`）/ `Reflect`
- **値**（`Reflect`）

  | 層 | キー | 表示名 | 初期値 |
  | --- | --- | --- | --- |
  | 種類ごと | `intensity` | 明るさの倍率（0〜4） | 1.0（`Prefabs.json` は 1.5） |
  | 種類ごと | `blendDistance` | 箱の縁で混ぜる幅（1〜300） | 40（`Prefabs.json` は 30） |
  | 1 つごと | `extents` | 効く箱の大きさ（半分） | (150, 100, 150) |
- 番号は 16 個まで（`ReflectionProbeRenderer::MaxProbes`）。借りられなかったプローブは使われない（`Init` が警告を出す。名前は、まだ付いていないので出せない）。
- **依存**: `Transform` / `ReflectionProbeRenderer` / `Editor::Gizmos`
- **被参照**: `Game.cpp`（`UpdateReflectionProbes`）、`StagePrefabs.cpp`（`CreateReflectionProbe`）

## DebugRenderer（`Component/DebugRenderer/` — 60 / 433 行）

- **役割**: Collider のワールド境界を緑のワイヤーフレームで可視化する。
  毎フレーム CPU で線分頂点を生成し、動的頂点バッファへ `MAP_WRITE_DISCARD` で転送する。
- **公開 API**: `explicit DebugRenderer(Collider* collider) noexcept` と
  `Init()` / `Draw()` / `Uninit()` override のみ。他は private。
- **内部定数**（`DebugRenderer.h:38-42`）
  - `SphereSegments = 32` / `CapsuleSegments = 32`
  - `MaxVertexCount = CapsuleSegments * 8 + 8 = 264`
  - `struct DebugVertex { XMFLOAT3 Position; XMFLOAT4 Color; }`
  - 線色 `DebugLineColor(0.0f, 1.0f, 0.2f, 1.0f)`（`DebugRenderer.cpp:23`）
- **内蔵シェーダー**: キー `"__engine_builtin_collider_debug"`、
  パス `"Shaders/Builtin/ColliderDebug.hlsl"`（`DebugRenderer.cpp:21-22`）
- **依存（cpp）**: `BoxCollider.h` / `CapsuleCollider.h` / `SphereCollider.h` / `GameObject.h` /
  `ShaderManager.h` / `Renderer.h` / `ShaderResource.h` / `Debug.h`
- **`Init()` の検証 3 段**（`DebugRenderer.cpp:39-54`）
  1. Collider が null → `LogError`
  2. `m_collider->GetOwner() != m_owner` → 同じ `GameObject` の Collider であることを要求
  3. Box / Sphere / Capsule のいずれでもない → 非対応
- **形状ごとの頂点生成**
  - Box: 8 コーナー + 12 辺 = **24 頂点**（辺テーブルは `DebugRenderer.cpp:229-233`）
  - Sphere: XY / XZ / YZ の 3 大円 × 32 セグメント × 2 = **192 頂点**
  - Capsule: 断面円 2 × 32 + 側線 4 + 半円弧（2 方向 × 2 キャップ × 16 セグメント）。
    `hasCylinder` で円柱部分の有無を分岐（`DebugRenderer.cpp:353-355`）
- **GPU 設定**: `D3D11_USAGE_DYNAMIC` + `D3D11_BIND_VERTEX_BUFFER` + `D3D11_CPU_ACCESS_WRITE`、
  `ByteWidth = sizeof(DebugVertex) * 264`。トポロジは `LINELIST`。
  入力レイアウトは `POSITION`（`R32G32B32_FLOAT`, offset 0）+ `COLOR`（`R32G32B32A32_FLOAT`, offset 12）を
  `offsetof` で算出（`DebugRenderer.cpp:143-162`）。
- **注意点**
  - **形状の振り分けが `GetShapeType()` ではなく `dynamic_cast`**（`DebugRenderer.cpp:79-87`）。
  - **現在のコードに `AddComponent<DebugRenderer>()` の呼び出しは 1 つもない。**
    `GetComponent<DebugRenderer>()` で取得する Game 側のコードもなく（前作では脱出地点・鍵・扉が使っていた）、
    **実質オプション扱いの未装着**。
    デバッグ時に手で付けて使う。

---

## CameraController（`Component/CameraController/` — 85 / 212 行）

- **役割**: `GameObject` の Transform から View / Projection 行列を作り、`Draw()` で
  `Renderer` の b1 / b2 へ転送する。注視点方式と Transform 回転方式を切り替えられる。
- **公開 API**
  - `CameraController() noexcept = default` /
    `CameraController(const Vector3& lookAt, float fieldOfView, float nearPlane, float farPlane) noexcept`
  - `Init()` / `Update(float)` / `Draw()` / `Uninit()` override
  - `Vector3 GetForward() const noexcept`
  - `SetLookAt(const Vector3&)` / `GetLookAt()`
  - `SetFieldOfViewOverride(float)` / `GetEffectiveFieldOfView()`: 一時的な画角。0 より大きい間は、`SetPerspective` で決めた画角（調整値として保存する値）の代わりに、
    これで投影を作る。0 で解除。`PlayerCamera` が、構えのズームに使う（保存する画角は変えない）
  - `SetUseTransformRotation(bool)` / `IsUsingTransformRotation()`
  - `SetUp(const Vector3&)` / `GetUp()`
  - `bool SetPerspective(float fov, float nearPlane, float farPlane)` /
    `GetFieldOfView()` / `GetNearPlane()` / `GetFarPlane()`
  - `const Matrix4x4& GetViewMatrix()` / `GetProjectionMatrix()`
- **露出**: 調整値 `exposure`（「露出（明るさの倍率）」。種類ごと。0.05〜8）。`Draw()` が `Renderer::SetExposure` へ渡し、
  HDR の画像を画面に収める時（`Renderer::ResolveScene`）に掛かる（→ [08 色の空間と HDR](08_描画とシェーダー.md)）。
- **既定値**（`CameraController.h:72-75`）

  | パラメータ | 既定値 |
  | --- | --- |
  | `m_fieldOfView` | `XMConvertToRadians(60.0f)` |
  | `m_nearPlane` | `0.1f` |
  | `m_farPlane` | `100.0f` |
  | `m_exposure` | `1.0f`（`Prefabs.json` の `PlayerCamera` は 1.5） |
  | `m_up` | `Vector3::UnitY` |
  | `m_useTransformRotation` | `false`（注視点方式） |

- **依存（cpp）**: `Transform.h` / `Application.h` / `GameObject.h` / `Renderer.h`
- **被参照**: `PlayerCamera`（継承）、`PlayerController`（`GetForward()`）、`GameScene`
- **設計意図 / 注意点**
  - `Update`（`CameraController.cpp:37-48`）で毎フレーム View と Projection を再構築する。
    画面サイズや Transform の移動に追従させるため。`deltaTime` は `(void)deltaTime` で明示的に未使用。
  - `RebuildViewMatrix`（`CameraController.cpp:143-174`）は `XMMatrixLookAtLH(position, position + direction, up)`。
    **正面と up がほぼ平行（`|dot| >= ParallelThreshold = 0.999f`）の場合は up を `UnitY` / `UnitZ` へ切り替える**
    （`CameraController.cpp:164-168`）。真上・真下を向いたときの破綻対策。
  - `RebuildProjectionMatrix`（`CameraController.cpp:176-192`）は `XMMatrixPerspectiveFovLH`。
    `aspect = width / height` で、height が 0 のときは 1.0f を使って 0 除算を避ける。
  - `GetForward()`（`CameraController.cpp:50-74`）は Transform 回転モードなら
    `Vector3::Transform(Vector3::UnitZ, rotation)`（**左手系なので +Z が正面**）、
    注視点モードなら `m_lookAt - position`。長さがほぼ 0 なら `UnitZ` を返す。
  - `SetPerspective` は `0 < fov < PI` かつ `0 < near < far` を検証し、
    不正なら `false` を返して既存値を保つ（`CameraController.cpp:112-115`）。
  - `SetLookAt()` は副作用で `m_useTransformRotation = false` にする（`CameraController.cpp:92`）。
  - **`Draw()` は物体を描かず行列を転送するだけ**（`CameraController.cpp:76-82`）。
    `GetRenderPass()` を上書きしていないので `Opaque` パスの中で他モデルと同じ順番に並ぶ。
    → **カメラの `GameObject` を他のモデルより先に生成する必要がある。**
    `CreatePlayer` がカメラを最初に作っているので成立している（→ [03](03_処理の流れ.md)）。
  - 定数: `VectorEpsilon = 1.0e-8f` / `ParallelThreshold = 0.999f`（`CameraController.cpp:14-15`）。

---

## EffectEmitter（`Component/EffectEmitter/` — 54 / 162 行）

- **役割**: Effect JSONを`EffectManager`から取得し、Emitterの再生操作をGameObjectへ提供するEngine共通Component。
- **追加例**:

  ```cpp
  auto* emitter = object->AddComponent<Engine::Component::EffectEmitter>(
      "Assets/Effects/SampleBurst.json");
  ```

- **コンストラクタ**: 定義パス、任意の`EffectEmitterOverrides`、`bool playOnInit = true`を受け取る。
  `overrides`は省略でき、省略した項目はJSON値を使う。
- **初期化**: `Init()`でOwnerの`Transform`を探し、無ければ追加する。
  EffectResourceのロードとManager登録が成功し、`playOnInit`がtrueなら自動で`Play()`する。
  falseなら登録だけ済ませ、利用側が`Play()`を呼ぶまで粒子を出さない。ロード失敗時はログにエラーを出し再生しない。
- **操作**: `Play()` / `Stop()` / `IsPlaying()`。
  `Play()`は既存粒子を消して再生し直し、Burst定義はその場で一度発生する。
  `Stop()`は新規発生だけを止め、既存粒子は寿命まで更新・描画する。
- **上書き**: `SetOverrides()`、または`SetBurstCount` / `SetEmissionInterval` /
  `SetLifetimeRange` / `SetSpawnBox` / `SetVelocityRange` / `SetStartSizeRange` / `SetEndSizeRange` /
  `SetStartColorRange` / `SetEndColorRange`で設定する。設定変更後に生まれる粒子へ適用する。
- **座標**: 発生ごとにOwnerローカルの`SpawnBox`内の点をTransform行列でワールドへ移す（既定は原点1点）。
  粒子は発生後ワールド座標に固定する。
- **描画**: `GetRenderPass()`は`Transparent`。`Draw()`からEffectManagerへ描画を委譲する。
- **終了**: `Uninit()`でEmitter handleを解除し、Resource参照を手放す。
  Componentを非アクティブにすると粒子更新・描画を一時停止する。
- **制限**: JSON 1つはEmitter 1つ。複合演出は複数のEffectEmitter Componentで組み合わせる。
- **持ち主の居ない粒子**: 発生口の Component を置かずに、ある所へ一度だけ出す時は `EffectManager::SpawnBurst` / `SpawnStreak` を直接呼び、描くのは Scene が置く `LooseEffectLayer`（`Source/Engine/Component/EffectEmitter/LooseEffectLayer.h` / `.cpp`）に任せる（警備兵の銃が使う。→ [05](05_Manager_Resource.md)）。

---

## この章の要点

- Transform に親子階層はない。階層が必要な配置は、生成時に**ワールド座標を直接計算して置く**
  （`GameScene` の `GridPosition` がまさにその方式）。
- モデルの向きだけ直したいときは Transform の回転ではなく `ModelRenderer::SetRotationOffsetEuler()` を使う。
  Collider とカメラの向きに影響しない。
- 半透明にしたいときは `ModelRenderer::SetOpacity()` だけでよい。描画パスは自動で切り替わる。
- 個体ごとの描画パラメータは `SetEffectParameters` / `SetEffectHeightBounds` で渡す。
  中身の意味は → [08 描画とシェーダー](08_描画とシェーダー.md)。
- Collider を目で確認したいときは `AddComponent<DebugRenderer>(collider)` を一時的に足す。
  常設されていないので、既存コードを読んで「ワイヤーフレームが出るはず」と誤解しないこと。
