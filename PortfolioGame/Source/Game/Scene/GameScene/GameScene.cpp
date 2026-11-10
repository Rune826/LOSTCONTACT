#include "GameScene.h"

#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include "../../../Engine/Component/Transform/Transform.h"
#include "../../../Engine/Editor/JsonPropertyVisitor.h"
#include "../../../Engine/Manager/GameObjectManager/GameObjectManager.h"
#include "../../../Engine/Utility/Debug.h"
#include "../../Component/CharacterFigure/CharacterFigure.h"
#include "../../Component/EnemyController/EnemyController.h"
#include "../../Component/EnemyVision/EnemyVision.h"
#include "../../Component/HidingSpot/HidingSpot.h"
#include "../../Component/PlayerCamera/PlayerCamera.h"
#include "../../Component/PlayerController/PlayerController.h"
#include "../../Component/PlayerCover/PlayerCover.h"
#include "../../Component/PlayerFootsteps/PlayerFootsteps.h"
#include "../../Component/PlayerHiding/PlayerHiding.h"
#include "../../Component/PerfProbe/PerfProbe.h"
#include "../../Component/PlayerTranquilizer/PlayerTranquilizer.h"
#include "../../Component/SelfTest/SelfTest.h"
#include "../../Component/StageCheck/StageCheck.h"
#include "../../Component/StageFlow/StageFlow.h"
#include "../../Manager/NoiseManager/NoiseManager.h"
#include "../../Manager/SceneManager/SceneManager.h"
#include "../../Map/GameMap.h"
#include "../../Map/GameMapStore.h"
#include "../../Map/MapList.h"
#include "../../Prefab/CharacterPrefabs.h"
#include "../../Prefab/PrefabKind.h"
#include "../../Prefab/PrefabSettings.h"
#include "../../Prefab/PrefabValues.h"
#include "../../Prefab/StagePrefabs.h"
#include "../SceneType.h"

using namespace Engine::Component;
using namespace Engine::Manager;
using namespace Game::Map;
using namespace Game::Prefab;

namespace {
	using Game::Map::MapObjectRecord;
	using Json = Engine::Editor::Json;

	// 作ったGameObjectへ名前と種類を付け、種類ごとの調整値、1体ごとの値の順に読み込む。
	void ApplyRecord(Engine::GameObject& object, const MapObjectRecord& record, const Json& kindValues)
	{
		object.SetName(record.Name);
		object.SetKind(record.Kind);
		const auto kind = kindValues.find(record.Kind);
		if (kind != kindValues.end()) {
			Engine::Editor::ReadObjectValues(object, *kind, Engine::Editor::PropertyScopeFilter::KindOnly);
		}
		Engine::Editor::ReadObjectValues(object, record.Values, Engine::Editor::PropertyScopeFilter::InstanceOnly);
	}

	// 遊べる形に必要な物（カメラ・主人公・目標地点・進行が1つずつ）が揃っているか。
	bool HasRequiredObjects(const std::vector<MapObjectRecord>& records)
	{
		return FindSingleRecord(records, Kind::Camera) && FindSingleRecord(records, Kind::Player) &&
			FindSingleRecord(records, Kind::Goal) && FindSingleRecord(records, Kind::StageFlow);
	}
}

