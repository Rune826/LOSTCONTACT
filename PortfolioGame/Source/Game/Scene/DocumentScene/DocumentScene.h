//! @file DocumentScene.h
//! @brief マップから物を組み立てるSceneの共通の土台のDocumentScene

#pragma once

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "../SceneType.h"
#include "../../Map/MapObjectRecord/MapObjectRecord.h"
#include "../../../Engine/Editor/SceneEditor/SceneEditor.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Scene/SceneBase.h"

namespace Game {
	namespace Map {
		class GameMap;
	}

	namespace Scene {
		//! マップ（`Assets/Maps/*.json`）から物を組み立てるSceneの共通の土台。
		//! @detail 派生Sceneは、使うマップ（SelectMap）と、どの種類をどの順に作ってどうつなぐか（OnBuild）だけを書く。
		//!
		//! ここが受け持つこと:
		//! - マップと種類ごとの調整値（PrefabValues）を読む。知らない種類の物があれば知らせる
		//! - 作った物へ名前・種類・調整値・1体ごとの値を当て（Spawn）、作った順に1列で所有して、Uninitで逆順に破棄する
		//!   （後から作った物ほど先に作った物を参照するので、逆順なら参照元が先に消える）
		//! - シーンエディタへの登録・解除と、その頼み（ISceneEditorHost）。値の書き戻し・保存・読み直し
		class DocumentScene : public Engine::Scene::SceneBase, public Engine::Editor::ISceneEditorHost {
		public:
			~DocumentScene() override = default;

			//  マップを読む → OnBuild → （Debugで、登録すべきなら）エディタへ登録。
			void Init() final;
			//  全GameObjectを更新する（衝突とLateUpdateはGame全体側で後から行う）。
			void Update(float deltaTime) override;
			void Draw() override;
			//  エディタの登録を外す → 所有物を作った逆順に破棄 → Managerの一覧を空にする → OnDestroyed。
			void Uninit() final;

			//  読み込んだマップと、今のシーンから書き出した内容が同じかを確かめる（`--stagecheck` 用）。
			//! @param [out] detail 結果の説明（置いてある物の数と、違い）
			//! @retval true  同じ
			//! @retval false 違う、またはマップを読めていない
			bool CheckSavedScene(std::string& detail);

			//--------------------------------------------------------------
			//! @name シーンエディタから頼まれる処理（ISceneEditorHost）
			//--------------------------------------------------------------
			//!@{

			const char* GetKindLabel(std::string_view kind) const override;
			const char* GetKindGroup(std::string_view kind) const override;
			bool CanEdit() const override;
			//  種類ごとの調整値を、今のシーンから調整値（PrefabValues）へ写す。
			//! @retval true  調整値が変わった
			//! @retval false 調整値は変わらなかった。読み取り専用のマップの時も
			bool CaptureKindValues() override;
			//  エディタの1回の操作で変わった値を、マップと調整値へ写す。
			//! @param [in,out] object 値が変わった物
			//! @param [in]     before 変える前の値
			//! @param [in]     after  変えた後の値
			//! @return 保存データが変わったか・写さなかった値があるか
			EditCapture CaptureEdit(Engine::GameObject& object, const Engine::Reflection::Json& before, const Engine::Reflection::Json& after) override;
			bool HasPlayDrift(Engine::GameObject& object) override;
			//  エディタから足せる・消せる種類を返す。読み取り専用のマップでは空。
			//! @return 足せる種類（GetSpawnableKinds）
			std::vector<std::string> GetAddableKinds() const override;
			//  種類kindの物を1つ、マップへ記録を足してその場で作る（SpawnAddedRecord）。
			//! @param [in] kind     足す種類
			//! @param [in] position 置く位置。AdjustAddPositionで種類に合わせて直す
			//! @return 足した物の名前。足せなければ空
			std::string AddObject(std::string_view kind, const Engine::Vector3& position) override;
			//  物を複製し、マップへ記録を足してその場で作る（SpawnAddedRecord）。
			//! @param [in] name 複製する物の名前
			//! @return 複製の名前。できなければ空
			std::string DuplicateObject(const std::string& name) override;
			bool CanRemoveObject(const Engine::GameObject& object) const override;
			//  物をマップの記録から消す。Sceneはエディタが作り直す。
			//! @param [in] name 消す物の名前
			//! @retval true  消した
			//! @retval false 読み取り専用のマップ・無い物・足せない種類の物で、消せなかった
			bool RemoveObject(const std::string& name) override;
			void RequestRebuild() override;
			bool SaveScene() override;
			bool RevertScene() override;
			bool HasUnsavedChanges() const override;

			//!@}

		protected:
			//  自分の種類を受け取って作る。
			//! @param [in] type 自分の種類（作り直しをSceneManagerへ頼む時に使う）
			explicit DocumentScene(SceneType type) noexcept;

