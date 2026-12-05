# 別の GameObject への参照の対策案（2026年12月5日）

対象は `new_develop` の `54a0540`（ソースは `0e7e898` から変わっていない）。
[構成の良い所と悪い所_2026-12-05](構成の良い所と悪い所_2026-12-05.md) の「悪 1」をどう直すかの案。まだ何も実装していない。
自分用の記録で、企画書と `docs/spec/` を置き換えない。パスは `PortfolioGame/Source` からの相対。

## 0. 結論

- **世代付きのハンドル**（授業資料の (a)）と、**消すのは予約にしてフレームの最後にまとめる**（(e)）を組み合わせる。
- 置き換えるのは**別の GameObject を指す参照だけ**。同じ GameObject の中のポインタは今のまま。
- 「警備兵の全員」のような一覧は、配線で渡すのをやめ、**各自が名簿に載る**形にする。
- 今すぐは要らない。実行中に 1 体だけ消す機能を入れると決めた時に入れる。それまでは前提をコメントとアサートで明記する。

## 1. 今の状態

### 1.1 危ない参照

| 持つ側 | メンバー | 指す先 | 外す関数 |
| --- | --- | --- | --- |
| EnemyController | `std::vector<EnemyController*> m_allies`（`EnemyController.h:468`） | 仲間の警備兵全員 | 無い |
| EnemyMover | `m_allies`（`EnemyMover.h:128`。上の配列へのポインタ） | 同上 | ― |
| PlayerHiding | `m_spots`・`m_watchers`（`PlayerHiding.h:64-65`） | 隠れ場所・全警備兵の視界 | 無い |
| StageFlow | `m_player`・`m_playerController`・`m_playerHiding`・`m_playerHealth`・`m_enemies`（`StageFlow.h:69-73`） | 主人公の 4 つ・全警備兵 | 無い |
| EnemyVision | `m_target`・`m_targetPosture`・`m_targetHiding`（`EnemyVision.h:129-131`） | 主人公 | ― |
| EnemyGun | `m_target`・`m_targetPosture`・`m_targetHealth`（`EnemyGun.h:129-131`） | 主人公 | ― |
| 主人公の 5 つ ⇄ PlayerCamera | コンストラクタと setter で受けた物（`CharacterPrefabs.cpp:329-387`） | 互いに | ― |
| GameScene | `m_camera`・`m_player`・`m_diagnostics`・`m_pauseMenu`（`GameScene.h:57-60`） | 自分が置いた物 | `m_pauseMenu` だけ戻していない |
| SelfTest | `Targets`・`EnemyRefs`（`SelfTest.h:41-69`） | 主人公の 10 個・警備兵ごとに 4 個など | ― |

警備兵どうしの `m_allies` は、N 体で N×(N−1) 本になる（`GameScene.cpp:138-144`）。

### 1.2 今落ちない理由

- GameObject が減るのは `DocumentScene::Uninit` の中だけ（`DocumentScene.cpp:70-72`）。リトライもエディタの「消す」も Scene ごと作り直す。
- 作った逆順に壊し、各 Component の `Uninit` は相手に触らない。
- `GameObject` のデストラクタは `GameObjectManager` の一覧から自分を外す（`GameObject.cpp:58-62`）。Collider は、外れる時に `ColliderManager` がほかの Collider の接触情報から自分を消す（`ColliderManager.cpp:173-190`）。この 2 つは今でも安全。

### 1.3 前提が崩れた時に最初に当たる所

警備兵を 1 体だけ消すと、次のフレームで `EnemyController.cpp:669-670`（`m_allies`）、`EnemyControllerCover.cpp:117-119`、`EnemyMover.cpp:418, 447` が消えた警備兵を読む。
続いて `PlayerHiding.cpp:144`（`m_watchers`）、`StageFlow.cpp:77, 138`（`m_enemies`）。
Update の途中で消すと、`GameObjectManager` の範囲 for（`GameObjectManager.cpp` の 6 か所）も壊れる。

