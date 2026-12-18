# 05. Manager と Resource

対象コミット: `5894dd7`（`AudioManager` / `SoundResource` の節は `bed19c5`（繰り返す音・止める・鳴らす所の表は `1aa1f3b`、2026-12-11）、`NoiseManager` の節は `1d6f048`、`AudioManager` の「鳴らす所と音のファイル」・`TextureManager` の `blood.png`・銃声の物音は `930c854`（2026-11-20）、`CalloutManager` の節と一覧の行・Manager の本数は `205d3c9`、警備兵が叫ぶ・聞く使い方と時刻の使い道は `7252c77`、`NavigationManager` の部屋と出入口・行き先の宣言は `2bcef41`（2026-11-22）、`NavigationManager` の物陰の候補点は `8184783`（2026-11-23）、`EffectManager` の持ち主の居ない粒子・`EffectResource` の `stretch` / `intensity`・`FlashLightManager` の節と一覧の行・Manager の本数・`SoftDot.png` の使い道は `e3a0189`（2026-11-24）、
`a125b6d`（2026-12-01）で、後処理（トーンマップ・FXAA・画面全体の効果。b11・t7・s4・s3）を `Renderer` から `PostProcessRenderer` へ分けたので、その記述を直した（HDR の画像・どこへ写すか・露出の b9 は `Renderer` に残る）。
`8b41495`・`ceaa9ff`（2026-12-01）で、描画前の準備（物の仕分け・影・明かり・反射のプローブ）を `Game.cpp` から `Game/Core/RenderPreparation/RenderPreparation` へ移し、経路探索のメッシュの組み立て直しを描画の準備から `Game::Update` の始めへ移したので、その記述を直した。
`404d92c..8e22e5a`（2026-12-01）で、使っていなかった `TextureRenderer`・`DebugRenderer`（と `ColliderDebug.hlsl`）・`Collider` のタグ（`ObjectType`）・`Renderer.h` の古い型を消したので、その記述を消した。
「自前形式のファイルと変換ツール」の節と、`ModelResource` / `SkinnedModelResource` / `AnimationClipResource` の読み込みの記述は `8bbf982`。
`TextureResource` の、画像を sRGB の形式で作る記述は `0be8a04`、圧縮画像（DDS）を先に読む記述は `424f2ae`。変換ツールが新しい版を上書きしない記述は `562f3cd`・`d7badd3`。形式の版 3（接線・金属・粗さ）と、法線・ORM・発光の画像の記述は PBR の ③、2026-11-17）
`da2fa03..1344b2e`（2026-11-24。5 回目の全体デバッグの修正）に合わせて直した所: `TextureResource` の節（画像を探す側も圧縮画像だけで「ある」とする `Engine::ExistsAsTexture`、元のファイルの更新日時は 2 秒以内の違いなら同じとみなす `IsSameSourceForLoading`）と、`EffectResource`・`AssetBinaryFormat.h` の行数。
`71fa35e`・`df9deb7`（2026-12-08。クリア画面の Scene と、R でのやり直しをやめた事）に合わせて直した所: `SceneManager` の節（ファクトリの `Clear`、`ChangeScene` を呼ぶ所、行数と行番号）。

Manager は 14 本（Engine 9 本 + Game 5 本）、Resource は 6 種。
**「どの Manager が何を持っているか」がこの章の主題。**

## Manager 一覧

| Manager | 名前空間 | シングルトン | 責務 | 所有 Resource | コンテナとキー | 更新呼び出し元 | 解放 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `ColliderManager` | `Engine::Manager` | `Instance()` / `final : NonCopyable` | 衝突判定・押し戻し・レイキャストの駆動 | **なし** | `std::vector<Collider*>`（非所有） | `Game::Update`（`Game.cpp:67`） | `Game::Uninit`（`Game.cpp:107`）で `Clear()` |
| `EffectManager` | `Engine::Manager` | `Instance()` / `NonCopyable` | Effect JSONのキャッシュ、Emitter登録、持ち主の居ない一度だけの粒子、CPU更新、粒子描画 | **`EffectResource`** | Resource: `unordered_map<wstring, shared_ptr<...>>` / Emitter: handle付き`unordered_map` / 持ち主の居ない粒子: 定義ごとの `vector<LooseState>` | `Game::Update`（`Game.cpp:64`） | `Game::Uninit`（`Game.cpp:110`）で `Clear()` |
| `GameObjectManager` | `Engine::Manager` | `Instance()` / `NonCopyable` | 全 `GameObject` の一括 Update / LateUpdate / Draw | **なし** | `std::vector<GameObject*>`（非所有） | `DocumentScene::Update` / `Draw`、`LateUpdate` は `Game::Update` から直接 | `DocumentScene::Uninit` で `ClearGameObjects()` |
| `InputManager` | `Engine::Manager` | `Instance()` / 自前 `= delete` | 生入力を Pressed / Triggered / Released + 保持時間へ変換、端で中央へ戻すカーソル捕捉と ImGui 入力切替 | **なし** | `KeyInfo m_keys[256]` / `m_mouseButtons[8]`（固定長配列） | `Game::Update` 冒頭（`Game.cpp:54`） | 解放処理なし（`SetMouseLocked(false)` のみ） |
| `AnimationManager` | `Engine::Manager` | `Instance()` / `NonCopyable` | 骨で動かすモデルとアニメーションクリップのロードとキャッシュ | **`SkinnedModelResource`** / **`AnimationClipResource`** | `unordered_map<wstring, shared_ptr<...>>` を 2 つ / キー = 正規化パスの小文字 | 更新なし（遅延ロード） | `Game::Uninit` で `Clear()`（`ModelManager` の前） |
| `ModelManager` | `Engine::Manager` | `Instance()` / `NonCopyable` | モデルのロードとキャッシュ | **`ModelResource`** | `std::unordered_map<std::wstring, std::shared_ptr<ModelResource>>` / キー = 正規化パスの小文字 | 更新なし（遅延ロード） | `Game::Uninit`（`Game.cpp:113`）で `Clear()` |
| `ShaderManager` | `Engine::Manager` | `Instance()` / `NonCopyable` | HLSL のコンパイルとキャッシュ | **`ShaderResource`** | `std::unordered_map<std::string, std::shared_ptr<ShaderResource>>` / キー = **論理名** | 更新なし（遅延ロード） | `Game::Uninit`（`Game.cpp:116`）で `Clear()` |
| `TextureManager` | `Engine::Manager` | `Instance()` / `NonCopyable` | 画像のロードとキャッシュ | **`TextureResource`** | `std::unordered_map<std::wstring, std::shared_ptr<TextureResource>>` / キー = 正規化パスの小文字 | 更新なし（遅延ロード） | `Game::Uninit`（`Game.cpp:119`）で `Clear()` |
| `AudioManager` | `Engine::Manager` | `Instance()` / `NonCopyable` | XAudio2 での効果音の再生（1 回だけ・止めるまで繰り返す）、消音、鳴り終わったボイスの片付け | **`SoundResource`** | Resource: `unordered_map<wstring, shared_ptr<...>>`（キー = 正規化パスの小文字）/ 再生中: `vector<ActiveVoice>` | `Game::Update` の最後（`Game.cpp:92`） | `Game::Uninit`（`Game.cpp:124`）で `Uninit()` |
| `NoiseManager` | **`Game::Manager`** | `Instance()` / `NonCopyable` | ゲーム内の物音（位置と届く半径）を鬼へ渡す。音は鳴らさない | **なし** | `vector<Noise>` を今のフレームと 1 つ前のフレームの 2 つ | `GameScene::Update` の冒頭で `BeginFrame()` | `GameScene::OnBuild` / `OnDestroyed` で `Clear()` |
| `NavigationManager` | **`Game::Manager`** | `Instance()` / `NonCopyable` | 今のステージの経路探索のメッシュ（`Engine::Navigation::NavMesh`）を 1 つ持ち、経路を引く。メッシュから見分けた部屋と出入口も持つ（→ [14](14_経路探索.md)） | **なし** | `NavMesh` を値で 1 つ（マス目・長方形・出入口）と、見分けた部屋と出入口（`NavMeshRegions`）、物陰の候補点（`NavMeshCoverPoints`）、組み立てた時の置き方のしるし | `GameScene::OnBuild` の最後で `Build()`。`Game.cpp` の描く前の準備で、動かない物の配置が変わったら `RebuildIfChanged()` | `GameScene::OnBuild` の冒頭 / `OnDestroyed` で `Clear()` |
| `CalloutManager` | **`Game::Manager`** | `Instance()` / `NonCopyable` | 警備兵の声（内部の知らせ。音は鳴らさない）を、決めた遅れの後に届く半径の内側へ運ぶ。ゲームの時刻も数える。警備兵の発見・居場所の叫びが使う | **なし** | `vector<Callout>` を届く途中と、このフレームに届いた声の 2 つ | `GameScene::Update` の冒頭（`NoiseManager` の後）で `BeginFrame(deltaTime)` | `GameScene::OnBuild` / `OnDestroyed` と、自己検証の項目の始めで `Clear()` |
| `FlashLightManager` | **`Game::Manager`** | `Instance()` / `NonCopyable` | 一瞬だけ光る明かり（銃口の閃光）を置き、描く前に場所ごとの明かりより先に `Renderer` へ渡す | **なし** | `vector<Flash>`（同時に 4 つまで） | `GameScene::Update` の冒頭で `Update(deltaTime)`。`RenderPreparation.cpp` の `SendLocalLights` が `AppendLightData` | `GameScene::OnBuild` / `OnDestroyed` で `Clear()` |
| `SceneManager` | **`Game::Manager`** | `Instance()` / `NonCopyable` | 現在 Scene の排他所有と切り替え、Scene ファクトリ | **なし**（`SceneBase` を所有） | `std::unique_ptr<SceneBase>`（**排他所有**） | `Game::Update`（`Game.cpp:57`） | `Game::Uninit`（`Game.cpp:104`）で `Uninit()` |

### 共通する設計

- **8 本すべて Meyers シングルトン**（関数内 static）。メソッド名は一貫して `Instance()`。
  `GetInstance()` 形式や、`Application` / `Game` がインスタンスを所有する形式は使っていない。

  ```cpp
  static XxxManager& Instance() {
      static XxxManager instance;
      return instance;
  }
  ```

- private なデフォルトコンストラクタで外部からの生成を防ぐ。
- コピー禁止は 2 系統。`NonCopyable` 継承が 7 本、`InputManager` だけ自前の `= delete`
  （**ムーブも明示削除している唯一の Manager**、`InputManager.h:52-55`）。
- **`Initialize()` を持つ Manager は 1 つもない。** リソース系 4 本は初回 `Load` の遅延初期化、
  登録系 3 本は初回 `Add` で動き始める。`SceneManager` だけ `Init()` を持つ。