			//! 使うマップのパスを返す。Initの最初に1回呼ぶ。
			//! @return マップのパス（Game::Map::MapListの定数）
			virtual const char* SelectMap() const = 0;
			//! 物を作ってつなぐ。
			//! @detail マップの一覧はGetRecords、作った物はSpawn/Ownで渡す。
			virtual void OnBuild() = 0;
			//! 所有物を全て破棄した後に呼ぶ。
			//! @detail 派生が持つ非所有ポインターや、Scene単位の状態を片付ける。基底では何もしない。
			virtual void OnDestroyed() {}
			//! エディタへ登録するかを返す（OnBuildの後に聞く）。
			//! @detail 自己検証など、決まった配置で測る間はfalseにする。
			//! @retval true  登録する（基底）
			//! @retval false 登録しない
			virtual bool ShouldRegisterEditor() const { return true; }
			//! 種類ごとの調整値（`Assets/Prefabs/Prefabs.json`）を、作った物へ読み込むかを返す。
			//! @detail 自己検証は、調整値をどう変えても同じ条件で仕組みを確かめられるよう、falseにする。
			//! @retval true  読み込む（基底）
			//! @retval false 読み込まず、コードの初期値のまま使う
			virtual bool ShouldApplySavedKindValues() const { return true; }

			//! エディタから足せる種類を返す（派生が決める）。
			//! @return 足せる種類。基底では無し
			virtual std::vector<std::string> GetSpawnableKinds() const { return {}; }
			//! 足した記録の物を、今のSceneへ作る（Spawnで所有する）。
			//! @param [in] record 足した記録。参照は、この呼び出しの間だけ有効
			//! @return 作った物。作れない種類ならnullptr（基底では、いつもnullptr）
			virtual Engine::GameObject* SpawnAddedRecord(const Map::MapObjectRecord& record) { (void)record; return nullptr; }
			//! 足す位置を、種類に合わせて直す（照明は天井の高さへ、など）。
			//! @param [in] kind     足す種類
			//! @param [in] position 頼まれた位置
			//! @return 直した位置。基底ではpositionのまま
			virtual Engine::Vector3 AdjustAddPosition(std::string_view kind, const Engine::Vector3& position) const { (void)kind; return position; }

			//  今のマップの置いてある物の一覧を返す（Init〜Uninitの間）。
			//! @return 置いてある物の一覧。マップが無い時は空
			const std::vector<Map::MapObjectRecord>& GetRecords() const;

			//  作った物へ名前と種類を付け、調整値と1体ごとの値を読み込み、所有する。
			//! @param [in] object 作った物
			//! @param [in] record その物の記録
			//! @return 所有した物
			Engine::GameObject* Spawn(std::unique_ptr<Engine::GameObject> object, const Map::MapObjectRecord& record);
			//  マップに無い物（自己検証用の箱など）を所有する。
			//! @param [in] object 所有する物。名前と種類を付けなければ、保存もヒエラルキーへの表示もしない
			//! @return 所有した物
			Engine::GameObject* Own(std::unique_ptr<Engine::GameObject> object);

			//! 種類kindの物を一覧の順に、factory(record)で作ってSpawnする。
			//! @tparam Factory 記録を受け取り、`std::unique_ptr<Engine::GameObject>` を返す関数
			//! @param [in] kind    作る種類
			//! @param [in] factory 物を作る関数
			//! @return 作った物
			template <class Factory>
			std::vector<Engine::GameObject*> SpawnEach(std::string_view kind, Factory&& factory)
			{
				std::vector<Engine::GameObject*> spawned;
				for (const Map::MapObjectRecord& record : GetRecords()) {
					if (record.Kind == kind) {
						spawned.push_back(Spawn(factory(record), record));
					}
				}
				return spawned;
			}

			//! 種類kindの物がちょうど1つなら、factory(record)で作ってSpawnする。
			//! @tparam Factory 記録を受け取り、`std::unique_ptr<Engine::GameObject>` を返す関数
			//! @param [in] kind    作る種類
			//! @param [in] factory 物を作る関数
			//! @return 作った物。無いか2つ以上ならnullptr
			template <class Factory>
			Engine::GameObject* SpawnSingle(std::string_view kind, Factory&& factory)
			{
				const Map::MapObjectRecord* record = Map::FindSingleRecord(GetRecords(), kind);
				return record ? Spawn(factory(*record), *record) : nullptr;
			}

		private:
			//  所有する全GameObjectを、作った順に回る。
			//! @param [in] function 1つずつ呼ぶ関数
			void ForEachOwnedObject(const std::function<void(Engine::GameObject&)>& function);
			//  マップの中の、この名前の物の記録を探す。
			//! @param [in] name 物の名前
			//! @return 記録。無ければ（マップが無い・名前が空の時も）nullptr
			Map::MapObjectRecord* FindRecord(const std::string& name);
			//  種類kindの新しい物の名前を作る。
			//! @param [in] kind 種類
			//! @return 同じ種類の今ある名前「壁_012」の番号の続き。無ければ表示名から作る
			std::string MakeNewName(std::string_view kind) const;
			//  記録をマップへ足し（同じ種類の最後の記録の後ろ）、その物を作る。
			//! @param [in] record 足す記録
			//! @return 作れたら、1体ごとの値を記録へ書き戻して名前を返す。作れなければ記録を外して空
			std::string AddRecordAndSpawn(Map::MapObjectRecord record);

			SceneType m_type;													//!< 自分の種類（作り直しをSceneManagerへ頼む時に使う）
			Map::GameMap* m_map = nullptr;										//!< 今のマップ。GameMapStoreが持つ。所有しない。
			std::vector<std::unique_ptr<Engine::GameObject>> m_objects;		//!< 所有する物（作った順）
		};
	} // namespace Scene
} // namespace Game