namespace Game {
	namespace Scene {
		void GameScene::Init()
		{
			// 前のSceneの物音を持ち越さない。
			Game::Manager::NoiseManager::Instance().Clear();

			// 自己検証は、配置を決めてある検証用の部屋（読み取り専用）で行う。それ以外はステージのマップで遊ぶ。
			// 種類ごとの調整値（Assets/Prefabs/Prefabs.json）は、どちらの時も同じ物を使う。
#ifdef _DEBUG
			const char* mapPath = Game::Component::SelfTest::IsRequested() ? MapList::TestRoom : MapList::Stage01;
#else
			const char* mapPath = MapList::Stage01;
#endif
			m_map = &GameMapStore::Instance().Get(mapPath);
			m_map->EnsureLoaded();
			PrefabValues::Instance().EnsureLoaded();
			const std::vector<MapObjectRecord>& records = m_map->GetObjects();
			if (!HasRequiredObjects(records)) {
				Engine::LogError(std::string(mapPath) + " に、カメラ・主人公・目標地点・進行が1つずつ揃っていません。何も置きません。");
				return;
			}
			const Json& kindValues = PrefabValues::Instance().GetKindValues();
			const auto forEachOfKind = [&](const char* kind, const auto& function) {
				for (const MapObjectRecord& record : records) {
					if (record.Kind == kind) {
						function(record);
					}
				}
			};
			// 知らない種類は作れない。マップの書き間違いに気づけるよう知らせる。
			for (const MapObjectRecord& record : records) {
				if (!IsKnownKind(record.Kind)) {
					Engine::LogError("知らない種類の物は作れません: " + record.Name + "（" + record.Kind + "）");
				}
			}
			const MapObjectRecord& cameraRecord = *FindSingleRecord(records, Kind::Camera);
			const MapObjectRecord& playerRecord = *FindSingleRecord(records, Kind::Player);
			const MapObjectRecord& goalRecord = *FindSingleRecord(records, Kind::Goal);
			const MapObjectRecord& stageFlowRecord = *FindSingleRecord(records, Kind::StageFlow);

			{
				// 主人公とカメラ（カメラが先）。開始位置は保存データの主人公の位置。
				PlayerParts parts = CreatePlayer(ReadRecordPosition(playerRecord));
				m_camera = std::move(parts.Camera);
				m_player = std::move(parts.Player);

				// ここまでのコードの値が初期値。保存データの調整値と置き方を、その上から読み込む。
				// カメラは主人公の向きを基準に追従の角度を決めるので、主人公を先に読む。カメラの位置は追従が決める。
				ApplyRecord(*m_player, playerRecord, kindValues);
				m_camera->SetTransformDerived(true);
				ApplyRecord(*m_camera, cameraRecord, kindValues);
			}

			// 床・壁・柱。
			forEachOfKind(Kind::Floor, [&](const MapObjectRecord& record) {
				auto floor = CreateFloor();
				ApplyRecord(*floor, record, kindValues);
				m_grounds.push_back(std::move(floor));
			});
			forEachOfKind(Kind::Wall, [&](const MapObjectRecord& record) {
				auto wall = CreateWall(ReadRecordFlag(record, "window"));
				ApplyRecord(*wall, record, kindValues);
				m_stageObjects.push_back(std::move(wall));
			});
			forEachOfKind(Kind::Pillar, [&](const MapObjectRecord& record) {
				auto pillar = CreatePillar();
				ApplyRecord(*pillar, record, kindValues);
				m_stageObjects.push_back(std::move(pillar));
			});

			// 目標地点の見た目と、物陰の箱。クリアの判定に使う目標地点の中心は、置いた位置から決める。
			Vector3 goalCenter = Vector3::Zero;
			{
				auto goal = CreateGoalMarker();
				ApplyRecord(*goal, goalRecord, kindValues);
				goalCenter = goal->GetComponent<Transform>()->GetPosition();
				m_stageObjects.push_back(std::move(goal));
			}
			forEachOfKind(Kind::Crate, [&](const MapObjectRecord& record) {
				auto crate = CreateCrate();
				ApplyRecord(*crate, record, kindValues);
				m_stageObjects.push_back(std::move(crate));
			});

			// 隠れ場所を置き、主人公が出入りできるよう登録する。
			auto* playerHiding = m_player->GetComponent<Game::Component::PlayerHiding>();
			std::vector<const Game::Component::HidingSpot*> hidingSpots;
			forEachOfKind(Kind::Locker, [&](const MapObjectRecord& record) {
				auto locker = CreateHidingSpot();
				ApplyRecord(*locker, record, kindValues);
				auto* spot = locker->GetComponent<Game::Component::HidingSpot>();
				playerHiding->AddHidingSpot(spot);
				hidingSpots.push_back(spot);
				m_stageObjects.push_back(std::move(locker));
			});

			forEachOfKind(Kind::Light, [&](const MapObjectRecord& record) {
				auto light = CreateLight();
				ApplyRecord(*light, record, kindValues);
				m_stageObjects.push_back(std::move(light));
			});

			// 鬼を置く。巡回路は壁を避け、開始直後に主人公が視界へ入らない向きから歩き出す（--stagecheckで確かめる）。
			Transform* playerTransform = m_player->GetComponent<Transform>();
			auto* playerController = m_player->GetComponent<Game::Component::PlayerController>();
			forEachOfKind(Kind::Enemy, [&](const MapObjectRecord& record) {
				auto enemy = CreateEnemy(ReadRecordWaypoints(record), playerTransform, playerController, playerHiding);
				ApplyRecord(*enemy, record, kindValues);
				m_enemies.push_back(std::move(enemy));
			});
			// 隠れる瞬間を見ているかを、鬼ごとの視界で調べる。
			for (const auto& enemy : m_enemies) {
				playerHiding->AddWatcher(enemy->GetComponent<Game::Component::EnemyVision>());
			}
			// 眠っている仲間に気づけるよう、鬼どうしを互いに登録する。
			for (const auto& watcher : m_enemies) {
				for (const auto& ally : m_enemies) {
					if (watcher != ally) {
						watcher->GetComponent<Game::Component::EnemyController>()->AddAlly(
							ally->GetComponent<Game::Component::EnemyController>());
					}
				}
			}

			// ステージの決着と結果表示・リトライ。主人公と鬼のLateUpdateの後で判定するため最後に作る。
			std::vector<Game::Component::EnemyController*> enemyControllers;
			for (const auto& enemy : m_enemies) {
				enemyControllers.push_back(enemy->GetComponent<Game::Component::EnemyController>());
			}
			m_stageFlow = CreateStageFlow(playerTransform, playerController, playerHiding, goalCenter, enemyControllers);
			auto* stageFlow = m_stageFlow->GetComponent<Game::Component::StageFlow>();
			ApplyRecord(*m_stageFlow, stageFlowRecord, kindValues);

			// 捕まる距離が追跡で止まる距離より小さいと、追いつかれても捕まらない。調整値はJSONで変えられるので、組み立てた後に確かめる。
			for (const auto& enemy : m_enemies) {
				const float stopDistance = enemy->GetComponent<Game::Component::EnemyController>()->GetChaseStopDistance();
				if (stageFlow->GetCaptureDistance() < stopDistance) {
					Engine::LogError("捕まる距離が、" + enemy->GetName() + "の追跡で止まる距離より小さくなっています。追いつかれても捕まりません。");
				}
			}

#ifdef _DEBUG
			// Debugビルドを --selftest 付きで起動した時だけ、自己検証を置く。全てを参照するので最後に作る。
			if (Game::Component::SelfTest::IsRequested()) {
				auto cover = CreateSelfTestLowCover();
				auto cornerBox = CreateSelfTestCornerBox();
				Game::Component::SelfTest::Targets targets;
				targets.Player = playerTransform;
				targets.PlayerControl = playerController;
				for (const auto& enemy : m_enemies) {
					targets.Enemies.push_back({
						enemy->GetComponent<Game::Component::EnemyController>(),
						enemy->GetComponent<Game::Component::EnemyVision>(),
						enemy->GetComponent<Transform>() });
				}
				targets.Footsteps = m_player->GetComponent<Game::Component::PlayerFootsteps>();
				targets.Hiding = playerHiding;
				targets.PlayerFigure = m_player->GetComponent<Game::Component::CharacterFigure>();
				targets.Cover = m_player->GetComponent<Game::Component::PlayerCover>();
				targets.Tranquilizer = m_player->GetComponent<Game::Component::PlayerTranquilizer>();
				targets.Camera = m_camera->GetComponent<Game::Component::PlayerCamera>();
				targets.Stage = stageFlow;
				targets.LowCover = cover->GetComponent<Transform>();
				targets.CornerBox = cornerBox->GetComponent<Transform>();
				m_stageObjects.push_back(std::move(cover));
				m_stageObjects.push_back(std::move(cornerBox));
				m_selfTest = std::make_unique<GameObject>();
				m_selfTest->AddComponent<Game::Component::SelfTest>(std::move(targets));
			}
			// Debugビルドを --stagecheck 付きで起動した時だけ、ステージの検査を置く（自己検証とは別に起動する）。
			else if (Game::Component::StageCheck::IsRequested()) {
				Game::Component::StageCheck::Targets targets;
				for (const auto& ground : m_grounds) {
					targets.FloorCenters.push_back(ground->GetComponent<Transform>()->GetPosition());
				}
				targets.CellSize = CellSize;
				targets.WallKind = Kind::Wall;
				targets.GoalCenter = goalCenter;
				targets.Player = playerTransform;
				targets.PlayerControl = playerController;
				for (const auto& enemy : m_enemies) {
					auto* controller = enemy->GetComponent<Game::Component::EnemyController>();
					targets.Enemies.push_back({
						enemy->GetName(),
						controller,
						enemy->GetComponent<Game::Component::EnemyVision>(),
						controller->GetWaypoints() });
				}
				targets.HidingSpots = std::move(hidingSpots);
				targets.CheckSavedScene = [this](std::string& detail) { return CheckSavedScene(detail); };
				m_selfTest = std::make_unique<GameObject>();
				m_selfTest->AddComponent<Game::Component::StageCheck>(std::move(targets));
			}
#endif
			// --perf 付きで起動した時（Debug・Releaseどちらでも）は、性能の計測を置く。自己検証・ステージの検査とは同時に行わない。
			if (!m_selfTest && Game::Component::PerfProbe::IsRequested()) {
				m_selfTest = std::make_unique<GameObject>();
				m_selfTest->AddComponent<Game::Component::PerfProbe>(m_player->GetComponent<Game::Component::PlayerController>());
			}

#ifdef _DEBUG
			// シーンエディタへ、このSceneを登録する。自己検証・ステージの検査・性能の計測の間は、
			// 決まった配置と操作で測るので登録しない（F1を押しても編集モードに入らない）。
			if (!m_selfTest) {
				Engine::Editor::SceneEditor::Instance().SetHost(this);
			}
#endif
		}
		void GameScene::Update(float deltaTime)
		{
			// 物音は出たフレームと次のフレームだけ聞こえる。Componentが出す前に、古い物音を片付ける。
			Game::Manager::NoiseManager::Instance().BeginFrame();
			// ComponentのUpdateまでを実行する。衝突とLateUpdateはGame全体側で後から行う。
			GameObjectManager::Instance().Update(deltaTime);
		}
		void GameScene::Draw()
		{
			// カメラを含む全GameObjectのコンポーネントを描画する。
			GameObjectManager::Instance().Draw();
		}
		void GameScene::Uninit()
		{
			// 破棄するGameObjectをエディタが触らないよう、先に登録を外す。
			Engine::Editor::SceneEditor::Instance().SetHost(nullptr);

			// Colliderを含む全GameObjectを破棄し、各Managerへの登録も解除する。
			// 主人公と鬼を参照するステージ進行を最初に、Playerへの参照を持つカメラと鬼をPlayerより先に破棄する。
			m_selfTest.reset();
			m_stageFlow.reset();
			m_camera.reset();
			m_enemies.clear();
			m_player.reset();
			m_stageObjects.clear();
			m_grounds.clear();
			m_map = nullptr;

			// 所有Object破棄後、Manager側に残る非所有一覧も空にする。
			GameObjectManager::Instance().ClearGameObjects();
			Game::Manager::NoiseManager::Instance().Clear();
		}