## 2. 手法の比較

| 手法 | 中身 | 採るか | 理由 |
| --- | --- | --- | --- |
| A：世代付きハンドル | 「名簿の番号＋世代」を持ち、使う直前に生きているかを聞く | **採る** | 持ち主は Scene の `unique_ptr` のまま変えずに済む。確かめは配列を引いて数を比べるだけ |
| B：消える時に知らせて一覧から外す | 消える側が、自分を指す相手に「外して」と伝える | 採らない | 外す処理の付け忘れがそのまま事故になる。消える側が「誰に指されているか」を知る必要があり、逆向きの依存が増える |
| C：`weak_ptr` | GameObject を `shared_ptr` で持つ | 採らない | 持ち主が 1 人という今の良い所が崩れ、誰が最後に手放すか分からなくなる。使うたびに数の増減がかかる |
| D：消すのは予約にする | `Destroy()` は印だけ。フレームの最後にまとめて消す | **採る（A と組で）** | Update の途中で一覧が変わらなくなる。D だけでは、次のフレームへ持ち越したポインタは守れない |

## 3. 採る案

### 3.1 名簿に番号と世代を持たせる（Engine）

`GameObjectManager` に、今の一覧とは別に「枠の表」を足す。

```cpp
// 案。名前は仮。
struct ObjectHandle {
	uint32_t Index = UINT32_MAX;
	uint32_t Generation = 0;
};

class GameObjectManager {
	// 今のまま：更新・描画の順に並んだ一覧（作った順）。
	std::vector<GameObject*> m_gameObjects;
	// 足す：ハンドルを引く表。
	struct Slot { GameObject* Object = nullptr; uint32_t Generation = 0; };
	std::vector<Slot> m_slots;
	std::vector<uint32_t> m_freeSlots;
public:
	ObjectHandle Register(GameObject* object);	// コンストラクタから
	void Unregister(ObjectHandle handle);		// デストラクタから。世代を 1 つ進めて枠を返す
	GameObject* Resolve(ObjectHandle handle) const;	// 世代が合わなければ nullptr
};
```

- `m_gameObjects` は残す。`GameObjectManager.h` のコメントのとおり、登録順が Component の更新順になっているので、枠の表で回すと順が変わる。
- GameObject は自分の `ObjectHandle` を持つ（`GetHandle()`）。
- 枠は使い回すが、世代が違うので古いハンドルは別の物を指さない。
- `Resolve` は配列を 1 回引いて数を比べるだけ。map は要らない。

### 3.2 Component への参照は「持ち主のハンドル＋ポインタ」の組

```cpp
// 案。名前は仮。
template <class T>
class ComponentRef {
public:
	ComponentRef() = default;
	explicit ComponentRef(T* component);	// component->GetOwner()->GetHandle() を控える
	T* Get() const;		// 持ち主が生きていて、消す予約もされていなければ component、でなければ nullptr
	explicit operator bool() const { return Get() != nullptr; }
private:
	ObjectHandle m_owner;
	T* m_component = nullptr;
};
```

- 使う側：`if (PlayerHealth* health = m_targetHealth.Get()) { health->ApplyDamage(damage, shooter); }`
- 持ち主が生きていれば Component も生きている、という事に頼る。今は `RemoveComponent<T>` の呼び出しが 0 なので成り立つ。Component を 1 つだけ外す処理を足すなら、Component にも世代が要る。
- `Get()` で取ったポインタは、そのフレームの中だけで使う。メンバーに控えない。

### 3.3 消すのは予約にする（Engine と Scene）

1. `GameObject::Destroy()` は印を付けるだけ。
2. 印の付いた物は、`GameObjectManager` の Update・LateUpdate・Draw で飛ばす。`ComponentRef::Get()` も `nullptr` を返す。
3. フレームの最後に、Scene がまとめて消す。今の 1 フレームの順（`Game.cpp:228-298`）なら、`GameObjectManager::LateUpdate` の後、`AudioManager::Update` の前後に `SceneManager` → `DocumentScene::FlushDestroyed()` を足す。
4. `FlushDestroyed()` は `m_objects` から印の付いた物を `erase` する。デストラクタが今までどおり Component の `Uninit`、一覧からの削除、Collider の掃除を行う。

