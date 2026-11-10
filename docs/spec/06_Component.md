# 06. Component（Engine 側）

対象コミット: `ca191d9`

`Source/Engine/Component` のうち、Collider 系は → [07 衝突判定](07_衝突判定.md)。
Game 側の Component は → [09 ゲーム実装](09_ゲーム実装.md)。

基底クラスとライフサイクルの契約は → [04 Component](04_エンジン基盤.md#componentsourceenginecomponentcomponenth--56-行)。

## 一覧

| Component | 行数（h / cpp） | 役割 | 描画パス |
| --- | --- | --- | --- |
| `Transform` | 58 / 155 | 位置・回転・スケールと合成行列 | − |
| `ModelRenderer` | 127 / 362 | 共有モデルの描画、透明度・演出パラメータ・シェーダー差し替え | 不透明度で自動切替 |
| `TextureRenderer` | 52 / 111 | 共有テクスチャの提供（自身は描かない） | − |
| `DebugRenderer` | 60 / 433 | Collider のワイヤーフレーム可視化 | `Opaque` |
| `EffectEmitter` | 54 / 162 | JSON定義のCPU粒子EmitterをManagerへ登録・再生 | `Transparent` |
| `CameraController` | 78 / 194 | View / Projection 行列の生成と転送 | `Opaque`（行列転送のみ） |
| `DirectionalLight` | 33 / 78 | `Renderer` の平行光源を、インスペクターと保存データから調整する（→ [13](13_シーンエディタと保存データ.md#directionallightsourceenginecomponentdirectionallight--33--78-行)） | − |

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

## ModelRenderer（`Component/ModelRenderer/` — 127 / 362 行）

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
   主人公と鬼の人型は、部位ごとの `ModelRenderer` へ `CharacterFigure` が毎フレーム「関節の行列 × 縮尺」を設定して動かしている
   （Transform の Scale は 1 のまま）。1 つの `GameObject` に複数の `ModelRenderer` を付けられるので、人型は 1 体で 17〜19 個を持つ。
2. `IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST)`
3. **毎 Draw で `m_owner->GetComponent<TextureRenderer>()` を取り直す**（`ModelRenderer.cpp:89-91`）。
   Component の追加順に描画結果が左右されないようにするため（`GetComponent` が
   `dynamic_cast` の線形検索であることを承知の上での判断）。
   テクスチャが無ければ `TextureRenderer::Unbind(0)` で前の物体のテクスチャを消す。
4. メッシュごとのループ（`ModelRenderer.cpp:101-121`）
   - `IASetVertexBuffers`（stride = `sizeof(ModelVertex)` = 32）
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

## CameraController（`Component/CameraController/` — 78 / 194 行）

- **役割**: `GameObject` の Transform から View / Projection 行列を作り、`Draw()` で
  `Renderer` の b1 / b2 へ転送する。注視点方式と Transform 回転方式を切り替えられる。
- **公開 API**
  - `CameraController() noexcept = default` /
    `CameraController(const Vector3& lookAt, float fieldOfView, float nearPlane, float farPlane) noexcept`
  - `Init()` / `Update(float)` / `Draw()` / `Uninit()` override
  - `Vector3 GetForward() const noexcept`
  - `SetLookAt(const Vector3&)` / `GetLookAt()`
  - `SetUseTransformRotation(bool)` / `IsUsingTransformRotation()`
  - `SetUp(const Vector3&)` / `GetUp()`
  - `bool SetPerspective(float fov, float nearPlane, float farPlane)` /
    `GetFieldOfView()` / `GetNearPlane()` / `GetFarPlane()`
  - `const Matrix4x4& GetViewMatrix()` / `GetProjectionMatrix()`
  - `void Apply2D() const`
- **既定値**（`CameraController.h:72-75`）

  | パラメータ | 既定値 |
  | --- | --- |
  | `m_fieldOfView` | `XMConvertToRadians(60.0f)` |
  | `m_nearPlane` | `0.1f` |
  | `m_farPlane` | `100.0f` |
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