		const char* GameScene::GetKindLabel(std::string_view kind) const
		{
			return GetKindDisplayLabel(kind);
		}

		void GameScene::RequestRebuild()
		{
			// リトライと同じ経路。次のフレームの冒頭で、このSceneを終了して保存データから作り直す。
			Game::Manager::SceneManager::Instance().ChangeScene(SceneType::Game);
		}

		bool GameScene::CanEdit() const
		{
			return m_map && !m_map->IsReadOnly();
		}

		bool GameScene::SaveScene()
		{
			// 片方が失敗しても、もう片方は書く。
			const bool isMapSaved = m_map->Save();
			const bool isPrefabSaved = PrefabValues::Instance().Save();
			return isMapSaved && isPrefabSaved;
		}

		bool GameScene::RevertScene()
		{
			const bool isMapLoaded = m_map->Reload();
			const bool isPrefabLoaded = PrefabValues::Instance().Reload();
			return isMapLoaded && isPrefabLoaded;
		}

		bool GameScene::HasUnsavedChanges() const
		{
			return (m_map && m_map->IsDirty()) || PrefabValues::Instance().IsDirty();
		}

		void GameScene::MarkChanged()
		{
			// どちらの値が変わったかはエディタから分からないので、両方に印を付ける（保存すると両方を書く）。
			m_map->MarkDirty();
			PrefabValues::Instance().MarkDirty();
		}