- 所有は `DocumentScene::m_objects` のまま。`GameObjectManager` は消さない（索引のまま）。
- `m_objects` は作った順を保つ（`erase` で詰める）。破棄順の決まり（逆順）は、Scene を丸ごと壊す時だけの物になる。
- エディタの「消す」は今のまま（記録を消して作り直し）でよい。

### 3.4 「全員の一覧」は、各自が名簿に載る（Game）

`m_allies`・`m_watchers`・`m_enemies`・`m_spots` は、ハンドルの配列に置き換えるより、配線で渡すのをやめる。

- 警備兵の名簿（例：`Game/Manager` に `EnemyRoster`）を作る。`EnemyController` が `Init` で自分を載せ、`Uninit` で外れる。`ColliderManager` と同じ、登録と解除の対。
- 隠れ場所も同じ形（`HidingSpot` が自分を載せる）。
- 使う側は、使う時に名簿へ問い合わせる。名簿は `ComponentRef` か、`Uninit` で外れる生ポインタを持つ（3.3 で予約にすれば、Uninit はフレームの最後なので、フレームの中では有効）。
- これで次の配線が要らなくなる：`AddAlly`（`GameScene.cpp:138-144`）、`AddWatcher`（`:131`）、`AddHidingSpot`（`:113`、`:267-273`）、`StageFlow::AddEnemy`（`StagePrefabs.cpp:316-318`）。警備兵を増やしても配線は増えない。
- `EnemyController` は仲間の眠りを `m_noticedSleepCounts`（`m_allies` と同じ並び）で覚えている。名簿に変えると並びが変わりうるので、覚え方を「相手のハンドル → 数」に変える。
- 仲間の状態は声の掲示板（`SpeakerId`）でも受けているので、眠りに気付く処理を声へ寄せる手もある（今は 2 つの経路で受けている）。

### 3.5 変えない所

- 同じ GameObject の中の生ポインタ（Engine の 10 個、PlayerCover → PlayerController など）。寿命が同じで、逆順に `Uninit` されるので、壊れた番地を読まない。
- エディタの名前での引き直し（`SceneEditor.cpp:827-838`）。名前はマップの記録と結び付いているので、ハンドルに変える理由が無い。
- 掲示板（NoiseManager・CalloutManager・FlashLightManager）。値だけで既に安全。

## 4. 置き換えの対象と順

| 順 | 対象 | 今 | 変えた後 |
| --- | --- | --- | --- |
| 1 | 警備兵どうし | `m_allies`（＋EnemyMover が借りる） | 警備兵の名簿へ問い合わせる |
| 2 | 主人公 → 警備兵の視界 | `PlayerHiding::m_watchers` | 警備兵の名簿へ問い合わせる |
| 3 | 進行 → 警備兵 | `StageFlow::m_enemies` | 警備兵の名簿へ問い合わせる |
| 4 | 主人公 → 隠れ場所 | `PlayerHiding::m_spots` | 隠れ場所の名簿へ問い合わせる |
| 5 | 警備兵 → 主人公 | EnemyVision・EnemyGun の 6 本 | `ComponentRef` |
| 6 | 進行 → 主人公 | StageFlow の 4 本 | `ComponentRef` |
| 7 | GameScene | 4 つのメンバー | ハンドル。少なくとも `m_pauseMenu` を `OnDestroyed` で戻す |
| 8 | 主人公 ⇄ カメラ | 6 本 | `ComponentRef`（優先は低い。どちらかだけを消す事が考えにくい） |
| 9 | 自己検証 | `SelfTest::Targets`・`EnemyRefs` | 検証の間は物を消さないので後回しでよい。消す検証を足すなら `ComponentRef` |

