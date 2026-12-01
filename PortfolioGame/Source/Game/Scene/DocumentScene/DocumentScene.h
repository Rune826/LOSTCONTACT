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
		// マップ（Assets/Maps/*.json）から物を組み立てるSceneの共通の土台。
		// 派生Sceneは、使うマップ（SelectMap）と、どの種類をどの順に作ってどうつなぐか（OnBuild）だけを書く。
		//
		// ここが受け持つこと:
		// - マップと種類ごとの調整値（PrefabValues）を読む。知らない種類の物があれば知らせる
		// - 作った物へ名前・種類・調整値・1体ごとの値を当て（Spawn）、作った順に1列で所有して、Uninitで逆順に破棄する
		//   （後から作った物ほど先に作った物を参照するので、逆順なら参照元が先に消える）
		// - シーンエディタへの登録・解除と、その頼み（ISceneEditorHost）。値の書き戻し・保存・読み直し
		class DocumentScene : public Engine::Scene::SceneBase, public Engine::Editor::ISceneEditorHost {
		public:
			~DocumentScene() override = default;

			// マップを読む → OnBuild → （Debugで、編集できて登録すべきなら）エディタへ登録。
			void Init() final;
			// 全GameObjectの更新（衝突とLateUpdateはGame全体側で後から行う）。
			void Update(float deltaTime) override;
			void Draw() override;
			// エディタの登録を外す → 所有物を作った逆順に破棄 → Managerの一覧を空にする → OnDestroyed。
			void Uninit() final;

			// 読み込んだマップと、今のシーンから書き出した内容が同じかを確かめる（--stagecheck用）。違いはdetailへ書く。
			bool CheckSavedScene(std::string& detail);

			// シーンエディタから頼まれる処理（ISceneEditorHost）。
			const char* GetKindLabel(std::string_view kind) const override;
			const char* GetKindGroup(std::string_view kind) const override;
			bool CanEdit() const override;
			// 種類ごとの調整値を、今のシーンから調整値（PrefabValues）へ写す。
			bool CaptureKindValues() override;
			// エディタの1回の操作で変わった値を、マップと調整値へ写す。1体ごとの置き方（Transform・巡回路）は、
			// 変える前の値がマップの値と同じだった値だけを写す（プレイ中に動いた位置を、最初の配置にしない）。
			EditCapture CaptureEdit(Engine::GameObject& object, const Engine::Reflection::Json& before, const Engine::Reflection::Json& after) override;
			bool HasPlayDrift(Engine::GameObject& object) override;
			// エディタから物を足す・複製する・消す。足す・複製は、マップへ記録を足してその場で作る（SpawnAddedRecord）。
			// 消すのはマップの記録だけで、Sceneはエディタが作り直す。
			std::vector<std::string> GetAddableKinds() const override;
			std::string AddObject(std::string_view kind, const Engine::Vector3& position) override;
			std::string DuplicateObject(const std::string& name) override;
			bool CanRemoveObject(const Engine::GameObject& object) const override;
			bool RemoveObject(const std::string& name) override;
			void RequestRebuild() override;
			bool SaveScene() override;
			bool RevertScene() override;
			bool HasUnsavedChanges() const override;

		protected:
			// typeは自分の種類（作り直しをSceneManagerへ頼む時に使う）。
			explicit DocumentScene(SceneType type) noexcept;

			// 使うマップのパス（Game::Map::MapListの定数）。Initの最初に1回呼ぶ。
			virtual const char* SelectMap() const = 0;
			// 物を作ってつなぐ。マップの一覧はGetRecords、作った物はSpawn/Ownで渡す。
			virtual void OnBuild() = 0;
			// 所有物を全て破棄した後に呼ぶ。派生が持つ非所有ポインターや、Scene単位の状態を片付ける。
			virtual void OnDestroyed() {}
			// エディタへ登録するか（OnBuildの後に聞く）。自己検証など、決まった配置で測る間はfalseにする。
			virtual bool ShouldRegisterEditor() const { return true; }
			// 種類ごとの調整値（Assets/Prefabs/Prefabs.json）を、作った物へ読み込むか。falseなら、コードの初期値のまま使う。
			// 自己検証は、調整値をどう変えても同じ条件で仕組みを確かめられるよう、falseにする。
			virtual bool ShouldApplySavedKindValues() const { return true; }

			// エディタから足せる種類（派生が決める。既定は無し）。
			virtual std::vector<std::string> GetSpawnableKinds() const { return {}; }
			// 足した記録の物を、今のSceneへ作る（Spawnで所有する）。作れない種類ならnullptr。
			// 記録の参照は、この呼び出しの間だけ有効。
			virtual Engine::GameObject* SpawnAddedRecord(const Map::MapObjectRecord& record) { (void)record; return nullptr; }
			// 足す位置を、種類に合わせて直す（照明は天井の高さへ、など）。
			virtual Engine::Vector3 AdjustAddPosition(std::string_view kind, const Engine::Vector3& position) const { (void)kind; return position; }

			// 今のマップの置いてある物の一覧（Init〜Uninitの間）。
			const std::vector<Map::MapObjectRecord>& GetRecords() const;

			// 作った物へ名前と種類を付け、種類ごとの調整値（ShouldApplySavedKindValuesがtrueの時）、1体ごとの値の順に読み込み、所有する。
			Engine::GameObject* Spawn(std::unique_ptr<Engine::GameObject> object, const Map::MapObjectRecord& record);
			// マップに無い物（自己検証用の箱など）を所有する。名前と種類を付けなければ、保存もヒエラルキーへの表示もしない。
			Engine::GameObject* Own(std::unique_ptr<Engine::GameObject> object);

			// 種類kindの物を一覧の順に、factory(record)で作ってSpawnする。作った物を返す。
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

			// 種類kindの物がちょうど1つなら、factory(record)で作ってSpawnする。無いか2つ以上ならnullptr。
			template <class Factory>
			Engine::GameObject* SpawnSingle(std::string_view kind, Factory&& factory)
			{
				const Map::MapObjectRecord* record = Map::FindSingleRecord(GetRecords(), kind);
				return record ? Spawn(factory(*record), *record) : nullptr;
			}

		private:
			// 所有する全GameObjectを、作った順に回る。
			void ForEachOwnedObject(const std::function<void(Engine::GameObject&)>& function);
			// マップの中の、この名前の物の記録。無ければnullptr。
			Map::MapObjectRecord* FindRecord(const std::string& name);
			// 種類kindの新しい物の名前（同じ種類の今ある名前「壁_012」の番号の続き。無ければ表示名から作る）。
			std::string MakeNewName(std::string_view kind) const;
			// 記録をマップへ足し（同じ種類の最後の記録の後ろ）、その物を作る。作れたら、1体ごとの値を記録へ書き戻して名前を返す。
			std::string AddRecordAndSpawn(Map::MapObjectRecord record);

			SceneType m_type;
			Map::GameMap* m_map = nullptr;	// GameMapStoreが持つ。所有しない。
			std::vector<std::unique_ptr<Engine::GameObject>> m_objects;	// 作った順
		};
	} // namespace Scene
} // namespace Game