		void GameScene::ForEachOwnedObject(const std::function<void(GameObject&)>& function)
		{
			// 生成した順（カメラ→主人公→床→壁など→鬼→進行）で回る。
			if (m_camera) { function(*m_camera); }
			if (m_player) { function(*m_player); }
			for (const auto& object : m_grounds) { function(*object); }
			for (const auto& object : m_stageObjects) { function(*object); }
			for (const auto& object : m_enemies) { function(*object); }
			if (m_stageFlow) { function(*m_stageFlow); }
		}

		void GameScene::CaptureToDocument(bool includeInstanceValues)
		{
			// 読み取り専用のマップ（検証用の部屋）は、書き戻さない。
			if (!CanEdit()) {
				return;
			}
			Json& kindValues = PrefabValues::Instance().GetKindValues();
			std::set<std::string> capturedKinds;
			ForEachOwnedObject([&](GameObject& object) {
				// 名前と種類の無い物（自己検証用の箱など）は保存しない。
				if (object.GetName().empty() || object.GetKind().empty()) {
					return;
				}
				// 種類ごとの調整値は全個体で同じなので、最初の1体から取る。
				if (capturedKinds.insert(object.GetKind()).second) {
					Json values = Engine::Editor::WriteObjectValues(object, Engine::Editor::PropertyScopeFilter::KindOnly);
					if (!values.empty()) {
						kindValues[object.GetKind()] = std::move(values);
					}
				}
				if (!includeInstanceValues) {
					return;
				}
				for (MapObjectRecord& record : m_map->GetObjects()) {
					if (record.Name == object.GetName()) {
						record.Values = Engine::Editor::WriteObjectValues(object, Engine::Editor::PropertyScopeFilter::InstanceOnly);
						break;
					}
				}
			});
		}