1〜3 は警備兵を消す機能に直接要る。5・6 は主人公を消す事が無ければ後回しにできる（主人公が倒れても今は Scene ごと作り直す）。

## 5. 進め方

### 5.1 段階

どの段階も、遊びの挙動は変えない。

1. 名簿の枠の表とハンドル、`ComponentRef`（3.1・3.2）。まだ誰も使わない。
2. 消す予約（3.3）。まだ誰も `Destroy()` を呼ばない。
3. 警備兵・隠れ場所の名簿と、表の 1〜4 の置き換え（3.4）。
4. 表の 5〜8 の置き換え。
5. ここで初めて、1 体だけ消す機能（例：倒した警備兵を消す）を足せる。

### 5.2 段階ごとに確かめる事

`AGENTS.md` の「検証は変えた所の分だけ」に従う。

- 1・2：ビルドと、Engine の土台の変更なので自己検証を 1 回。消す予約は時間の刻みには関わらないので、毎秒 60 / 144 コマの通しは要らない。
- 3・4：警備兵の動き・視界・隠れる・クリアに関わるので、自己検証の警備兵・隠れ場所・進行の項目と、ステージの検査。
- 5：消す機能そのものの自己検証を足す（消した次のフレームに、仲間・視界・進行が消えた物を読まない事）。

### 5.3 資料の更新

- 企画書：1〜4 は内部の作りの変更なので要らない。5 で「倒した警備兵が消える」など遊びが変わるなら、そちらは企画書が先。
- `docs/spec/`：`04_エンジン基盤`（GameObject のハンドルと `Destroy`）、`05_Manager_Resource`（GameObjectManager の枠の表、警備兵の名簿）、`03_処理の流れ`（フレームの最後の削除）、`09_ゲーム実装`（配線の変更）、新しいファイルを足したら `11_全ファイル索引`。
- `docs/使用技術一覧.md`：世代付きハンドルと、消す予約を新しい項目として足す。26 章の位置も足す。

## 6. 注意

- `ComponentRef::Get()` は使うたびに呼ぶ。毎フレーム数十回程度なので、重さは問題にならない（推測。入れた時に `--perf` で確かめる）。
- `Get()` で取ったポインタを、次のフレームまで持ち越さない。ラムダや一覧に入れる時も同じ。
- Debug ビルドでは、`Resolve` が古いハンドルを受けた時に記録を出すと、置き換え漏れに気付きやすい。
- `GameObjectManager::ClearGameObjects()`（Scene の終わり）は、枠の表も空にし、世代は進める。前の Scene のハンドルが次の Scene の物を指さないようにする。
- `PlayerCamera::s_activeCamera` のような static の「今の 1 つ」は、今は Scene の切り替え順で守られている。個別に消すならこれも `Uninit` で戻している事を確かめる（`PlayerCamera.cpp:266` で戻している）。

## 7. 今やる事（実装まで）

- `DocumentScene` に「実行中に GameObject を 1 つだけ消さない」前提をコメントで書く。
- Debug ビルドで、`DocumentScene::Uninit` の外で `GameObject` のデストラクタが走ったら止める（`m_objects` が減るのは Uninit だけ、を確かめる）。
- `GameScene::OnDestroyed` で `m_pauseMenu` も `nullptr` に戻す。
- 寿命のコメントが実際と合わない 4 か所（`PlayerController.h:24`、`PlayerTranquilizer.h:41`、`PlayerHiding.h:26`、`CharacterFigure.h:133`）を直す。

## 8. 決めていない事

- 消す予約を実行する時機を、フレームの最後にするか、次のフレームの頭（Scene の切り替えと同じ所）にするか。フレームの最後なら、消した物が描画に 1 回も出ない。
- 警備兵の名簿を `Game/Manager` に置くか、`GameObjectManager` に「種類で引く」機能を足すか。前者は Game の事情を Engine に入れずに済む。
- 声の `SpeakerId`（今は GameScene が置いた順に振る番号）を、ハンドルに置き換えるか。