- Manager はプロセス終了まで static として生き続ける。そのため
  **GPU リソースを所有または共有する 4 本は `Renderer::Dispose()` より前に明示的な `Clear()` が必須**
  （→ [03 終了シーケンス](03_処理の流れ.md#終了シーケンス)）。

### Manager → Resource → 消費 Component の関係

```mermaid
flowchart LR
    subgraph Manager["Manager（キャッシュ所有）"]
        MM["ModelManager<br/>key: 正規化パス小文字"]
        SM["ShaderManager<br/>key: 論理名"]
        TM["TextureManager<br/>key: 正規化パス小文字"]
        EM["EffectManager<br/>key: 正規化パス小文字"]
    end
    subgraph Resource["Resource（shared_ptr で共有）"]
        MR["ModelResource<br/>VB/IB + Material配列 + 境界"]
        SR["ShaderResource<br/>VS + PS + InputLayout"]
        TR["TextureResource<br/>Texture + SRV"]
        ER["EffectResource<br/>JSON設定 + Texture共有参照"]
        MatR["MaterialResource<br/>CPU のみ・DX11 なし"]
    end
    subgraph Component["消費する Component"]
        MRen["ModelRenderer"]
        EEmit["EffectEmitter"]
        BC["BoxCollider / CapsuleCollider<br/>（境界の自動フィット）"]
    end

    MM --> MR
    SM --> SR
    TM --> TR
    EM --> ER
    ER --> TR
    MR -.->|vector で内包| MatR
    MR --> MRen
    MR --> BC
    SR --> MRen
    TR -->|材質ごとの画像として| MR
    ER --> EEmit
    SR --> EEmit
    EEmit -->|登録・描画を委譲| EM
```

ポイントは 2 つ。

1. **`ColliderManager` / `GameObjectManager` / `InputManager` / `SceneManager` は Resource 層に一切触らない。**
   Resource を持つのは `ModelManager` / `ShaderManager` / `TextureManager` / `EffectManager` / `AnimationManager` の 5 本
   （`AudioManager` の `SoundResource` は CPU のみ）。
2. `MaterialResource` はどの Manager にも管理されない。**`ModelResource` が `std::vector` で内包する**
   （`ModelResource.h:77`）。

---

## ColliderManager（`Source/Engine/Manager/ColliderManager/` — 101 / 388 行）

- **役割**: 全 `Collider` を非所有で集約し、1 フレーム内で
  「境界同期 → Broad Phase → Narrow Phase → 押し戻し → Enter / Stay / Exit 通知」を固定順で実行する。
  レイキャストと任意 2 者の重なり判定も提供する。
- **公開 API**
  - `static ColliderManager& Instance()`
  - `void Update()`
  - `void AddCollider(Collider*)` / `void RemoveCollider(Collider*)` / `void Clear() noexcept`
  - `bool Overlaps(Collider* first, Collider* second)`
  - `using RaycastFilter = std::function<bool(const Collider&)>`
  - `bool Raycast(const Vector3& origin, const Vector3& direction, float maxDistance,
    LayerMask queryMask, Collision::RaycastHit& hit,
    const Collider* ignoredCollider = nullptr, const RaycastFilter& filter = nullptr)`
  - `size_t GetColliderCount() const noexcept`
- **保持するもの**（すべて非所有 / 値メンバ、**Resource なし**）
  - `std::vector<Component::Collider*> m_colliders`（`ColliderManager.h:147`）
  - `CollisionPairSet m_previousPairs`（前フレームの接触ペア。Enter / Exit 判定用）
  - `Collision::CollisionDetector m_collisionDetector` / `Collision::CollisionSolver m_collisionSolver`
    （**値で所有**。どちらも状態を持たない計算器）
- **登録 / 解除**: `Collider::Init()` が `AddCollider(this)`（`Collider.cpp:26`）、
  `Collider::Uninit()` が `RemoveCollider(this)`（`Collider.cpp:40`）。
  重複登録は `IsRegistered()` の線形検索で防ぐ。
- **アセット**: 読み込まない。
- 判定アルゴリズムの詳細は → [07 衝突判定](07_衝突判定.md)

---

## EffectManager（`Source/Engine/Manager/EffectManager/` — 142 / 668 行）

- **役割**: JSON定義から`EffectResource`をロードして共有し、実行中Emitterの状態・CPU粒子・描画用GPU資源も集約する。
- **公開 API**: `Instance()` / `Load(path)` / `Get(path)` / `Contains(path)` /
  `Unload(path)` / `Clear()` / `GetCount()` / `GetLastError()`に加え、Emitter向けの
  `RegisterEmitter` / `ReleaseEmitter` / `Play` / `Stop` / `SetOverrides` / `Update` / `DrawEmitter`、持ち主の居ない粒子の `SpawnBurst` / `SpawnStreak` / `DrawLoose` / `ClearLoose` / `GetLooseParticleCount`（`ade523d`）。
- **キャッシュ**: `std::unordered_map<std::wstring, std::shared_ptr<EffectResource>>`。
  既存ファイルは実パスへ解決し、キーは小文字化する。
- **依存**: `EffectResource::Load()` が`TextureManager`経由でTextureを共有する。
  したがって`Game::Uninit()`では`TextureManager::Clear()`より先にEffectManagerを消去する。
- **実行中状態**: handleは`uint64_t`。各EmitterはComponent・Transformの非所有参照、共有Resource、上書き値、
  最大4096個の粒子と乱数器を保持する。Componentの`Init` / `Uninit`が登録・解除する。
- **更新**: `Game::Update`がScene更新後に`Update(deltaTime)`を呼ぶ。
  Burstは`Play()`時に一度発生、Continuousは指定間隔ごとに発生する。`Stop()`後も既存粒子は寿命まで進む。
  各粒子は毎フレーム`Velocity += Acceleration * dt`のあと`Position += Velocity * dt`で進む。
- **発生位置**: `EmitterState::Spawn`が`SpawnBox`（Ownerローカル空間）内の点を軸ごとに一様抽選し、
  `Vector3::Transform(offset, OwnerTransform->GetMatrix())`でワールドへ移す。
  `SpawnBox`が全0なら従来どおりOwnerの位置1点から発生する。発生後の粒子はワールド座標に固定される。
- **上書きの反映**: `SetOverrides()`はResourceの既定値へ上書き値を適用し直すだけで、既存粒子は消さない。
  そのため毎フレーム呼んで発生範囲を動かしてもよい（前作の GhostVision が使っていた）。
- **描画**: `EffectEmitter`のTransparentパスから`DrawEmitter()`を呼ぶ。
  共有動的頂点バッファ、両面ビルボード用RasterizerState、ShaderManager経由の内蔵Shaderを使う。
  同一Emitter内ではビュー空間の奥から手前へ粒子を描く。
- **持ち主の居ない粒子**（`ade523d`）: 発生口の Component を置かずに、ある所へ一度だけ出す粒子（警備兵の銃の火花・銃口の光・弾の筋）。定義（`EffectResource`）ごとに `LooseState`（粒子の並びと乱数器）を持つ。
  - `SpawnBurst(resource, position, up)`: 定義の `burstCount` だけ（定義の上限まで）、`position` から出す。発生箱と速さは、+Y を `up` へ回した向き（`MakeUpBasis`）で抽選する（面から跳ね返る向き・撃つ向き）。
  - `SpawnStreak(resource, from, to)`: `from` と `to` を結ぶ 1 枚の帯（真ん中に置き、伸ばす向きと長さの半分を持たせる）。動かない。太さ・色・寿命は定義の値。
  - `Update` が発生口の粒子と一緒に動かし（帯は動かさない）、寿命の切れた物を消す。`DrawLoose()` は、Scene が置く描くだけの Component（`Engine::Component::LooseEffectLayer`。半透明の段）から呼ばれ、反射のプローブを撮る時と影を描く時は描かない（一瞬の光を写し込まない）。`ClearLoose()` は `GameScene::OnBuild` / `OnDestroyed` と `Clear()` が呼ぶ。
  - 描く時は、発生口の粒子と同じ `DrawParticles`（カメラから遠い順に並べ替え、選んだ合成で描く）を使う。粒子ごとに伸ばす向き（帯は出した時に決め、`stretch` のある粒子は毎回「速さ × stretch」）と明るさ（`intensity`）を頂点へ載せる（→ [08](08_描画とシェーダー.md)）。
- `Clear()`は登録、持ち主の居ない粒子、動的VB、RasterizerState、Shader/Textureへの共有参照を解放し、Rendererより先に呼ぶ。

---

## GameObjectManager（`Source/Engine/Manager/GameObjectManager/` — 52 / 52 行）

- **役割**: Scene が所有する `GameObject` を非所有で一覧化し、一括で Update / LateUpdate / Draw する。
  **登録順が更新順・描画順になる**ため、Scene の生成順がそのまま反映される。
- **公開 API**
  - `static GameObjectManager& Instance()`
  - `void Update(float deltaTime)` / `void LateUpdate(float deltaTime)` / `void Draw()`
  - `void Draw(filter)`: 絞り込みが true を返す物だけを、`Draw()` と同じ順（不透明 → 半透明）で描く（反射のプローブを撮る時に、動かない物だけを描く）。
    `DrawShadowCasters(filter)` は不透明だけ
  - `void AddGameObject(GameObject*)` / `void RemoveGameObject(GameObject*)` / `void ClearGameObjects()`
    （3 つともヘッダ内 inline 実装）
- **保持するもの**: `std::vector<GameObject*> m_gameObjects`（`GameObjectManager.h:65`、**非所有**）。
  所有権は Scene の `unique_ptr`。
- **登録 / 解除**: `GameObject` のコンストラクタ / デストラクタから自動（`GameObject.cpp:14, 62`）。
  `AddGameObject` は `std::find` で重複を弾く。
- **注意**: `Update` / `Draw` は `GameScene` 経由（`GameScene.cpp:633, 638`）だが、
  **`LateUpdate` は `Game::Update` から直接呼ばれる**（`Game.cpp:70`）。Scene を経由しない。
- `Draw()` の 2 パス分割は → [03 描画フェーズ](03_処理の流れ.md#描画フェーズgamedrawgamecpp55-69)

---

## InputManager（`Source/Engine/Manager/InputManager/` — 93 / 240 行）

- **役割**: `DirectInput` の生バッファを、1 フレーム単位の Pressed / Triggered / Released と
  押下継続時間へ変換する。加えてカーソル捕捉（`ClipCursor`）、端での中央再配置、ImGui へのマウス入力切替を管理する。
- **公開 API**
  - `enum MouseButton { LEFT, RIGHT, CENTER }`
  - `static InputManager& Instance()` / `void Update()`
  - キー: `bool IsKeyPressed(int keyCode)` / `IsKeyTriggered(int)` / `IsKeyReleased(int)` /
    `DWORD GetKeyHoldTime(int)` / `DWORD GetKeyLastHoldTime(int)`
  - マウスボタン: `IsMousePressed(MouseButton)` / `IsMouseTriggered` / `IsMouseReleased` /
    `GetMouseHoldTime` / `GetMouseLastHoldTime`
  - マウス座標: `int GetMouseX() / GetMouseY()`、`int GetMouseDeltaX() / GetMouseDeltaY() noexcept`、ホイール `int GetMouseWheel() const noexcept`（このフレームの回転量。奥へ回すと正。`c9a1c9d`）
  - カーソル: `void SetMouseLocked(bool) noexcept` / `bool IsMouseLocked() const noexcept`
  - 実際の入力を止める: `void SetDeviceInputBlocked(bool) noexcept` / `bool IsDeviceInputBlocked() const noexcept`。止めている間はキー・マウスボタンを押していない扱いにし、マウスの移動量も捨てる（止めた時にマウスの取り込みも解く）。自己検証（`SelfTest`）とステージの検査（`StageCheck`）が、手で触った入力を結果へ混ぜないために使う
- **保持するもの**（**動的コンテナを使わない唯一の Manager**）
  - `struct KeyInfo { bool isPressed; bool wasPressed; DWORD pressStartTime;
    DWORD pressDuration; DWORD lastHoldTime; }`（`InputManager.h:23-29`）
  - `KeyInfo m_keys[256]{}` / `KeyInfo m_mouseButtons[8]{}`（実使用は 3）/ `bool m_isMouseLocked` /
    `bool m_ignoreNextMouseDelta`（マウスを捕まえた・放した直後の 1 フレームの移動量を捨てる）
- **`Update()` はフレーム 1 回厳守**（`InputManager.cpp:143` にコメント）。
  2 回呼ぶと `Triggered` / `Released` が失われる。
- **設計意図 / 注意点**
  - `Update()` 冒頭で `Application::GetWindowHandle()` と `GetForegroundWindow()` を比較し、
    フォーカスを失ったら自動でカーソルロックを解除する（`InputManager.cpp:146-152`）。Alt + Tab 対策。
  - DirectInput の状態取得後、カーソル捕捉中にクライアント領域端から 32 px 以内へ来たら中央へ戻す。
    **この時、相対移動量は捨てない。** 移動量は DirectInput が機器から直接読む相対値で、カーソルを置き直しても変わらない
    （一定の速さでマウスを動かし続けて測ると、置き直したフレームも次のフレームも、ほかのフレームと同じ値だった）。
    以前は、端へ着いたフレームと次のフレームの移動量を捨てていて、視点を回し続けると、端へ着くたびに視点が 2 フレーム止まっていた（第 68 段階で直した）。
  - 時刻源は `GetTickCount()`（`InputManager.cpp:172`）。
  - キー系は `keyCode < 0 || >= 256` を範囲外として `false` / `0` を返す。
    **マウス系は範囲チェックなし**（enum 前提）。
  - `SetMouseLocked(true)` は前景でないと no-op。`GetClientRect` → `ClientToScreen` で
    画面座標へ変換してから `ClipCursor` し、カーソルを非表示にして中央へ置く。解除時は `ClipCursor(nullptr)` と
    表示復帰を行う。切替時には `ImGuiSystem::SetMouseInputEnabled` を呼び、捕捉中だけ ImGui のマウス入力を止める
    （`InputManager.cpp:250-298`）。カーソル表示は `ShowCursor` の内部カウンタを目的の状態まで回す実装
    （`InputManager.cpp:91-101`）。
  - `keyCode` は DirectInput の `DIK_*` 定数。
- **被参照**: `PlayerController` / `PlayerCamera`

---

## AnimationManager（`Source/Engine/Manager/AnimationManager/` — 52 / 77 行）

- **役割**: 骨で動かすモデル（`SkinnedModelResource`）と、その動き（`AnimationClipResource`）を、ファイルパスをキーに共有する。
  同じキャラクターが何体いても、メッシュ・骨・キーの読み込みは 1 回で済む。
- **公開 API**: `Instance()` / `LoadModel(path)` / `LoadClip(path)`（どちらも失敗時は `nullptr`、理由は `GetLastError()`）/
  `Clear()` / `GetModelCount()` / `GetClipCount()` /
  `GetLoadedClips()`（読み込み済みのクリップを全て返す。順は決まっていない。シーンエディタの「モーション」の窓が、確かめるモーションの一覧に使う）
- **キャッシュ**: `m_models` と `m_clips` の 2 つの `unordered_map<wstring, shared_ptr<...>>`。キーは `MakeResourceKey`（ほかの Manager と同じ）。
- **依存**: `SkinnedModelResource` / `AnimationClipResource` / `Utility/ResourcePath/ResourcePath`
- **被参照**: `SkinnedModelRenderer::Init`（`LoadModel`）、`CharacterPrefabs.cpp` の `LoadMotion` と `CreateCharacterPreview`（`LoadClip`）、`Game::Uninit`（`Clear`）
- **設計意図 / 注意点**: スキンモデルは材質の画像を `TextureManager` 経由で共有するので、`Game::Uninit` では `TextureManager` より先に `Clear()` する。
  重複回避は読み込み前のキーの 1 段だけ（`TextureManager` と同じ）。

## ModelManager（`Source/Engine/Manager/ModelManager/` — 58 / 132 行）

- **役割**: 正規化済みファイルパスをキーに `ModelResource` をキャッシュし、
  同一モデルのファイルの再読み込みと GPU バッファ再作成を防ぐ。
- **公開 API**
  - `static ModelManager& Instance()`
  - `std::shared_ptr<Resource::ModelResource> Load(const std::filesystem::path&)`
  - `std::shared_ptr<Resource::ModelResource> Get(const std::filesystem::path&) const`
  - `std::shared_ptr<Resource::ModelResource> CreateFromMeshData(name, vertices, indices)`:
    プログラムで作った頂点・インデックスからモデルを作り、`name` を管理キーにして共有する（同じ名前が既にあればそれを返す）。
    名前はファイルでなくてよい（`Generated/...` のように付ける）。`Clear()` でファイルのモデルと一緒に解放される。
    今は呼び出し元が無い（人型の足元の丸い影の円盤が使っていたが、第 69 段階で外した）
  - `bool Contains(const std::filesystem::path&) const`
  - `void Unload(const std::filesystem::path&)` / `void Clear() noexcept`
  - `std::size_t GetCount() const noexcept` / `const std::string& GetLastError() const noexcept`
- **キャッシュ**

  ```cpp
  std::unordered_map<std::wstring, std::shared_ptr<Resource::ModelResource>> m_models; // .h:45
  std::string m_lastError;                                                             // .h:46
  ```

  キー型は **`std::wstring`**（`std::string` ではない）。
  `CreateKey()` は共通の `Engine::MakeResourceKey`（`Utility/ResourcePath/ResourcePath`）を呼ぶ。下のパス解決の結果を `wstring` にし、
  全文字を `std::towlower` で小文字化する。モデル・テクスチャ・エフェクト・音の 4 つの Manager が同じ関数を使う
  （以前は 3 つの Manager に同じ関数が複写され、音だけ実在確認と読み替えをしていなかった）。

- **パス解決の 3 段フォールバック**（`ResourcePath.cpp` の `ResolvePathForKey`）
  1. `exists(filePath)` なら `weakly_canonical(filePath)`
  2. 相対パスなら `current_path() / "PortfolioGame" / filePath` を試す
     （**ソリューション直下から起動した場合の救済**）
  3. どちらも無ければ `absolute(filePath).lexically_normal()`（`Get` / `Unload` とキーを一致させるため）
- **重複回避は 2 段**（`ModelManager.cpp:52-76`）
  1. `Load()` 冒頭、**ロード前パス**のキーで検索。ヒットしたら即 return（ファイルの読み込みと GPU 生成をスキップ）
  2. `ModelResource::Load()` 成功後、**Resource が解決した実在パス** `model->GetFilePath()` から
     `resolvedKey` を作り直して再検索。ヒットすれば新規 Resource を捨てて既存を返す
- **`Unload` は `erase` のみ。** 利用側が `shared_ptr` を持っていれば GPU リソースは延命される
  （`ModelManager.cpp:103` のコメント）。
- **呼び出し元**: `ModelRenderer::SetModel`（`ModelRenderer.cpp:166`）
- **読み込まれる実パス**（Manager 自身はリテラルを持たない。すべて `GameScene.cpp` 由来）
  - `Assets/Models/SampleCube.obj`（隠れ場所・物陰の箱・目標地点、`GameScene.cpp` の `PlayerModelPath`）
  - `Assets/Stage/SciFiKit/` + 部品名 + `.fbx`（`StagePrefabs.cpp` の `AddSciFiKitModel` / `CreateSciFiKitPiece`）。
    ステージでは `WallAstra_Straight_Flat` / `WallAstra_Straight_Flat_Window` / `TopSimple_Straight` / `Platform_Metal` /
    `Column_Round` / `Prop_Crate3` の 6 種。以前の `Assets/BuildingKit/FBX/` は読まなくなった

---

## ShaderManager（`Source/Engine/Manager/ShaderManager/` — 52 / 60 行）

- **役割**: `ShaderResource` を**用途別の任意名キー**で管理し、同一 HLSL の重複コンパイルを防ぐ。
  同じファイルでも入力レイアウトが違い得るため、キーは呼び出し側が決める（`ShaderManager.h:23-24`）。
- **公開 API**
  - `static ShaderManager& Instance()`
  - `std::shared_ptr<Resource::ShaderResource> Load(const std::string& key,
    const std::filesystem::path& filePath,
    const std::vector<D3D11_INPUT_ELEMENT_DESC>& inputElements,
    const std::string& vertexEntryPoint = "VSMain",
    const std::string& pixelEntryPoint = "PSMain")`
  - `std::shared_ptr<Resource::ShaderResource> Get(const std::string& key) const`
  - `void Unload(const std::string& key)` / `void Clear() noexcept`
  - `const std::string& GetLastError() const noexcept`
- **`Contains()` と `GetCount()` は存在しない**（Model / TextureManager との API 差分）。
- **キャッシュ**: `std::unordered_map<std::string, std::shared_ptr<ShaderResource>> m_shaders`。
  キーは**ファイルパスではなく論理名**で、パス正規化は一切しない。
- **重複回避**: `Load()` 冒頭で `find(key)` がヒットしたら、
  **引数の `filePath` / `inputElements` / エントリポイントを無視して既存を返す**（`ShaderManager.cpp:28-31`）。
  同じキーに別ファイルを渡しても黙って無視されるので、キーの付け方に注意する。

### キーと HLSL の対応（実質的なシェーダープリセット表）

**C++ 側に集中管理されたレジストリテーブルは存在しない。**
キーとパスは各利用側の無名 namespace に `constexpr const char*` として分散定義されている。

| キー | HLSL | 定義位置 | 入力レイアウト |
| --- | --- | --- | --- |
| `__engine_builtin_model_lit` | `Shaders/Builtin/ModelLit.hlsl` | `ModelRenderer.cpp:25-26` | `ModelResource::GetInputLayout()` |
| `__engine_builtin_model_skinned` | `Shaders/Builtin/ModelSkinned.hlsl` | `SkinnedModelRenderer.cpp` | `SkinnedModelResource::GetInputLayout()`（POSITION / NORMAL / TEXCOORD / BLENDINDICES / BLENDWEIGHT） |
| `__engine_builtin_effect_billboard` | `Shaders/Builtin/EffectBillboard.hlsl` | `EffectManager.cpp` | `EffectVertex`（POSITION / TEXCOORD0-2 / COLOR0） |

命名規約は **Engine 予約が `__engine_builtin_*`、Game 側が `__game_*`**（衝突回避）。
現在 Game 側のシェーダーはない（前作の GhostVision・裾揺れ用 4 本は `d7dae21` で削除）。

### 壊れたキャッシュの自己修復パターン

`ShaderManager` の利用側だけにある定型。コンパイル失敗した Resource がキャッシュに残り続けるのを防ぐ。

```cpp
auto cached = ShaderManager::Instance().Get(Key);
if (cached && !cached->IsLoaded()) {
    ShaderManager::Instance().Unload(Key);
}
auto shader = ShaderManager::Instance().Load(Key, Path, layout);
```

`ModelRenderer::EnsureDefaultShader`（`ModelRenderer.cpp:363-375`）。

---

## TextureManager（`Source/Engine/Manager/TextureManager/` — 84 / 110 行）

- **役割**: 正規化済みファイルパスをキーに `TextureResource` をキャッシュし、
  同一画像のデコードと GPU 転送を防ぐ。**`ModelManager` と対称な設計。**
- **公開 API**: `ModelManager` と同一構成
  （`Instance` / `Load` / `Get` / `Contains` / `Unload` / `Clear` / `GetCount` / `GetLastError`）
- **キャッシュ**: `std::unordered_map<std::wstring, std::shared_ptr<TextureResource>> m_textures`。
  キー生成ロジックは `ModelManager` と同一。
  ただし、値の画像（`TextureColorSpace::Linear`）で読んだ物は、キーの終わりに `|linear` の印を付けて、色として読んだ同じファイルと分ける。
  印を付けるのは `CreateKey(filePath, colorSpace)` の 1 か所で、`Load` / `Get` / `Contains` / `Unload` はどれも同じ `colorSpace`（既定は sRGB）を受けて同じキーで探す
  （`aa16424`、2026-12-15。それまで `Get` / `Contains` / `Unload` は印を付けずに探していて、Linear で読んだ画像を見つけられなかった。呼んでいる所は無く、実害は出ていなかった）。
- **重複回避は 1 段のみ**（`ModelManager` との差分）。
  ロード前パスのキーで find してヒットなら即 return。成功後は解決済みパスのキーで `emplace` するが、
  **再チェックはしない**（`TextureManager.cpp:44-61`）。
- **呼び出し元**: `ModelResource`（材質の画像）、Game 側の `PlayerDamageScreen::Init`（`PlayerDamageScreen.cpp:89`。体力が減った時に画面へ重ねる血しぶきの画像。`de0277d`、2026-11-20）
- **読み込まれる実パス**
  - `Assets/Texture/blood.png`（`PlayerDamageScreen` が、ファイルか変換後の `.dds` がある時だけ読む。読んだ画像の SRV を `PostProcessRenderer::SetScreenEffectTexture` へ渡す。→ [08](08_描画とシェーダー.md)「画面全体へ掛ける効果」）
  - `Assets/Stage/SciFiKit/Textures/` の色の画像（モデルの材質が指す物を `ModelResource` が読む）。
    以前の `Assets/BuildingKit/FBX/Textures/colormap.png` は読まなくなった
  - 未使用: `Ground.png` / `BuildingKit/Textures/variation-a.png` /
    `Effects/Textures/SoftDot.png`（警備兵の銃の粒子 `BulletTrail.json` / `MuzzleFlash.json` / `BulletSparks.json` と、未使用の `SampleBurst.json` が参照）

---

## SceneManager（`Source/Game/Manager/SceneManager/` — 78 / 183 行）

- **役割**: 現在の Scene を**唯一の所有者として 1 つだけ** `unique_ptr` で保持し、
  更新境界（次フレーム冒頭）で安全に次 Scene へ切り替える。`SceneType` → 具象 Scene のファクトリを内包。
  切り替えの前に暗転を挟み、作った後に黒から戻す（企画書「画面の切り替わり」。`476db3b`）。
- `NoiseManager`・`NavigationManager`・`CalloutManager` とともに **`Game::Manager` 名前空間**にある（Engine ではなくゲーム側の都合なので）。
- **公開 API**
  - `static SceneManager& Instance()`
  - `void Init()` / `void Update(float deltaTime)` / `void Draw()` / `void Uninit()`
  - `void ChangeScene(Scene::SceneType newSceneType, SceneTransition transition = SceneTransition::Fade)`（`Immediate` は暗転を挟まない）
  - `void QuitWithFade()`（暗転してから `WM_CLOSE`。タイトル画面の EXIT）/ `bool IsFadingOut() const noexcept`
  - `Engine::Scene::SceneBase* GetCurrentScene() const`
- **保持するもの**
  - `std::unique_ptr<Engine::Scene::SceneBase> m_currentScene`（`SceneManager.h:45`、
    **8 本中唯一の排他所有**）
  - `Scene::SceneType m_nextScene = SceneType::None`（`None` = 切り替え要求なし）
  - 暗転: `m_fadePhase`（`None`・`Out` 黒くしていく・`In` 黒から戻す）、`m_fadeAmount`（黒さ 0〜1）、`m_fadeTarget`（黒くしきった時に切り替える Scene）、`m_quitAfterFade`
- **切り替えプロトコル**（`SceneManager.cpp:22-48`）
  1. `ChangeScene(type)` は暗転を始めるだけ（`m_fadeTarget` に覚えて `Out`。`Immediate` は `m_nextScene` に書くだけ）。**その場では何も破棄しない**
     暗転は `Update` の中で `ApplyPendingSceneChange` の後に進め（`UpdateFade`。0.35 秒で黒く、1 フレームに 1/30 秒まで）、黒くしきったら `m_nextScene` に書いて `In` にする（`QuitWithFade` の時は `WM_CLOSE` を送り、`In` にする。閉じるのをやめた時に、黒いまま確認の窓を覆わないように。`b9fcaff`）。
     黒から戻る途中にもう一度呼ばれたら、今の黒さから黒くしていく。
  2. 次フレームの `Update()` 冒頭で `m_nextScene != None` を見て、
     現 Scene `Uninit()` → `CreateScene()`（`unique_ptr` 代入で旧 Scene が破棄）→ 新 Scene `Init()` →
     `m_nextScene = None`
  3. 暗転を進め（`In` なら 0.45 秒で黒から戻す）、その後 `m_currentScene->Update(deltaTime)`
  4. 暗転は `Init` で `GameUI::SetTopLayer` へ渡した `DrawFade` が、ゲームUIの一番上（前面の描画先）に黒い四角を描く（黒さは SmoothStep で曲げる）。`Uninit` で外す。

  現在 Scene の `Update` 中に自分自身を破棄する事故を防ぐための遅延切り替え（`SceneManager.cpp:25`）。
  複数回呼ばれた場合は**最後の指定が採用される**。
- **ファクトリの実装状況**（`CreateScene`、`SceneManager.cpp:201-222`）

  | `SceneType` | 生成 |
  | --- | --- |
  | `None` | 切り替え要求なしを表す番兵 |
  | `Title` | `std::make_unique<Scene::TitleScene>()`（`ecd09d7`） |
  | `Game` | `std::make_unique<Scene::GameScene>()` |
  | `Clear` | `std::make_unique<Scene::ClearScene>()`（`71fa35e`。クリア画面） |
  | `Ending` | **コメントアウト（未実装）** |

  初期シーンは `Init()` で決める。ふだんは `SceneType::Title`、診断（`GameScene::IsDiagnosticRunRequested()`）を頼まれた時は `SceneType::Game`（`SceneManager.cpp:33-44`）。
- **`ChangeScene` の外部呼び出しは `TitleScreen::Decide`（GAME START）と `PauseMenu::Decide`（RESTART・QUIT）と `StageResultOverlay`（倒れた時のメニューの RETRY・TITLE を決めた時の `Decide`、クリアして間を置いた時の `UpdateCleared` で `Clear`）と `ClearScreen::Decide`（RETRY・TITLE）の 4 つ**（どれも暗転を挟む。ほかにエディタの作り直し `DocumentScene.cpp:481` は `Immediate`）。

---

## AudioManager（`Source/Engine/Manager/AudioManager/` — 125 / 252 行）

- **役割**: XAudio2 で効果音を鳴らす。鳴らしたら放っておけばよく、鳴り終わったボイスは `Update` で破棄する。
  環境音のように繰り返す音は `PlayLoop` で鳴らし、返った番号を `Stop` へ渡して止める（止めるまで鳴り続ける）。
  音声デバイスが無いなどで初期化できなくても、エラーを残して音なしで続ける。
- **公開 API**: `bool Init()` / `void Uninit() noexcept` / `void Update()` /
  `shared_ptr<SoundResource> Load(path)`（同じファイルは一度だけ読む）/
  `bool Play(sound, volume = 1, category = Effects)`（0〜1 にクランプ。実際に鳴らし始めたら true）/
  `bool PlayPanned(sound, volume, pan, category = Effects)`（Play と同じく 1 回鳴らし、左右へ振り分ける。pan は −1 左〜0 真ん中〜1 右。範囲の外は端へ、数でない値は 0）/
  `uint64_t PlayLoop(sound, volume = 1, category = Effects)`（止めるまで繰り返す。止めるための番号（1 以上）を返し、鳴らせなければ 0）/
  `void Stop(id) noexcept`（その番号のボイスを止めて破棄。鳴り終わった・知らない・0 の番号なら何もしない）/
  `SetMuted(bool)` / `IsMuted()` / `IsAvailable()` / `SetVolumes(全体, 効果音, 環境音)` / `GetMasterVolume()` / `GetEffectsVolume()` / `GetAmbienceVolume()` /
  `GetPlayRequestCount()` / `GetPlayedCount()` / `GetActiveVoiceCount()` / `GetLastError()`
- **音の種類**（`SoundCategory`。`f015fa4`）: `Effects`（効果音。足音・銃声・メニューの音など）と `Ambience`（環境音と BGM）。鳴らす時に渡し、その種類の音量を掛ける。
- **再生**（`Play` / `PlayLoop`。どちらも `StartVoice`）: 要求回数を数えてから、消音中・未初期化・未読み込みなら何もせず false（0）。
  そうでなければ `CreateSourceVoice(SoundResource の fmt)` → `SubmitSourceBuffer(data, END_OF_STREAM。繰り返す音は LoopCount = XAUDIO2_LOOP_INFINITE)` → `SetVolume(volume × 種類の音量)` → `Start`。
  ボイスには 1 から順に番号を振り、鳴らす時の大きさ（種類の音量を掛ける前）と種類と一緒に覚える。形式はボイスごとなので、サンプリングレートやチャンネル数の違う音が混ざってもよい。
  **再生中は `SoundResource` の `shared_ptr` をボイスと一緒に保持**し、波形が先に解放されないようにする。
- **左右の振り分け**（`PlayPanned` → `ApplyPan`）: `Start` の前に `SetOutputMatrix` で、元の 1 チャンネルを出力の 0 番（左）と 1 番（右）へ
  `cos(θ)`・`sin(θ)`（θ = (pan + 1) × π / 4）の大きさで送る。左右の大きさの 2 乗の和が 1 なので、どの向きでも聞こえる大きさがそろう（真ん中は左右とも約 0.71）。
  3 番目より先の出力（5.1 の中央・後ろなど）へは送らない。出力のチャンネル数は `Init` で `GetVoiceDetails` から覚える。
  元の音がステレオの時・出力がモノラルの時は振り分けず、`Play` と同じに鳴る。`Play` と `PlayLoop` は振り分けない（XAudio2 の既定の行列のまま）。
- **片付け**（`Update`）: `GetState` で `BuffersQueued == 0`（鳴り終わった）のボイスだけを `DestroyVoice` する。繰り返す音は鳴り終わらないので、`Stop` されるか `Uninit`・消音まで残る。
- **消音**（`SetMuted`）: true にすると鳴っているボイスを全て止めて破棄し、マスターボイスの音量も 0 にする。
  **`Init` より前に呼んでもよく**、`Game::Init` は `--mute`・`--selftest`・`--stagecheck` のどれかが起動引数にあれば `Init` の前に消音する
  （一度も鳴らさないことを保証するため）。消音中も `Play` の要求回数は数えるので、自己検証で「鳴らそうとしたが鳴らしていない」を確かめられる。
- **音量**（`SetVolumes`）: 遊ぶ人が設定画面で決める全体・効果音・環境音の音量（0〜1。範囲の外は端へ、数でない値は 1）。
  全体はマスターボイスの音量にするので、鳴っている音にもすぐ効く。効果音と環境音は、その種類の音を鳴らす時の大きさへ掛け（`CategoryVolume`）、変わった時は鳴っているボイスにも掛け直す（`ApplyCategoryVolumes`。繰り返す環境音もすぐ従う）。
  マスターボイスの音量は `ApplyMasterVolume` が「消音なら 0、でなければ全体の音量」で決めるので、**消音の指定が最優先**。
  `Game.cpp` の `ApplyUserSettings` が毎フレーム `UserSettings` の値を渡す。
- **リンク**: `#pragma comment(lib, "xaudio2.lib")`（Windows SDK の XAudio2 2.9。外部ライブラリは増やしていない）。
- **COM**: `main.cpp` の `CoInitializeEx(COINIT_MULTITHREADED)` の後で `Init` される。
- **解放順**: `Game::Uninit` で `SceneManager::Uninit` の後に `Uninit`（Scene のコンポーネントが音を持たなくなってから）。
- **鳴らす所と音のファイル**（`1aa1f3b`、2026-12-11 の時点。メニューの音のほかは Game 側の Component が `Init` で `Load` し、`Uninit` で `shared_ptr` を手放す。足音と環境音のほかは、ファイルが無ければ読まずに、鳴らさないまま動く）

  | 鳴らす所 | ファイル（`Assets/Sounds/`） | いつ | 大きさ |
  | --- | --- | --- | --- |
  | `PlayerFootsteps::LateUpdate`（`15a1b97`。見た目が無い時は `Update`） | 歩きは `Footstep_Player_Walk_1`〜`_5.wav`、走りは `Footstep_Player_Run_1`〜`_4.wav`（裸足。鳴らすたびに前と違う 1 本を `SoundVariations` で選ぶ） | 見た目の足が床に着いたフレーム（`CharacterFigure::GetFootContactCount` が増えた時。見た目が無い時だけ、歩き 0.5 秒・走り 0.3 秒・しゃがみ 0.6 秒ごと） | 歩き 0.5・走り 1.0・しゃがみ歩き 0.15 |
  | `EnemyFootsteps::LateUpdate`（`PlayPanned`） | 歩きは `Footstep_Enemy_Walk_1`〜`_5.wav`、走りは `Footstep_Enemy_Run_1`〜`_5.wav`（革靴。同じく前と違う 1 本） | 鬼の見た目の足が床に着いたフレーム。主人公から聞こえる距離（600）の内だけ。眠り中は鳴らさない | 歩き 0.5・走り 0.9 × (1 − 距離 / 600)²。左右はカメラから見た向き |
  | `PlayerTranquilizer::Fire`（`606502d`） | `SleepGun.wav` | 麻酔銃を撃った時 | `shotVolume` 0.7 |
  | `EnemyGun::Fire`（`8d15579`） | `ShotSubMachineGun.wav` | 警備兵が 1 発撃つたび | `shotVolume` 0.8 |
  | `EnemyGun::PlayMagazineSounds`（`80a6b89`。`LateUpdate` と `StartReload` から呼ぶ） | `RemoveSubMachineGun.wav` / `SetSubMachineGun.wav` | 弾倉を替える進み具合が 0.19 の所（モーションで左手が弾倉を抜き始める）/ 0.48 の所（差し込み終える） | 同じ `shotVolume` |
  | `PlayerDamageScreen::LateUpdate`（`de0277d`） | `Hit.wav` | 主人公が撃たれた次のフレーム | `hitVolume` 0.8 × ダメージの大きさ（0.5〜1） |
  | `EnemyController::UpdateCollapseSound`（`88f607d`。`Update` から呼ぶ） | `EnemyCollapse.wav` | 警備兵が麻酔で眠ってから 1.36 秒（倒れるモーションで膝が床に着く）と 2.24 秒（手と胸が床に着く）。眠り 1 回に 1 回ずつ | 膝は `collapseVolume` 0.8 × 0.5、体は 0.8 |
  | `StageAmbience::Init`（`7312920`。`PlayLoop`、種類は `Ambience`（`4086a7d`）） | `Ambience_Facility.wav` | `GameScene` にいる間ずっと（`Uninit` で `Stop`。一時停止中も鳴る） | 0.1（`GameScene.cpp` の `AmbienceVolume`。2026-12-15 に 0.6 から 0.4、さらに 0.1 へ下げた） |
  | `MenuSounds::PlayMove` / `PlayConfirm`（`1aa1f3b`） | `UI_Move.wav`（どちらも同じ音。`f1d733f`） | メニュー（`MenuList`）と設定画面で、選びが変わった時（設定画面・一時停止を ESC で戻る時も。`78afeae`） / 決めた時。鳴らす時に毎回 `Load` から受け取る | 0.6（どちらも） |
  | `MenuSounds::PlayChange`（`b803baf`） | `UI_Change.wav` | 設定画面で値（選択肢・入り切り・スライダーの刻み）が変わった時。スライダーのドラッグでは鳴らさない | 0.6 |

  大きさはコードの初期値（調整値。→ [10](10_ゲームメカニクス.md)）。同じ音を続けて鳴らすと、鳴らすたびに別のボイスを作る（連射の銃声は重なって鳴る）。
  元の音（ElevenLabs で作った WAV）からゲームの WAV を作る道具は `Tools/import_sounds.py`（→ [01](01_プロジェクト概要.md)）。

## NoiseManager（`Source/Game/Manager/NoiseManager/` — 48 / 50 行）

- **役割**: ゲーム内の物音を、聞こえる鬼へ渡すための受け渡し場所。**実際の音は鳴らさない**（音は `AudioManager`）。
  物音は位置と届く半径だけを持ち、**水平距離が半径以内**の鬼が聞こえたことにする。初版は壁で遮らない。
- **公開 API**: `BeginFrame()` / `Clear()` / `Emit(position, radius)`（半径 0 以下と非有限は無視）/
  `bool FindNearestAudible(listener, outPosition)`（届く物音のうち、いちばん近い発生位置）/ `GetCurrentNoises()`
- **2 フレームだけ聞こえる**: `GameScene::Update` の冒頭の `BeginFrame()` で、今のフレームの物音を「1 つ前」へ移し、それより古いものを捨てる。
  `FindNearestAudible` は今と 1 つ前の両方を調べる。足音（`Update` で出す）は同じフレームの鬼の `Update` で聞こえ、
  `LateUpdate` で出した物音（麻酔銃の発射音・着弾音、警備兵の銃声（`EnemyGun::Fire`。半径 700。`8d15579`）、自己検証など）も次のフレームの鬼の `Update` で聞こえる。
- `GameScene::OnBuild` / `OnDestroyed` で `Clear()` し、前の Scene の物音を持ち越さない。

## NavigationManager（`Source/Game/Manager/NavigationManager/` — 66 / 127 行）

- **役割**: 警備兵が経路を引くための、今のステージのナビゲーションメッシュを 1 つ持つ（`NoiseManager` と同じ形のシングルトン）。詳しくは → [14 経路探索](14_経路探索.md)。
- **公開 API**: `Build()` / `RebuildIfChanged()` / `Clear()` / `HasMesh()` / `GetMesh()` / `GetRegions()` / `GetCoverPoints()` / `FindPath(from, to, outPoints)` / `GetLastBuildStats()` / `GetBuildCount()` / `DrawGizmos()`
- **物陰の候補点**（`17c8f7a`）: 部屋分けの後に、メッシュの縁から物陰の候補点（`Engine::Navigation::NavMeshCoverPoints`。値は `NavMeshCoverSettings` の初期値）も作り直し、`Clear()` で捨てる。ログに物陰の候補の数も出す。警備兵が物陰で撃ち合う時に読む。ギズモでは、メッシュの表示を入れた時に、候補点（低い物陰は黄緑・高い物陰は青）と守る向き・身を出す点への線も描く（→ [14](14_経路探索.md)）。
- **部屋と出入口**（`9579073`）: 組み立てる・作り直すたびに、メッシュのマス目から出入口（狭い通り口）と部屋を見分けた `Engine::Navigation::NavMeshRegions` も作り直し（見分け方の値は `NavMeshRegionSettings` の初期値）、`Clear()` で捨てる。組み立てのログに部屋と部屋の出入口の数も出す。警備兵が出口を押さえる・回り込む・手分けして探す時に読む（→ [14](14_経路探索.md)・[09](09_ゲーム実装.md)）。ギズモでは、メッシュの表示を入れた時に、出入口の線（桃色の 2 本の線）と部屋の探す地点（紫の印）も描く。
- **作る・作り直す・捨てる**: `GameScene::OnBuild` の最後（全部置いた後）に `Build()`。エディタで止めたまま壁や箱を動かした時は、描画の準備（`RenderPreparation`）が影の焼き直しと同じ
  「動かない物の配置のしるし」の変化に気づき、次の `Game::Update` の始めが `RebuildIfChanged()` を呼び（`8b41495` までは描画の準備の中で呼んでいた）、当たり判定の置き方のしるしが組み立てた時と違えば組み立て直す。`OnBuild` の冒頭と `OnDestroyed` で `Clear()`。

## CalloutManager（`Source/Game/Manager/CalloutManager/` — 111 / 70 行）

- **役割**: 警備兵の声（内部の知らせ。**実際の音は鳴らさない**）を、届く仲間へ運ぶ「空気」の役（`205d3c9`、2026-11-22）。
  誰にも命令せず、何も決めない。声は叫んだ位置から**水平距離が半径以内**の仲間へ、決めた遅れの後に届く。
  **叫ぶのは警備兵**（`EnemyController`。`ed02c14`）: 自分の目で見て戦闘態勢になった時の発見の叫び（`Kind::Alert`、1 回）と、戦闘態勢で見えている間に間隔ごとに出す居場所の叫び（`Kind::Spotted`）。届く半径・遅れ・間隔は警備兵の調整値（`alertRadius` / `calloutDelay` / `spottedCalloutInterval`）。行き先の宣言（`Kind::Intent`。役・行き先・決めた時刻・入る向き、見失った後の名乗り）は、戦闘態勢・追跡で見えていない間の立ち位置を決めた警備兵と、全員が見失った後に名乗った警備兵が出す（`f94fb87`・`b99d378`）。見つからないの知らせ（`Kind::AllClear`）は、見失った後に最後に知った所を確かめた警備兵が、見つけられずに戦闘扱いを解く時に出す（`b99d378`・`3e5eb51`）。
  聞くのも警備兵で、`UpdateState` の始めの `HearCallouts` が `GetArrived()` を読み、自分の番号（`SpeakerId`）の声と、`Reaches` で届いていない声を飛ばす（→ [09](09_ゲーム実装.md)）。声で名乗る番号は、`GameScene::OnBuild` が置いた順に 1 から振る（`SetCalloutId`）。
- **公開 API**: `BeginFrame(deltaTime)` / `Clear()` / `Emit(callout, delaySeconds)`（`SentTime`・`ArriveTime` はここで決める。半径 0 以下と非有限は無視）/
  `GetArrived()`（このフレームに届いた声。叫んだ順）/ `static Reaches(callout, listenerPosition)`（半径の内側か。高さは見ない）/
  `GetNow()`（今の時刻）/ `GetEmittedCount()`（叫ばれた数。自己検証・調査用）/ `GetPending()`（届く途中の声）
- **声の形**（`Callout`）: 種類（`Kind::Alert` 発見の叫び / `Spotted` 居場所の叫び / `Intent` 行き先の宣言 / `AllClear` 見つからないの知らせ）、叫んだ警備兵の番号と位置、届く半径、
  叫んだ・届く時刻、主人公について知った位置・時刻・速さ、行き先の宣言（向かう所・役割・決めた時刻・入る向き、見失った後に名乗った最後に知った位置までの道のり `ClaimDistance`。負は名乗っていない）。
- **届いたフレームだけ読める**: `GameScene::Update` の冒頭（`NoiseManager::BeginFrame()` の後）の `BeginFrame(deltaTime)` で時刻を進め、
  前のフレームに届いた声を捨て、届く時刻になった声を叫んだ順のまま「このフレームに届いた声」へ移す。
  届いたかの距離は、叫んだ時の位置と、聞く側のそのフレームの始めの位置で測るので、警備兵の更新の順に左右されない（ヘッダーのコメントより）。
- **時刻**: このManagerがゲームの時間を数える（`BeginFrame` で進む。`Clear()` では戻さない）。警備兵の記憶（`EnemyMemory`）の「いつ知ったか」と、そこから広げる推定の半径もこの時刻で測る（`d543e95`・`31ae857`）。声は、送った側が見た時刻（`ObservedTime`）を運ぶ。
- `GameScene::OnBuild` / `OnDestroyed` と、自己検証の項目の始めで `Clear()` し、届く途中の声と届いた声を持ち越さない。

## FlashLightManager（`Source/Game/Manager/FlashLightManager/` — 45 / 63 行。`7073b1a`）

- **役割**: 一瞬だけ光る明かり（銃口の閃光など）の置き場所。点光源で、影は落とさない。警備兵の銃が撃つたびに置く（`EnemyGun::SpawnShotEffects`）。
- **公開 API**: `Add(position, color, intensity, range, seconds)`（色は sRGB の 0〜1 を受けてリニアへ直し、明るさを掛けて持つ。明るさ・距離・秒数が 0 以下・非有限なら置かない）/ `Update(deltaTime)` / `Clear()` / `AppendLightData(outLights)` / `GetCount()`
- **数**: 同時に 4 つまで（`MaxFlashes`。撃ち合いで重なっても、場所ごとの明かりの枠を食い尽くさない）。超える時はいちばん古い（もう暗くなった）物を捨てる。
- **時間**: `GameScene::Update` の冒頭の `Update(deltaTime)` で年を取らせ、決めた秒数を過ぎた物を消す。`GameScene::OnBuild` / `OnDestroyed` で `Clear()`。
- **渡し方**: `AppendLightData` が、明るさを残り時間の 2 乗（光った瞬間がいちばん明るく、素早く落ちる）で落とした `Engine::LocalLightData`（点光源。向き・縁は使わない。影なし）を足す。`RenderPreparation.cpp` の `SendLocalLights` が、場所ごとの明かり（`LocalLight`）より先に入れ（上限で切られない）、その分だけ遠い明かりから外す。反射のプローブを撮る時は入れない（`SendLocalLights(position, false)`。一瞬の光を写し込まない）。

## Resource 一覧

| Resource | ラップする DX11 オブジェクト | ローダ | 管理する Manager | コピー |
| --- | --- | --- | --- | --- |
| `ModelResource` | `ID3D11Buffer` × 2（VB / IB）をメッシュごと | **自前形式 `.pgmdl`**（変換ツールが Assimp 5.2.5 で FBX・OBJ から作る） | `ModelManager` | 削除 |
| `SkinnedModelResource` | `ID3D11Buffer` × 2（VB / IB）をメッシュごと + 材質ごとの `TextureResource`（共有） | **自前形式 `.pgskn`**（同上） | `AnimationManager` | 削除 |
| `AnimationClipResource` | **なし（CPU のみ）** | **自前形式 `.pganm`**（同上） | `AnimationManager` | 削除 |
| `ShaderResource` | `ID3D11VertexShader` / `ID3D11PixelShader` / `ID3D11InputLayout` | **`D3DCompile`（ランタイム）** | `ShaderManager` | 削除 |
| `TextureResource` | `ID3D11Resource` / `ID3D11ShaderResourceView` | **DirectXTK の WIC / DDS ローダ** | `TextureManager` | 削除 |
| `EffectResource` | DX11オブジェクトを直接所有せず、`TextureResource`を`shared_ptr`で共有 | **バージョン付きJSON + `TextureManager`** | `EffectManager` | 削除 |
| `MaterialResource` | **なし（CPU のみ）** | 変換後のファイルの材質から `ModelResource` が構築 | どの Manager も持たない | **可能** |
| `SoundResource` | **なし（CPU のみ。XAudio2 は再生中に波形を直接読む）** | **自前の RIFF / WAV（PCM）パーサ** | `AudioManager` | 可能（既定） |

## EffectResource（`Source/Engine/Resource/Effect/` — 113 / 274 行）

- **役割**: 1つのEmitter定義を読み込み、発生方式・粒子数・間隔・粒子属性範囲と共有Textureを保持する。
- **JSON**: `version: 1`を受け付け、`texture`、`blend`、`emission`、`particle`を検証する。
  寿命は正、サイズは非負、色はRGBA各成分0〜1、粒子上限は1〜4096。
  `particle.spawnBox`（`{min:[x,y,z], max:[x,y,z]}`、Ownerローカル）と
  `particle.acceleration`（`[x,y,z]`、ワールド）は**省略可能**。省略時はどちらも0で、versionは1のまま。
  `particle.stretch`（速さの向きに板を伸ばす秒数。板の長さは「速さ × この秒数」。0 以上。省略時 0 で伸ばさない）と `particle.intensity`（色に掛ける明るさ。0 以上。1 を超えると HDR の画像で光って見える。省略時 1）も**省略可能**（`ade523d`）。
- **上書き**: `EffectEmitterOverrides`は`BurstCount` / `EmissionInterval` / `Lifetime` / `SpawnBox` /
  `Velocity` / `StartSize` / `EndSize` / `StartColor` / `EndColor`を任意指定できる。
- **Texture**: 定義JSONからの相対パスを優先し、`TextureManager::Load()`で共有する。
- **失敗**: JSON不正、未対応version、定義またはTexture欠落、Textureロード失敗は`false`を返し、
  `GetLastError()`に日本語の原因を設定する。
- **所有関係**: Textureの所有権はTextureManagerと共有し、EffectResourceは`shared_ptr`参照を保持する。

---

## MaterialResource（`Source/Engine/Resource/Material/` — 54 / 29 行）

- **役割**: モデル表面の色・光沢・テクスチャ使用状態を保持する CPU 側のみのリソース。
  **4 Resource 中唯一 DX11 オブジェクトを何もラップしない。**
- **`struct MaterialData`（`MaterialResource.h:14-26`）** — HLSL の `cbuffer MaterialBuffer : register(CB_SLOT(CB_SLOT_MATERIAL))`（今は b2）
  と 1 対 1 のメモリレイアウト

  | オフセット | 型 | フィールド | 意味 |
  | --- | --- | --- | --- |
  | 0 | `Color` | `Ambient` | 環境光 |
  | 16 | `Color` | `Diffuse` | 拡散色。`.w` が不透明度 |
  | 32 | `Color` | `Specular` | 鏡面 |
  | 48 | `Color` | `Emission` | 自己発光 |
  | 64 | `float` | `Shininess` | 光沢 |
  | 68 | `int32_t` | `TextureEnabled` | テクスチャ有無（1 / 0） |
  | 72 | `float[2]` | `EffectHeightBounds` | `[0]` = メッシュローカル下端 Y、`[1]` = 高さ |
  | 80 | `Vector4` | `EffectParameters` | `x` = 進行度、`y` = 個体 seed、`z` = 掃引軸下端、`w` = 掃引軸長の逆数 |
  | 96 | `Vector4` | `Surface` | 物理ベースの表面の性質。`x` = 金属（既定 0）、`y` = 粗さ（既定 0.6）、`z` = 法線の画像の強さ、`w` = 遮蔽の画像の強さ（z・w は画像を使う時だけ効く。既定 1） |

  `sizeof(MaterialData) == 112`。`static_assert(sizeof(MaterialData) % 16 == 0)` で 16 バイト境界を保証
  （`MaterialResource.h:28`）。
  **`EffectHeightBounds` と `EffectParameters` は、元は 16 バイト境界用のパディングだった枠を
  前作の演出用に転用したもの**（`MaterialResource.h:21-22`）。現在それを読むシェーダーはない。
- **公開 API**: `MaterialResource() noexcept` / `explicit MaterialResource(const MaterialData&) noexcept` /
  `SetData` / `GetData` / `SetAmbient` / `SetDiffuse` / `SetSpecular` / `SetEmission` /
  `SetShininess` / `SetMetallic` / `SetRoughness` / `SetTextureEnabled(bool)` / `void Apply() const`。
  `SetTextureEnabled` は、`TextureEnabled` の色の画像のビット（`TextureDiffuseBit`）だけを立てる・下ろす（`6cdab1c`、2026-12-15。それまでは 1 / 0 を入れていて、法線などのビットも消える作りだった。呼ぶのは `SkinnedModelResource::Load` の 1 か所で、結果は変わらない）。
  `Ambient` / `Specular` / `Shininess` は、今どのシェーダーも読まない（光の計算は `Surface` の金属・粗さを使う）
- **既定値**（`MaterialResource.cpp:14-23`。モデル側に材質情報がなくても暗くなり過ぎない値）:
  `Ambient(0.25, 0.25, 0.25, 1)` / `Diffuse(0.85, 0.85, 0.85, 1)` / `Specular(0.1, 0.1, 0.1, 1)` /
  `Emission(0, 0, 0, 1)` / `Shininess = 16.0f` / `TextureEnabled = 0`
- **コピー可能**（他 4 Resource はコピー削除）。`std::vector<MaterialResource>` で保持できるようにするため。
- **注意**: `Apply()`（→ `Renderer::SetMaterial`）は**実質デッドコード**。
  実運用では `ModelRenderer::Draw` が `GetData()` のコピーを取り、
  `TextureEnabled` / `Diffuse.w *= m_opacity` / `EffectParameters` / `EffectHeightBounds` を
  差し込んでから `Renderer::SetMaterial` を直接呼ぶ（`ModelRenderer.cpp:126-138`）。
  **共有 `MaterialResource` は書き換えず、その描画だけへ個体値を渡す設計。**

---

## 自前形式のファイルと変換ツール（`Source/Engine/Resource/Model/AssetBinaryFormat.h` 538 行・`AssetBinaryLoader` 30 / 79 行・`Tools/AssetConverter/` 5 ファイル 1,531 行）

モデル・骨で動かすモデル・モーションは、**ゲームが Assimp を呼ばずに読める形へ、先に変換しておく**。
画像（PNG・JPG）も、**縮小画像付きの圧縮画像（DDS）へ先に変換しておく**（→ 下の「圧縮した画像」）。
以前は起動のたびに Assimp で FBX・OBJ を解析していた（Release で約 0.36 秒、Debug で約 2.0 秒。→ [最適化資料](../記録/最適化資料_記録.md)）。

| 役割 | 場所 | Assimp |
| --- | --- | --- |
| 変換ツール（書く側） | `Tools/AssetConverter/`（別プロジェクトのコンソール exe。`x64/<構成>/Tools/` へ出る） | **使う**（ここだけ） |
| ファイルの並びの決まり | `AssetBinaryFormat.h`（ツールとゲームの両方が include。標準ライブラリだけに頼る） | 使わない |
| ゲームが開く時の共通の手順 | `AssetBinaryLoader.h/.cpp`（`OpenConvertedAsset`） | 使わない |
| 画像の圧縮（書く側） | `Tools/AssetConverter/TextureConvert.h/.cpp`（**DirectXTex** を使う。→ [01](01_プロジェクト概要.md)「DirectXTex」） | 使わない |

### 圧縮した画像（`.dds`。`TextureConvert` と `TextureResource`）

| 項目 | 内容 |
| --- | --- |
| 名前 | 元の画像の名前 + `.dds`（例：`T_Trim_01_Normal.png` → `T_Trim_01_Normal.png.dds`）。元の画像の隣に出来る。git には入れない（`.gitignore`） |
| 形式 | 縮小画像を 1×1 まで全部持つ。名前の終わりが `_Normal` の物は **BC5**（赤と緑だけ。青はシェーダーが作り直す。→ [08](08_描画とシェーダー.md)「法線の画像」）、それ以外は **BC7**。色の画像も sRGB の印の無い `BC7_UNORM` で保存し、sRGB として読むかは、今までどおり読む側（`TextureColorSpace`）が決める |
| 縮小の仕方 | 箱フィルター（幅と高さが 2 のべきでない時は、なめらかに補う縮め方）。色の画像（`_Normal`・`_ORM` 以外）は、sRGB を解いて明るさの比で平均してから戻す。法線・ORM は値のまま平均する |
| ORM の粗さ（遠くの光のちらつき対策） | 組になる法線の画像（名前の `_ORM` を `_Normal` にした物。同じ大きさで 2 のべきの時だけ）があれば、**縮小画像の段ごとに、粗さ（G）を法線のばらつきに合わせて上げる**（Toksvig の方法。`AdjustRoughnessByNormal`）。法線を 1 つずつ長さ 1 へ直してから箱フィルターで縮め、各段の平均した法線の長さ L から `分散 = (1 − L) ÷ L`、`α = 粗さ²`（シェーダーの GGX と同じ）として `α'² = α² + 分散`、`粗さ' = √α'`。一番大きい段は変えない。法線の画像を縮めると細かな凹凸が平らに平均され、遠くで鏡のように鋭い光が残って画素ごとに点いたり消えたりするのを、ぼやけた光り方に置き換える。BC5 の法線は長さを持たないので、シェーダーでは出せず、変換の時に入れる |
| 圧縮の仕方 | BC7 は GPU（DirectCompute。`D3D11CreateDevice` で作ったデバイス）。GPU を使えない時は CPU の速い方法（`TEX_COMPRESS_BC7_QUICK`）。BC5 は CPU |
| 印 | DDS のヘッダー（`DDS_HEADER`）の使わない欄 `dwReserved1`（ファイルの先頭から 32 バイト目）へ、`CompressedTextureStamp`（`'PGTX'`・版 `CompressedTextureVersion`（今は 2）・元の画像の大きさ・更新日時・組になる法線の画像の大きさ・更新日時）を入れる。ゲームは、版と元の画像の分だけを比べる。決まりは `AssetBinaryFormat.h`（ツールとゲームで共通）。印を入れ終えるまでは `.dds.tmp` の名前で書く |
| 作り直す時 | 印が無い・版が違う・元の画像か、組になる法線の画像の大きさか更新日時が違う時（`CheckTexture`）。`--force` で全部。今の版より新しい版の物は上書きせず、失敗にする（モデルと同じ） |
| 圧縮しない画像 | 幅か高さが 4 の倍数でない物（BC の決まり）。失敗にはせず「注意」を出し、ゲームは PNG のまま読む |
| かかる時間 | 今の `Assets` の 40 枚（2048² が 18 枚など）を GPU（NVIDIA）で約 35 秒。作り直しが要らない時は約 40 ms |
| 大きさ | ファイルは PNG 約 44 MB に対して DDS 約 115 MB（PNG は画素を詰めて保存しているが、DDS は GPU がそのまま読める形のため）。GPU のメモリは、展開した画像（1 画素 4 バイト）の 1/4（BC7・BC5 は 1 画素 1 バイト） |
| 中身を Resource へ入れる | `ModelResource::Load` / `SkinnedModelResource::Load` / `AnimationClipResource::Load` | 使わない |

- **ファイルの名前**: 元のファイルの名前に拡張子を足す。呼び出し側が渡すパスは今までどおり元のファイル（`…/AlienSoldier.fbx`）で、
  読み込みの中で足した名前を開く。

  | 種類 | 拡張子 | 識別子 | いつ作るか（変換ツール） |
  | --- | --- | --- | --- |
  | 静的モデル | `.pgmdl` | `PGMD` | メッシュがあれば必ず（骨つきの小物を、動かさずに置く事があるため。収納箱・換気扇がそう） |
  | 骨で動かすモデル | `.pgskn` | `PGSK` | メッシュに骨があれば |
  | モーション | `.pganm` | `PGAN` | 骨の動きのあるアニメーションがあれば（最初の 1 本） |

- **共通のヘッダー**（`FileHeader`、32 バイト）: 識別子 / 版（`FormatVersion`。今は 3。1 → 2 はモーションに腰の回り方を足した時、2 → 3 は頂点に接線、材質に金属・粗さを足した時）/ ファイル全体の大きさ / 変換した時の元ファイルの大きさと更新日時。
  OBJ は、同じ名前の `.mtl` の大きさと日時も合わせて数える（材質だけ書き替えた時も古いと分かる）。
- **中身の並び**（数値はリトルエンディアン、文字列は「長さ `uint32_t` + 中身」）:
  - `.pgmdl`: 材質の数 →［`MaterialRecord` 80 バイト・色の画像の文字列］→ メッシュの数 →［`MeshRecord` 16 バイト・頂点 48 バイト × 数・インデックス `uint32_t` × 数］→ `BoundsRecord`
  - `.pgskn`: 骨の数 →［`BoneRecord` 108 バイト・骨の名前］→ 材質 → メッシュ（頂点は 80 バイト）→ `BoundsRecord`
  - 頂点の接線（`Tangent`、`float4`）: 変換ツールが `aiProcess_CalcTangentSpace` で作る。xyz は画像の横（U）が増える向き、
    w は縦（V）が増える向き（Assimp の従接線）が `法線 × 接線` と同じなら 1、逆なら −1（`CopyTangent`）。UV の無いメッシュは (1, 0, 0, 1)
  - 材質の金属・粗さ（`MaterialHasMetallic` / `MaterialHasRoughness`）: Assimp の `AI_MATKEY_METALLIC_FACTOR` / `ROUGHNESS_FACTOR`（OBJ の `.mtl` の `Pm` / `Pr`）がある時だけ
  - `.pganm`: `ClipRecord` 20 バイト（長さ・取り除いた進む量・取り除いた回る角度）・進むぶんを取り除いた骨の名前 → 回り方（キーの数・時刻・回った角度。回らない動きは 0 個）→ トラックの数 →［骨の名前・位置 / 回転 / 拡大率それぞれ「キーの数・時刻・値」］
- **頂点は GPU へ渡す並びのまま入っている。** `StaticVertexRecord` / `SkinnedVertexRecord` は `ModelVertex` / `SkinnedVertex` と同じ大きさ・同じ並び
  （`ModelResource.cpp` / `SkinnedModelResource.cpp` の `static_assert` で確かめる）。ゲームは読んだ中身を写さずに `CreateBuffer` へ渡す。
- **材質は「ファイルに書かれていた値だけ」を旗つきで持つ**（`MaterialFlags`）。書かれていない値は、ゲーム側の `MaterialResource` の既定値のまま。
  色の画像は、モデルファイルに書かれていた文字列をそのまま持ち、**実際のファイルはゲームが読み込む時に探す**（`Engine::FindTextureFile`。画像を後から差し替えられる）。
- **`BinaryWriter`**: バイト列をためて、`Save` で別の名前（`.tmp`）へ書いてから名前を変える（書いている途中で止まっても、半端なファイルを読ませない）。
- **`BinaryReader`**: ファイル全体を 1 回で読み、ヘッダーを確かめる（`OpenResult`: `Ok` / `CannotOpen` / `Broken` / `VersionMismatch`）。
  `Read` / `ReadArray` / `ReadString` / `ReadBlock` は、**中身が足りなければ false を返す**（壊れたファイルで落ちない。`ReadArray` は確保の前に大きさを確かめる）。
  `ReadBlock` は読んだ中身そのものを指すポインターを返す（頂点・インデックス用。写しを作らない）。
- **`OpenConvertedAsset`**（ゲーム側）: 実行フォルダ → `PortfolioGame/` の順に変換後のファイルを探して開く。失敗の理由を直し方つきで返す。

  | 状態 | エラー文 |
  | --- | --- |
  | 元のファイルも変換後のファイルも無い | `モデルファイルが見つかりません: …` |
  | 変換後のファイルだけ無い | `変換後のファイルがありません（ソリューションをビルドするか、AssetConverter で変換してください）: …` |
  | 版が違う | `変換後のファイルの形式の版が違います（ソリューションをビルドして、変換し直してください）: …` |
  | 短すぎる・種類が違う・途中で切れている・中身が足りない | `変換後のファイルが壊れています（消してから、ソリューションをビルドして変換し直してください）: …` |

  元のファイルが残っていて、大きさか日時が変換した時と違えば、**警告を出して読み続ける**
  （素材だけ差し替えてビルドし忘れた時に気づくため。配った先に元のファイルが無ければ、何も確かめない）。

### 変換ツール（`Tools/AssetConverter/` — `main.cpp` 211 行・`AssimpImport.h/.cpp` 30 / 835 行）

- **使い方**: `AssetConverter <Assets のフォルダ> [--force]`。フォルダの下の `.fbx` / `.obj` を名前の順に全部たどる。
- **変換するかの判断**（`CheckSource`）: 変換後のファイルの先頭 32 バイトだけを読み、「今の版で、今の元ファイルから作った物」が 1 つ以上あって、
  古い物が 1 つも無ければ飛ばす。全部が変換済みの時は約 30 ms（214 ファイル）。全部を変換すると約 1.5〜2 秒。
  **変換後のファイルの版が、変換ツールの `FormatVersion` より新しい時は、上書きせずに失敗にする**（`--force` でも。ビルドが失敗して
  「この変換ツールは古い。ソリューション全体をビルドし直す」と出る）。2026-11-17 に、作り直されなかった古い変換ツールが版 3 のファイルを
  版 2 で書き戻し、Release のゲームがステージを組めなかったため（原因は、確認用のビルドと中間ファイルを共有していた事。→ 下の「確認用のビルド」）。
- **確認用のビルド**（別の出力先へのビルド）: `-p:OutDir=...` と一緒に `-p:CheckBuildName=<名前>` を付ける。中間ファイルが `x64\<構成>-<名前>` に分かれる
  （両方の vcxproj）。付けないと、中間ファイルをふだんのビルドと共有し、Visual Studio がふだんのビルドを「済んでいる」と見なして作り直さない事がある。
- **Assimp の呼び方は、以前ゲームが起動時に行っていた物と同じ**（フラグ・値を取り出す順・計算を、3 つの `Load` から移した）。
  変える時は、見た目・動きが変わるので `FormatVersion` を上げて全部変換し直す。
- **1 つの元ファイルにつき**: まず頂点を加工せずに読んで中身を調べ（この読み方がモーションの読み方と同じなので、アニメーションがあればそのまま書く）、
  メッシュがあれば静的モデルとして読み直し、骨があれば骨で動かすモデルとしても読み直す。今回書かなかった種類の古いファイルは消す。OBJ は調べずに静的モデルだけ。
- **終了コード**: 1 つでも失敗したら 1（ビルドが止まる）。出力は、コンソールへはそのまま、ビルドの出力へはコンソールの文字コードへ直して出す。
- **ビルドへの組み込み**: `PortfolioGame.slnx` でゲームより先にビルドし、ゲームのビルド後の処理が、`Assets` を実行フォルダへ写す前に
  `$(OutDir)Tools\AssetConverter.exe "$(ProjectDir)Assets"` を呼ぶ（→ [01](01_プロジェクト概要.md)）。変換後のファイルは生成物なので `.gitignore` で外す。
- **Debug でも Release 版の Assimp（`assimp-vc143-mt`）を使う。** Debug 版と Release 版の Assimp は、同じ FBX から少し違う結果を返す
  （頂点のまとめ方とインデックスの並びが、64 ファイル中 6 ファイルで違った）。どちらの構成で変換しても同じバイト列になるようにそろえた（比べて確認済み）。
  DLL の境界を越えるのは C の型だけ（`Assimp::Importer` の `std::string` を受ける関数は inline）。
- **注意**: 素材だけを差し替えて、コードを変えずに Visual Studio で実行すると、ビルドが走らず変換されない事がある（上の警告で気づける）。
  その時はソリューションをビルドし直すか、`AssetConverter` を直接実行する。

---

## ModelResource（`Source/Engine/Resource/Model/` — 103 / 326 行）

- **役割**: 変換後のファイル（`.pgmdl`）から静的モデルを読み込み、描画用 GPU バッファ（VB / IB）・マテリアル配列・
  ローカル境界を保持する。GameObject の位置・透明度・テクスチャなど個体の状態は持たない。
  `CreateFromMeshData(name, vertices, indices)` は、プログラムで作った三角形リストから既定マテリアル 1 つのモデルを作る
  （インデックスが頂点数を超える・3 の倍数でない時は失敗）。GPU バッファの作成はファイルからの読み込みと同じ `AddMesh` を通る。
- **材質ごとの色の画像**（`GetDiffuseTexture(materialIndex)`）: モデルファイルの材質が色の画像を指していて、
  モデルと同じフォルダの `Textures/`（無ければモデルと同じフォルダ）に同じファイル名の画像があれば、`TextureManager` で読み込んで材質ごとに持つ
  （探し方はスキンモデルと同じ `Engine::FindTextureFile`（`Utility/ResourcePath/ResourcePath`）。ファイルに書かれたパスは作った環境の物なので、ファイル名だけを使う）。
  見つからない材質は `nullptr` で、知らせない（画像を同梱していないモデルもある）。材質の拡散色は変えない。
  部品ごとに違う画像を貼ったモデル（SF のモジュールキットは 1 つの部品に 2〜3 枚）のために足した。
- **色の画像に添える画像**（`GetCompanionTextures(materialIndex)` → `MaterialCompanionTextures { Normal, Orm, Emissive }`）:
  色の画像を読めた材質は、`LoadCompanionTextures` が、色の画像の名前から隣の画像を探して読む（`Engine::FindCompanionTexture`。
  `X_BaseColor.png` / `X_BaseColor_色.png` / `X_Diffuse.png` → `X_Normal.png`・`X_ORM.png`・`X_Emissive.png`）。法線と ORM は値の画像（`TextureColorSpace::Linear`）、
  発光は色の画像（sRGB）として読む。読めなかった時の警告には、ファイルの名前を入れる。
  名前の規則にしたのは、FBX の材質がこれらの画像を指していない（指していても一部だけ）ためと、後から画像を足した時に変換し直さずに済むため。
  `BindCompanionTextures(textures, useNormalMap, material)` が `t3`〜`t5` へ貼り（無い物は外す）、貼った画像のビット（`MaterialData::Texture*Bit`）を返す。
  `material` は、その描画へ送る材質の写し。**ORM を貼った時は金属・粗さを 1 に、発光の画像を貼った時は発光の色を白にする**（画像の値をそのまま使い、材質の値は倍率になる）。
  読み込む時に材質そのものを書き換えていた頃は、添える画像を貼らない描き方（`TextureRenderer` の画像で上書きした物）でも、全面が金属・白い発光で描かれた（今は当てはまる物が無い）。`GetMaterialCount()` も足した。
- **データ構造**

  ```cpp
  struct ModelVertex {                    // .h:18-22   sizeof = 32
      Vector3 Position;                   // offset  0
      Vector3 Normal;                     // offset 12
      Vector2 TexCoord;                   // offset 24
  };
  struct ModelMesh {                      // .h:25-30
      ComPtr<ID3D11Buffer> VertexBuffer;
      ComPtr<ID3D11Buffer> IndexBuffer;
      uint32_t IndexCount;
      uint32_t MaterialIndex;
  };
  struct ModelBounds { Vector3 Min, Max, Center, Size; };  // .h:33-38  Transform 適用前のローカル境界
  ```

  モデルファイルのメッシュ 1 つが 1 つの `ModelMesh`。両バッファは `D3D11_USAGE_IMMUTABLE`（`AddMesh`）で、作成後 CPU から書き換えない。
  `AddMesh` は頂点・インデックスをポインターと数で受け取る（変換後のファイルから読んだ中身を、写さずに渡すため）。
- **公開 API**
  - `bool Load(const std::filesystem::path&)` / `void Unload() noexcept`
  - `bool IsLoaded() const noexcept`（= `!m_meshes.empty()`）
  - `const std::filesystem::path& GetFilePath()` / `const std::string& GetLastError()`
  - `const std::vector<ModelMesh>& GetMeshes() const noexcept`
  - `bool HasBounds() const noexcept` / `const ModelBounds& GetBounds() const noexcept`
  - **`static const std::vector<D3D11_INPUT_ELEMENT_DESC>& GetInputLayout() noexcept`**
  - `const MaterialResource& GetMaterial(uint32_t materialIndex) const noexcept`
- **`GetInputLayout()`**（`ModelResource.cpp:267-279`、関数内 static。モデル系 3 種のシェーダーで共用）

  | セマンティクス | フォーマット | オフセット |
  | --- | --- | --- |
  | `POSITION` | `DXGI_FORMAT_R32G32B32_FLOAT` | 0 |
  | `NORMAL` | `DXGI_FORMAT_R32G32B32_FLOAT` | 12 |
  | `TEXCOORD` | `DXGI_FORMAT_R32G32_FLOAT` | 24 |

- **変換の時の Assimp のインポートフラグ**（`Tools/AssetConverter/AssimpImport.cpp` の `ConvertStaticModel`。以前は `ModelResource::Load` にあった）

  ```cpp
  aiProcess_Triangulate | aiProcess_GenSmoothNormals |
  aiProcess_JoinIdenticalVertices | aiProcess_ImproveCacheLocality |
  aiProcess_PreTransformVertices | aiProcess_ConvertToLeftHanded
  ```

  - `aiProcess_PreTransformVertices` でノード階層の変換を頂点へ焼き込む（アニメーションなしの静的モデル前提）
  - `aiProcess_ConvertToLeftHanded` で D3D の左手系へ変換
- **マテリアル**: 変換ツールが `aiGetMaterialColor` で `AI_MATKEY_COLOR_AMBIENT` / `_DIFFUSE` / `_SPECULAR` / `_EMISSIVE`、
  `aiGetMaterialFloatArray` で `AI_MATKEY_SHININESS`、`GetTexture(aiTextureType_DIFFUSE)` で色の画像のパスを取り、**取れた物だけ**旗を立てて書く。
  ゲームは、旗の立っている値だけを既定の `MaterialResource` へ上書きする。マテリアルが 0 件のモデルは、既定の 1 つが書かれている。
- **Load の流れ**
  1. `Unload()` で状態をリセット
  2. `Renderer::GetDevice()` が null → `"Rendererの初期化前にモデルを読み込もうとしました。"`
  3. `OpenConvertedAsset`（上の節）で `<パス>.pgmdl` を丸ごと読む。失敗はその節の表のエラー文
  4. `m_filePath` へ**元のファイル（FBX・OBJ）のパス**を入れる（`ModelManager` の管理キーと、材質の画像を探すフォルダに使う）
  5. 材質 → メッシュ → 境界の順に読む。途中で中身が足りなければ「壊れています」で失敗（読んだ分は `Unload`）
  6. メッシュごとに `AddMesh`。頂点か三角形が 0・GPU バッファに収まらない → `"モデルデータが空、またはGPUバッファへ収まらない大きさです。"`
  7. `m_meshes.empty()` → `"描画できるメッシュがモデル内にありません。"`
- **変換の時に弾く物**（変換ツールが失敗を出し、ビルドが止まる）: Assimp が読めない、三角形が 1 つも無いメッシュがある、
  描けるメッシュが無い、頂点が 1 つも無い。三角形以外の面（`face.mNumIndices != 3`）は飛ばす。
- **境界**: 全メッシュ全頂点の min / max を**変換ツールが求めて**ファイルへ書く。ゲームは `Min` / `Max` を読み、
  `Center = (Min + Max) * 0.5`、`Size = Max - Min` を作る。**Collider の自動フィットで使うため**。
  `CreateFromMeshData` で作ったモデルは、今までどおりその場で求める。
- **注意**: `Unload()` は `m_filePath` と `m_lastError` を**クリアしない**
  （`ShaderResource` / `TextureResource` はクリアする）。
  `GetMaterial()` は範囲外なら関数内 `static const MaterialResource` を返し、必ず有効な参照を返す。
- **被参照**: `ModelManager`（キャッシュ）、`ModelRenderer`（`shared_ptr` で保持）、
  `BoxCollider` / `CapsuleCollider`（`ModelBounds` からサイズ自動フィット）

---

## SkinnedModelResource（`Source/Engine/Resource/Model/` — 102 / 308 行）

- **役割**: 骨で動かすモデル（スキンメッシュ）。変換後のファイル（`.pgskn`）からメッシュ・骨の階層・頂点ごとの重み・材質を読み、GPU バッファを持つ。
  Assimp での解析（骨を並べる・重みを頂点ごとへ並べ替える）は、変換ツール（`AssimpImport.cpp` の `ConvertSkinnedModel`）が済ませてある。
  姿勢・再生時刻・透明度など個体ごとの状態は持たない（`Animator` と `SkinnedModelRenderer` が持つ）。
- **公開 API**: `Load(path)` / `Unload()` / `IsLoaded()` / `GetMeshes()`（`ModelMesh` を `ModelResource` と共用）/ `GetBounds()`（バインド姿勢）/
  `GetBones()` / `FindBone(name)`（無ければ -1）/ `GetMaterial(index)` / `GetMaterialCount()` / `GetDiffuseTexture(index)`（無ければ `nullptr`）/
  `GetCompanionTextures(index)`（法線・ORM・発光。静的モデルと同じ読み方）/
  `static GetInputLayout()` / `static constexpr MaxBoneCount = 128`
- **頂点**（`SkinnedVertex`、80 バイト）: `Position`（12）/ `Normal`（12）/ `TexCoord`（8）/ `Tangent`（16）/ `BoneIndices[4]`（`uint32_t`、16）/ `BoneWeights[4]`（16）。
  重みの合計は 1。どの骨にも付かない頂点は根（番号 0）へ重み 1 で付ける。
- **骨**（`SkeletonBone`）: `Name` / `Parent`（**親は必ず自分より前**。根は -1）/ バインド姿勢の `BindTranslation`・`BindRotation`・`BindScale`
  （親から見た値）/ `Offset`（メッシュの頂点を、バインド姿勢のその骨から見た座標へ移す行列。頂点を動かさない骨は単位行列）。
  **ファイルのノード階層を深さ優先でそのまま骨の一覧にする**（頂点を動かさないノードも、子を運ぶので含める）。Mixamo のモデルは 67 本（うち頂点を動かす骨 65 本）。
- **変換の時の設定**（変換ツール）: `AI_CONFIG_IMPORT_FBX_PRESERVE_PIVOTS = false`（軸の補正用の `$AssimpFbx$` ノードを作らせず、ノード 1 つを骨 1 本に対応させる）。
  フラグは `Triangulate | GenSmoothNormals | JoinIdenticalVertices | ImproveCacheLocality | LimitBoneWeights | ConvertToLeftHanded`。
  **静的モデルと違い `PreTransformVertices` を付けない**（階層を頂点へ焼き込むと骨と重みが消える）。`LimitBoneWeights` で 1 頂点 4 本までに絞る。
- **行列の流儀**（変換ツールの `CopyMatrixTransposed`）: Assimp は列ベクトルへ左から掛ける流儀、Engine（SimpleMath）は行ベクトルへ右から掛ける流儀なので、行列は転置して書き出す。
  合成の順も逆になる（Assimp: 親 × 子 → Engine: 子 × 親）。クォータニオンは成分をそのまま移す。ファイルの中は Engine の流儀（`_11 _12 … _44` の順）。
- **材質**: 色の画像（`aiTextureType_DIFFUSE`）を、モデルと同じフォルダの `Textures/` → モデルと同じフォルダ の順に、**ファイル名だけ**で探す
  （FBX に書かれているのは作った環境でのパス）。画像がある材質は拡散色を白にする。自己発光はファイルの値を使わない
  （発光用の画像を前提にした値が入っていて、そのまま足すと白く飛ぶ）。法線・スペキュラ・発光の画像は読まない。
- **依存**: `AssetBinaryFormat.h` / `AssetBinaryLoader` / `Renderer::GetDevice` / `TextureManager` / `MaterialResource` / `ModelResource.h`（`ModelMesh`・`ModelBounds`）
- **被参照**: `AnimationManager`（キャッシュ）、`SkinnedModelRenderer`・`Animator`（`shared_ptr` で保持）
- **設計意図 / 注意点**:
  - 骨の数が `MaxBoneCount`（= `Renderer::MaxBoneMatrices`、`static_assert` で一致を確認）を超えるモデルは読み込まない（変換ツールも同じ 128 で弾く）。
  - 読み込む時、骨の親が「-1 か、自分より前」になっていなければ、壊れたファイルとして失敗にする（姿勢の計算が、前から順に親の結果を使うため）。
  - `Offset` は骨ごとに 1 つ（最初に出てきたメッシュの値）。メッシュごとにノードの位置が違うモデルでは合わなくなる（Mixamo は全メッシュが同じノード）。
  - 頂点バッファは `IMMUTABLE`。頂点は頂点シェーダーで動かすので、CPU から書き替えない。

## AnimationClipResource（`Source/Engine/Resource/Animation/` — 85 / 179 行）

- **役割**: 1 本の動き（歩き・待機など）。モデルファイルの**最初のアニメーション**を、骨の名前ごとのキーとして持つ。
  読むのは変換後のファイル（`.pganm`）。キーを秒へ直す・その場で向きを変えるぶんと前へ進むぶんを取り除く、までを変換ツール（`ConvertAnimationClip`）が済ませてある。
  骨は名前で対応させるので、同じ骨格（同じ骨の名前と長さ）のモデルで共有できる。再生時刻や混ぜ具合は持たない（`Animator` が持つ）。
- **公開 API**: `Load(path)` / `Unload()` / `IsLoaded()` / `GetDuration()`（秒）/ `GetTracks()` /
  `Sample(trackIndex, time, translation, rotation, scale)` / `GetRootTravel()` / `GetRootTravelBone()` / `GetRootTurn()` / `FindTimeAtRootTurn(angle)`
- **トラック**（`AnimationTrack`）: `BoneName` と、位置・回転・拡大率のキー（時刻は秒の昇順、成分ごとに数が違ってよい）。
  時刻は `キーの刻み ÷ 1 秒あたりの刻み数`（ファイルに無ければ 30）。
- **`Sample`**: 時刻を挟む 2 つのキーを二分探索（`upper_bound`）で見つけ、位置・拡大率は `Lerp`、回転は `Slerp` で補間する。
  範囲の外は端のキーに丸める。**キーが無い成分は引数の値を変えない**（呼び出し側がバインド姿勢を入れておく）。
- **前へ進むぶんの除去**（変換ツールの `RemoveRootTravel`。変換の時に 1 回）: 最初と最後のキーの間で水平に一番大きく進む骨（人型なら腰）を探し、
  5 を超えて進んでいれば、その骨の位置キーから「時刻に比例して進むぶん」だけを引く。歩く時の左右の揺れと上下動は残り、
  最後のキーが最初のキーの位置へ戻るので、繰り返しても継ぎ目で飛ばない。引いた量（水平、モデルの単位）を `GetRootTravel()` で返す。
  **`長さ ÷ GetDuration()` がその動きの自然な速さ**で、移動速度に合わせた再生速度（足を滑らせない）の計算に使える。
  Mixamo で「In Place」に印を付けて落とすとこの距離が失われるので、付けずに落とす。
- **その場で向きを変えるぶんの除去**（変換ツールの `RemoveRootTurn`。前へ進むぶんより先に行う）: 親の側に動く骨が無いトラック（人型なら腰。`FindRootTrack`）の回転のキーから、
  親の上向きの軸（+Y）まわりのねじれの角度 `2 × atan2(y, w)`（`TwistAroundUp`。体を前へ倒した伏せの姿勢でも決まる）をキーごとに求め、隣のキーと半周以上飛ばないようにつなげる。
  最初と最後のキーで **60° 以上**回っていれば「その場で向きを変える動き（旋回）」とみなし、キーごとに **ねじれを全部打ち消す**（親の座標で −ねじれ だけ回したものを左から掛ける）。
  腰の位置のキーも、その時刻のねじれだけ逆に回す（体全体を、モデルの原点を通る上向きの軸まわりに回し戻すのと同じ）。最初から少し向いている素材も、体の前がモデルの前を向いた姿勢になる。
  打ち消した回り方（回転のキーの時刻ごとの、最初のキーから回った角度）と合計を書き、`GetRootTurn()`（ラジアン。Transform のヨーと同じく +X の側へ正）と
  `FindTimeAtRootTurn(angle)`（その角度まで回った時刻。最初にその角度へ届いたキーの間を割合で補う）で使う。
  60° 未満は何もしない（伏せる・起きる移り変わりは、体の向きは変えないが腰のねじれが約 37° 変わるので当たらないようにした）。
  腰の親（Mixamo の `RootNode`）は回っていない物とする。回らないモーション（待機・歩き・走り・眠り・プレイヤーの全モーション）は、版 1 の時と中身が 1 バイトも変わらない事を確かめた。
  その場で回る動きを使うのは警備兵の旋回（`CharacterFigure` → [09](09_ゲーム実装.md)）。
- **依存**: `Model/AssetBinaryFormat.h` / `Model/AssetBinaryLoader/AssetBinaryLoader`
- **被参照**: `AnimationManager`（キャッシュ）、`Animator`（`shared_ptr` で保持）

  実測（モデルの単位。モデルは背丈約 190 で、ゲームでは背丈 90 へ縮める）:

  | クリップ | 長さ（秒） | 1 周で進む距離 |
  | --- | --- | --- |
  | `AlienSoldier/Walking.fbx` | 1.033 | 187.8 |
  | `AlienSoldier/Running.fbx` | 0.667 | 362.4 |
  | `AlienSoldier/Crouch Walking.fbx` | 1.167 | 146.4 |
  | `GasMask/Walk With Rifle.fbx` | 3.367 | 425.9 |
  | `GasMask/Rifle Run Slow.fbx` | 0.867 | 200.0 |
  | `GasMask/Rifle Run Fast.fbx` | 0.667 | 284.7 |

  その場で向きを変える動き（取り除いた回る角度。左が負）:

  | クリップ | 長さ（秒） | 回る角度 | 回り方 |
  | --- | --- | --- | --- |
  | `GasMask/Rifle Turn Left 90.fbx`（Mixamo の Turn 90 Left） | 1.000 | −90.0° | ほぼ一定の速さ（0.5 秒で −44°）。右足 → 左足の順に踏み替える |
  | `GasMask/Rifle Turn Right 90.fbx`（Mixamo の Turn 90 Right） | 1.000 | +90.0° | 前半で速く回り（0.33 秒で 44°・0.57 秒で 71°）、後半はゆっくり。左足 → 右足の順に踏み替える |

  どちらも、取り除く前は体が約 55° 右を向いた所から回り始め（取り除くと 0°）、腰は最後に原点へ戻る（前へ進む量は 0）。
  始めと終わりの姿勢は同じ（90° 回しただけ）で、`Rifle Idle` と比べると、腰が 4 低く（94.9 / 98.8）、足幅が広い（左右の足首の間 約 55 / 約 38。モデルの単位）。

## ShaderResource（`Source/Engine/Resource/Shader/` — 48 / 394 行）

- **役割**: 1 つの HLSL ファイルから VS / PS をコンパイルし、入力レイアウトと合わせて
  3 点セットで保持する。個体の状態は持たず、複数の `ModelRenderer` から共有される。
- **保持するもの**: `ComPtr<ID3D11VertexShader> m_vertexShader` /
  `ComPtr<ID3D11PixelShader> m_pixelShader` / `ComPtr<ID3D11InputLayout> m_inputLayout` +
  パス・エントリポイント名・`m_lastError`。
  **`ID3DBlob` は保持しない**（生成後に破棄）。コンパイル結果は、実行フォルダの `Cache/Shaders` へ保存して、次の起動から読むだけにする
  （HLSL の中身から作ったハッシュを名前に入れる。→ [08 コンパイル結果の保存](08_描画とシェーダー.md)）。
- **`Bind()`**: 直前と同じシェーダーなら何もしない（`Renderer::IsShaderBound`）。影の地図へ描いている間は、ピクセルシェーダーを付けない（深度だけを書く）。
- **公開 API**
  - `bool Load(const std::filesystem::path& filePath,
    const std::vector<D3D11_INPUT_ELEMENT_DESC>& inputElements,
    const std::string& vertexEntryPoint = "VSMain",
    const std::string& pixelEntryPoint = "PSMain")`
  - `void Unload() noexcept` / `bool Bind() const noexcept` / `bool IsLoaded() const noexcept`
  - `const std::filesystem::path& GetFilePath()` / `const std::string& GetLastError()`
- **コンパイル方式**（詳細は → [08 描画とシェーダー](08_描画とシェーダー.md)）
  - `#pragma comment(lib, "d3dcompiler.lib")`（`ShaderResource.cpp:14`）
  - **`D3DCompileFromFile` ではなく `D3DCompile`** を使い、ファイルは `std::ifstream` で自前読み込み。
    理由は「Debug 用フラグとコンパイルエラーを一元管理する」（`ShaderResource.cpp:70`）
  - **UTF-8 BOM（EF BB BF）を明示的にスキップ**（`ShaderResource.cpp:105-111`）
  - フラグ: `D3DCOMPILE_ENABLE_STRICTNESS`、`_DEBUG` 時は
    `| D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION`
  - `pInclude = D3D_COMPILE_STANDARD_FILE_INCLUDE`（`ShaderResource.cpp:125`）。
    これが `#include "ModelLighting.hlsli"` を解決する
  - シェーダーモデルは **`vs_5_0` / `ps_5_0` をハードコード**（`ShaderResource.cpp:193, 185`）
- **`Load` の順序と失敗時の扱い**
  1. 冒頭で `Unload()`。途中失敗時に前回のシェーダーを使い続けないため
  2. `inputElements.empty()` → `"シェーダーの入力レイアウトが空です。"`
  3. VS コンパイル → `CreateVertexShader`
  4. **`CreateInputLayout` は VS の blob を使って検証する**（`ShaderResource.cpp:211-216`）。
     頂点レイアウトと HLSL の `VSInput` の不一致はここで失敗する
  5. PS コンパイル → `CreatePixelShader`
  6. **全段成功後にのみ** `std::move` でメンバへ移す（`ShaderResource.cpp:256-258`）。
     半端に読み込めた状態を作らない
- **`Bind()`**: `IASetInputLayout` / `VSSetShader` / `PSSetShader` の 3 段を同じ Resource へそろえる。
- **`IsLoaded()`**: VS・PS・InputLayout の **3 点すべて**が揃っているかどうか。
- **注意**: `ResolveShaderPath` は `weakly_canonical` を掛けない（`ShaderResource.cpp:32-33`）。
  `ModelResource` / `TextureResource` とパス解決の挙動が微妙に異なる。
- **被参照**: `ShaderManager`、`ModelRenderer`（`m_defaultShader` / `m_shaderOverride`）

---

## TextureResource（`Source/Engine/Resource/Texture/` — 49 / 233 行）

`Bind(0)` / `Unbind(0)` は、`t0` が直前と同じなら設定し直さない（`Renderer::IsTextureBound`。→ [08](08_描画とシェーダー.md)「1 回の描画を軽くする仕組み」）。

- **役割**: 画像ファイルから D3D11 テクスチャと SRV を作って保持する。
  個体の状態は持たず、`TextureManager` 経由で共有される。
- **保持するもの**: `ComPtr<ID3D11Resource> m_texture` /
  `ComPtr<ID3D11ShaderResourceView> m_shaderResourceView` / `m_width` / `m_height`
- **公開 API**
  - `bool Load(const std::filesystem::path&)` / `void Unload() noexcept`
  - `bool Bind(uint32_t slot = 0) const noexcept` / **`static void Unbind(uint32_t slot = 0) noexcept`**
  - `bool IsLoaded() const noexcept`（= SRV が非 null）
  - `GetFilePath()` / `GetLastError()` / `GetWidth()` / `GetHeight()` / `GetShaderResourceView()`
- **ローダは拡張子と、圧縮画像の有無で分岐**（`TextureResource::Load`）

  | 読む物 | 使う関数 |
  | --- | --- |
  | `.dds` を直に指定 | `DirectX::CreateDDSTextureFromFileEx`（`forceSRGB` は色の空間で決める） |
  | PNG / JPG など、**隣に変換ツールが作った圧縮画像（元の名前 + `.dds`）があり、今の版で今の元の画像から作った物** | 圧縮画像を `CreateDDSTextureFromFileEx` で読む（縮小画像は入っている）。色の画像は `forceSRGB = true` で `BC7_UNORM_SRGB` になる |
  | PNG / JPG など（圧縮画像が無い・古い・読めない） | `DirectX::CreateWICTextureFromFileEx`（`WIC_LOADER_FORCE_SRGB`）。`ID3D11DeviceContext*` を渡しているので、縮小画像を読み込み時に作る |

  圧縮画像の決まり（名前・どの元の画像から作ったかの印）は → 「自前形式のファイルと変換ツール」の「圧縮した画像」。
  元の画像が変換の後で変わっていたら（大きさか更新日時が印と違う）、警告を出して元の画像を読む。圧縮画像を読めなかった時も、警告を出して元の画像を読む。
  更新日時は、違いが 2 秒以内なら同じとみなす（`AssetBinary::IsSameSourceForLoading`。大きさは一致が要る。5 回目の全体デバッグで直した）。zip や FAT の USB メモリは更新日時を 2 秒刻みでしか残さないので、完全一致で比べていた頃は、PNG と DDS を一緒に配ると、配った先で全部の画像が PNG へ戻った（警告も画像の数だけ出る）。モデル・モーションの変換後のファイル（`AssetBinaryLoader.cpp`。こちらは違っていても警告だけで変換後を読む）も、同じ比べ方にした。変換ツールは、今までどおり完全一致で比べる（少しでも違えば作り直す）。
  元の画像が無く、圧縮画像だけがある時も読める（`ResolveTexturePath` は、どちらかがあれば見つかった事にする。配る時に PNG を入れなくてもよい）。
  画像を**探す側**も、圧縮画像だけで「ある」とする（`Engine::ExistsAsTexture`、`Utility/ResourcePath/ResourcePath`。モデルの材質の `FindTextureFile`・添える画像の `FindCompanionTexture`・粒子の定義の画像（`EffectResource.cpp` の `ResolveTexturePath`）が使う。5 回目の全体デバッグで直した）。それまでは、探す側が元の PNG そのものの有無だけを見ていたので、PNG を外すと、`TextureManager::Load` まで届かずに、モデルの材質の画像（色・法線・ORM・発光）と粒子が出なかった。
  **読み方は `TextureColorSpace` で選ぶ**: `Srgb`（既定。色の画像・発光。sRGB の形式で作り、シェーダーが読む時に GPU がリニアへ直す。→ [08 色の空間と HDR](08_描画とシェーダー.md)）/
  `Linear`（法線・ORM。WIC は `WIC_LOADER_IGNORE_SRGB`、DDS は `forceSRGB = false` で、値をそのまま読む）。
  `TextureManager::Load(path, colorSpace)` は、`Linear` の時は管理キーの終わりに `|linear` を付けて、同じファイルを色として読んだ物と分ける。
  **ゲームは DirectXTex を使っていない**（圧縮画像を作るのは変換ツール）。WIC を使うため `main.cpp:28` の `CoInitializeEx` が前提になる。
- **Load の検証**: device / context が null → `"Rendererの初期化前にテクスチャを読み込もうとしました。"`、
  パス不在 → `"テクスチャファイルが見つかりません: " + path`、
  `texture.As(&texture2D)` 失敗 → `"読み込んだ画像は2Dテクスチャではありません。"`。
  成功後 `GetDesc` から `m_width` / `m_height` を取る。
- **`Bind(slot)`**: `context->PSSetShaderResources(slot, 1, &srv)`。**PS 専用**（VS へはバインドしない）。
  **`Unbind(slot)`** は `static` で、null SRV を書いて前のテクスチャが次の物体へ残るのを防ぐ。
- **被参照**: `TextureManager`、`ModelResource`（材質ごとの画像を `shared_ptr` で保持）。
  実際のバインドは `ModelRenderer::Draw` / `SkinnedModelRenderer::Draw` がメッシュごとに `Bind(0)`（無ければ `Unbind(0)`）で行う。

---

## SoundResource（`Source/Engine/Resource/Sound/` — 40 / 110 行）

- **役割**: WAV（RIFF 形式の PCM）を読み、XAudio2 へそのまま渡せるフォーマット（fmt チャンク）と波形（data チャンク）を持つ。
- **公開 API**: `bool Load(path)` / `Unload()` / `IsLoaded()` / `const WAVEFORMATEX* GetFormat()` / `GetData()` / `GetFilePath()` / `GetLastError()`
- **読み方**: 先頭の `RIFF` / `WAVE` を確かめ、チャンクを順に読む（2 バイト境界にそろえる）。`fmt ` と `data` が無い、
  チャンクがファイルの外へはみ出す、PCM 以外（`wFormatTag != WAVE_FORMAT_PCM`）は失敗。
  PCM の fmt は `cbSize` が無いことがあるので、`WAVEFORMATEX` の大きさまで 0 で埋める。
- **パス**: 見つからなければ `current_path() / "PortfolioGame" / パス` も探す（他の Resource と同じ救済）。
- `Load` は最初に `Unload` するので、失敗した時に前回の音を使い続けない。

## この章の要点

- 新しいアセット種別を足すなら、`ModelManager` / `TextureManager` の対称な形
  （`Load` / `Get` / `Contains` / `Unload` / `Clear` / `GetCount` / `GetLastError` +
  `wstring` キー + 3 段パスフォールバック）を踏襲するのが一番安全。
- **`Game::Uninit()` の `Renderer::Dispose()` より前に `Clear()` を追加するのを忘れない。**
- シェーダーを足すときは、キーを `__engine_builtin_*` か `__game_*` で名付け、
  `Get` → `IsLoaded()` 確認 → 必要なら `Unload` → `Load` の自己修復パターンで書く。
- 個体ごとに変えたい描画パラメータは、共有 `MaterialResource` を書き換えず
  `MaterialData` のコピーへ差し込む（`ModelRenderer::Draw` の方式に合わせる）。
- Resource 層のエラーは例外を投げず `bool` + `GetLastError()` を返す。
  `Renderer::Init` も `bool` を返す（以前は例外を投げていた）。