		bool GameScene::CheckSavedScene(std::string& detail)
		{
			if (!m_map || m_map->GetObjects().empty()) {
				detail = "マップを読めていない";
				return false;
			}
			const std::vector<MapObjectRecord>& loaded = m_map->GetObjects();
			const Json& kindValues = PrefabValues::Instance().GetKindValues();
			// 今のシーンから書き出した一覧が、読み込んだ一覧と1文字も違わないこと（保存するたびに値が揺れない）。
			std::vector<MapObjectRecord> captured = loaded;
			int missing = 0;
			for (MapObjectRecord& record : captured) {
				bool found = false;
				ForEachOwnedObject([&](GameObject& object) {
					if (!found && object.GetName() == record.Name) {
						record.Values = Engine::Editor::WriteObjectValues(object, Engine::Editor::PropertyScopeFilter::InstanceOnly);
						found = true;
					}
				});
				missing += found ? 0 : 1;
			}
			const std::string loadedText = GameMap::DumpObjects(loaded);
			const std::string capturedText = GameMap::DumpObjects(captured);
			// 書き出した文字列を読み直して、もう一度書き出しても同じになること。
			std::vector<MapObjectRecord> reparsed;
			std::string error;
			const bool canReparse = GameMap::ParseObjects(capturedText, reparsed, error) &&
				GameMap::DumpObjects(reparsed) == capturedText;

			// 保存してある調整値が、読み込んだ後のComponentの値と同じこと。
			int changedKindValues = 0;
			std::string firstChanged;
			std::set<std::string> checkedKinds;
			ForEachOwnedObject([&](GameObject& object) {
				const auto saved = kindValues.find(object.GetKind());
				if (object.GetKind().empty() || saved == kindValues.end() ||
					!checkedKinds.insert(object.GetKind()).second) {
					return;
				}
				const Json live = Engine::Editor::WriteObjectValues(object, Engine::Editor::PropertyScopeFilter::KindOnly);
				for (auto component = saved->begin(); component != saved->end(); ++component) {
					if (!component.value().is_object()) {
						continue;
					}
					for (auto item = component.value().begin(); item != component.value().end(); ++item) {
						const auto liveComponent = live.find(component.key());
						if (liveComponent == live.end() || !liveComponent->contains(item.key()) ||
							(*liveComponent)[item.key()] != item.value()) {
							if (changedKindValues == 0) {
								firstChanged = object.GetKind() + "." + component.key() + "." + item.key();
							}
							++changedKindValues;
						}
					}
				}
			});

			const bool passed = missing == 0 && loadedText == capturedText && canReparse && changedKindValues == 0;
			detail = "置いてある物 " + std::to_string(captured.size()) + " 個";
			if (missing > 0) {
				detail += "、シーンに無い物 " + std::to_string(missing) + " 個";
			}
			if (loadedText != capturedText) {
				detail += "、書き出すと一覧が変わる";
			}
			if (!canReparse) {
				detail += "、書き出した一覧を読み直せない";
			}
			if (changedKindValues > 0) {
				detail += "、読み込み後に変わった調整値 " + std::to_string(changedKindValues) + " 個（" + firstChanged + "）";
			}
			return passed;
		}
	} // namespace Scene
} // namespace Game
