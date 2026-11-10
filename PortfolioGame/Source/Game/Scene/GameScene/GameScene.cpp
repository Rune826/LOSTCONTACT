#include "GameScene.h"

#include <array>
#include <cstdio>
#include <set>
#include <span>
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
#include "../../Prefab/CharacterPrefabs.h"
#include "../../Prefab/PrefabKind.h"
#include "../../Prefab/PrefabSettings.h"
#include "../../Prefab/StagePrefabs.h"
#include "../SceneDocument.h"
#include "../SceneType.h"

using namespace Engine::Component;
using namespace Engine::Manager;
using namespace Game::Prefab;

namespace {
	using Game::Scene::Json;
	using Game::Scene::SceneObjectRecord;
	using Game::Scene::StageDocument;

	// 自己検証用の部屋は、配置表から組み立てる（自己検証の配置を決まった形に保つため、エディタでは変えない）。
	// 配置表の書き方。奇数行・奇数列が区画の中心で、その間の文字が区画を隔てる壁になる。偶数行・偶数列は柱の交点。
	// #=壁、.=通路、S=開始区画、G=目標地点の区画。**1行目（添字0）が南の端**で、下の行ほど北（+Z）になる。
	// 区画(0, 0)の中心が原点で、区画は東（+X）と北（+Z）へCellSizeずつ並ぶ。

	// 自己検証用の部屋（5×5区画）。企画書の数値を決まった配置で測るためのもので、自己検証の配置はこの部屋に合わせてある。
	// 部屋の中の壁は、物陰に隠れる・カメラが壁を避ける確認用の遮蔽物。
	constexpr std::array<std::string_view, 11> TestRoomLayout = {
		"###########",
		"#.........#",
		"#.........#",
		"#.....#...#",
		"#..#......#",
		"#....S....#",
		"#......#..#",
		"#.#.......#",
		"#.........#",
		"#........G#",
		"###########",
	};

	// 企画書「ステージ（初版の値）」のステージ（施設の1フロア、9×7区画）は、Assets/Scenes/Stage.json に1体ずつ置いてある。
	// 区画の割り当て（列i・行j）: 入口 i0-2,j0-1 / 倉庫 i3-8,j0-1 / 廊下 j2 / 事務室 i0-2,j3-6 /
	// 北の通路 i3,j3-6 / 研究室 i4-5,j3-6 / 前室 i6-8,j3 / 保管庫 i6-8,j4-6。部屋の間の壁に出入口を空けてある。

	// 配置表の形を確かめる。各行が同じ長さの奇数で、外周がすべて壁、SとGが1つずつあること。
	template <std::size_t Rows>
	constexpr bool IsValidLayout(const std::array<std::string_view, Rows>& layout)
	{
		if (Rows < 3 || Rows % 2 == 0) { return false; }
		const std::size_t columns = layout[0].size();
		if (columns < 3 || columns % 2 == 0) { return false; }
		int starts = 0;
		int goals = 0;
		for (std::size_t row = 0; row < Rows; ++row) {
			if (layout[row].size() != columns) { return false; }
			for (std::size_t column = 0; column < columns; ++column) {
				const char cell = layout[row][column];
				const bool isEdge = (row % 2) != (column % 2);
				const bool isBoundary = row == 0 || column == 0 || row == Rows - 1 || column == columns - 1;
				if (isEdge && isBoundary && cell != '#') { return false; }
				starts += cell == 'S' ? 1 : 0;
				goals += cell == 'G' ? 1 : 0;
				if ((cell == 'S' || cell == 'G') && (row % 2 == 0 || column % 2 == 0)) { return false; }
			}
		}
		return starts == 1 && goals == 1;
	}
	static_assert(IsValidLayout(TestRoomLayout), "自己検証用の部屋の配置表が正しくありません。");

	Engine::Vector3 GridPosition(int column, int row)
	{
		// 左上の区画の中心が(0, 0, 0)となり、壁の境界は区画幅の半分ずつずれる。
		return Engine::Vector3(
			(column - 1) * CellSize * 0.5f,
			0.0f,
			(row - 1) * CellSize * 0.5f);
	}

	// 配置表から文字cellのある区画の中心を探す。見つからなければ原点。
	Engine::Vector3 FindLayoutCell(std::span<const std::string_view> layout, char cell)
	{
		for (std::size_t row = 0; row < layout.size(); ++row) {
			const std::size_t column = layout[row].find(cell);
			if (column != std::string_view::npos) {
				return GridPosition(static_cast<int>(column), static_cast<int>(row));
			}
		}
		return Engine::Vector3::Zero;
	}

	// 配置表で書いた1つの遊び場の中身。配置表と、隠れ場所・箱・鬼の巡回路。
	// 今は自己検証用の部屋だけが使う（ステージは Assets/Scenes/Stage.json が正本）。
	struct LockerPlacement {
		Engine::Vector3 Position;
		float Yaw = 0.0f;	// 正面の向き（+Zを0としたラジアン）。
	};
	struct EnemyPlacement {
		const char* Label = "鬼";
		std::vector<Engine::Vector3> Waypoints;	// 先頭の地点から2番目の地点へ向かって歩き始め、最後の次は先頭へ戻る。
	};
	struct StageDefinition {
		std::span<const std::string_view> Layout;
		std::vector<LockerPlacement> Lockers;
		std::vector<Engine::Vector3> Crates;
		std::vector<EnemyPlacement> Enemies;
	};

	// 自己検証用の部屋。隠れ場所2か所、鬼2体（自己検証は[0]を端へ退かし、[1]を検証に使う）。
	StageDefinition MakeTestRoom()
	{
		StageDefinition room;
		room.Layout = TestRoomLayout;
		// 西の外壁の前で東を向くものと、北の外壁の前で南を向くもの。どちらも鬼の巡回路（X=0・Z=600の列）とは重ならない。
		room.Lockers = {
			{ Engine::Vector3(-45.0f, 0.0f, 300.0f), PI * 0.5f },
			{ Engine::Vector3(450.0f, 0.0f, 645.0f), PI } };
		// 鬼Aは外周を回り、鬼Bは奥の通路（区画の境目）を往復する。開始直後に主人公が視界へ入らない向きから歩き出す。
		room.Enemies = {
			{ "鬼A", { GridPosition(5, 1), GridPosition(9, 1), GridPosition(9, 9), GridPosition(1, 9), GridPosition(1, 1) } },
			{ "鬼B", { GridPosition(3, 8), GridPosition(8, 8) } } };
		return room;
	}


	// ---------------------------------------------------------------------------------------------
	// 保存データ（SceneObjectRecord）の作成と読み取り
	// ---------------------------------------------------------------------------------------------

	// Transformの1体ごとの値。yawは+Zを0としたY軸の回転（ラジアン）。
	Json MakeTransformValues(
		const Engine::Vector3& position,
		float yaw = 0.0f,
		const Engine::Vector3& scale = Engine::Vector3::One)
	{
		const Engine::Quaternion rotation = Engine::Quaternion::CreateFromYawPitchRoll(yaw, 0.0f, 0.0f);
		Json transform = Json::object();
		transform["position"] = Engine::Editor::ToJsonArray(position);
		transform["rotation"] = Json::array({
			Engine::Editor::ToJsonNumber(rotation.x), Engine::Editor::ToJsonNumber(rotation.y),
			Engine::Editor::ToJsonNumber(rotation.z), Engine::Editor::ToJsonNumber(rotation.w) });
		transform["scale"] = Engine::Editor::ToJsonArray(scale);
		return transform;
	}

	SceneObjectRecord MakeRecord(std::string name, const char* kind)
	{
		SceneObjectRecord record;
		record.Name = std::move(name);
		record.Kind = kind;
		return record;
	}

	SceneObjectRecord MakeRecord(std::string name, const char* kind, Json transformValues)
	{
		SceneObjectRecord record = MakeRecord(std::move(name), kind);
		record.Values["Transform"] = std::move(transformValues);
		return record;
	}

	// 「壁_012」のような、種類ごとの通し番号の名前。
	std::string NumberedName(const char* prefix, int number)
	{
		char buffer[16];
		std::snprintf(buffer, sizeof(buffer), "_%03d", number);
		return std::string(prefix) + buffer;
	}

	// 配置表で書いた遊び場を、置いてある物の一覧（Stage.jsonと同じ形）にする。生成する順は、カメラ→主人公→床→壁→柱→目標地点→箱→隠れ場所→平行光源→鬼→進行。
	std::vector<SceneObjectRecord> MakeRecordsFromLayout(const StageDefinition& stage)
	{
		std::vector<SceneObjectRecord> records;
		const int layoutRows = static_cast<int>(stage.Layout.size());
		const int layoutColumns = static_cast<int>(stage.Layout[0].size());

		records.push_back(MakeRecord("カメラ", Kind::Camera));
		records.push_back(MakeRecord("主人公", Kind::Player, MakeTransformValues(
			FindLayoutCell(stage.Layout, 'S') + Engine::Vector3(0.0f, PlayerStartHeight, 0.0f))));

		// 床を1区画ずつ敷く。床の継ぎ目と壁の配置間隔を同じCellSizeへ揃える。
		int number = 0;
		for (int row = 0; row < layoutRows / 2; ++row) {
			for (int column = 0; column < layoutColumns / 2; ++column) {
				records.push_back(MakeRecord(NumberedName("床", ++number), Kind::Floor, MakeTransformValues(
					Engine::Vector3(column * CellSize, -FloorThickness, row * CellSize), 0.0f, KitPieceScale)));
			}
		}

		number = 0;
		for (int row = 0; row < layoutRows; ++row) {
			for (int column = 0; column < layoutColumns; ++column) {
				// 区画の中心と柱の交点を除き、壁のある辺だけを生成する。
				if ((row % 2) == (column % 2)) { continue; }
				if (stage.Layout[row][column] != '#') { continue; }
				const bool isBoundary = row == 0 || column == 0 ||
					row == layoutRows - 1 || column == layoutColumns - 1;
				// wall.fbxはZ方向に長い。横の辺ではY軸へ90度回して配置する。
				const float yaw = (row % 2 == 0) ? PI * 0.5f : 0.0f;
				SceneObjectRecord wall = MakeRecord(NumberedName("壁", ++number), Kind::Wall,
					MakeTransformValues(GridPosition(column, row), yaw, KitPieceScale));
				if (isBoundary && (row + column) % 4 == 1) {
					wall.Params["window"] = true;
				}
				records.push_back(std::move(wall));
			}
		}

		// 壁の接合部を細い柱で揃える。壁のない交点には柱を置かない。
		number = 0;
		for (int row = 0; row < layoutRows; row += 2) {
			for (int column = 0; column < layoutColumns; column += 2) {
				const auto hasWall = [&](int x, int z) {
					if (x < 0 || z < 0 || x >= layoutColumns || z >= layoutRows) { return false; }
					return stage.Layout[z][x] == '#';
				};
				if (!hasWall(column - 1, row) && !hasWall(column + 1, row) &&
					!hasWall(column, row - 1) && !hasWall(column, row + 1)) { continue; }
				records.push_back(MakeRecord(NumberedName("柱", ++number), Kind::Pillar,
					MakeTransformValues(GridPosition(column, row), 0.0f, PillarScale)));
			}
		}

		// 目標地点の見た目と、物陰の箱。
		records.push_back(MakeRecord("目標地点", Kind::Goal, MakeTransformValues(FindLayoutCell(stage.Layout, 'G'))));
		number = 0;
		for (const Engine::Vector3& position : stage.Crates) {
			records.push_back(MakeRecord(NumberedName("箱", ++number), Kind::Crate, MakeTransformValues(position)));
		}
		number = 0;
		for (const LockerPlacement& placement : stage.Lockers) {
			records.push_back(MakeRecord(NumberedName("ロッカー", ++number), Kind::Locker,
				MakeTransformValues(placement.Position, placement.Yaw)));
		}
		records.push_back(MakeRecord("平行光源", Kind::Light));

		for (const EnemyPlacement& enemy : stage.Enemies) {
			SceneObjectRecord record = MakeRecord(enemy.Label, Kind::Enemy);
			Json waypoints = Json::array();
			for (const Engine::Vector3& point : enemy.Waypoints) {
				waypoints.push_back(Engine::Editor::ToJsonArray(point));
			}
			record.Values["EnemyController"]["waypoints"] = std::move(waypoints);
			records.push_back(std::move(record));
		}
		records.push_back(MakeRecord("進行", Kind::StageFlow));
		return records;
	}

	// 保存データのTransformの位置。無ければ原点。
	Engine::Vector3 ReadRecordPosition(const SceneObjectRecord& record)
	{
		Engine::Vector3 position = Engine::Vector3::Zero;
		const auto transform = record.Values.find("Transform");
		if (transform != record.Values.end() && transform->is_object()) {
			const auto found = transform->find("position");
			if (found != transform->end()) {
				Engine::Editor::FromJsonArray(*found, position);
			}
		}
		return position;
	}

	// 保存データの鬼の巡回路。読めない地点は飛ばす。
	std::vector<Engine::Vector3> ReadRecordWaypoints(const SceneObjectRecord& record)
	{
		std::vector<Engine::Vector3> waypoints;
		const auto controller = record.Values.find("EnemyController");
		if (controller == record.Values.end() || !controller->is_object()) {
			return waypoints;
		}
		const auto found = controller->find("waypoints");
		if (found == controller->end() || !found->is_array()) {
			return waypoints;
		}
		for (const Json& element : *found) {
			Engine::Vector3 point;
			if (Engine::Editor::FromJsonArray(element, point)) {
				waypoints.push_back(point);
			}
		}
		return waypoints;
	}

	bool ReadRecordFlag(const SceneObjectRecord& record, const char* key)
	{
		const auto found = record.Params.find(key);
		return found != record.Params.end() && found->is_boolean() && found->get<bool>();
	}

	// 作ったGameObjectへ名前と種類を付け、種類ごとの調整値、1体ごとの値の順に読み込む。
	void ApplyRecord(Engine::GameObject& object, const SceneObjectRecord& record, const Json& kindValues)
	{
		object.SetName(record.Name);
		object.SetKind(record.Kind);
		const auto kind = kindValues.find(record.Kind);
		if (kind != kindValues.end()) {
			Engine::Editor::ReadObjectValues(object, *kind, Engine::Editor::PropertyScopeFilter::KindOnly);
		}
		Engine::Editor::ReadObjectValues(object, record.Values, Engine::Editor::PropertyScopeFilter::InstanceOnly);
	}

	const SceneObjectRecord* FindSingleRecord(const std::vector<SceneObjectRecord>& records, const char* kind)
	{
		const SceneObjectRecord* found = nullptr;
		for (const SceneObjectRecord& record : records) {
			if (record.Kind != kind) {
				continue;
			}
			if (found) {
				return nullptr;	// 2つ以上ある。
			}
			found = &record;
		}
		return found;
	}

	// 遊べる形に必要な物（カメラ・主人公・目標地点・進行が1つずつ）が揃っているか。
	bool HasRequiredObjects(const std::vector<SceneObjectRecord>& records)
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

			// 自己検証は、配置を決めてある検証用の部屋で行う。それ以外は保存データ（Assets/Scenes/Stage.json）のステージで遊ぶ。
			// 種類ごとの調整値（Assets/Scenes/Prefabs.json）は、どちらの時も同じ物を使う。
#ifdef _DEBUG
			const bool useTestRoom = Game::Component::SelfTest::IsRequested();
#else
			const bool useTestRoom = false;
#endif
			StageDocument& document = StageDocument::Instance();
			const bool hasStage = document.EnsureLoaded();
			std::vector<SceneObjectRecord> generatedRecords;
			const std::vector<SceneObjectRecord>* records = &document.GetObjects();
			m_isBuiltFromDocument = !useTestRoom && HasRequiredObjects(document.GetObjects());
			if (!m_isBuiltFromDocument) {
				if (!useTestRoom) {
					Engine::LogError(hasStage
						? "ステージの保存データに、カメラ・主人公・目標地点・進行が1つずつ揃っていません。検証用の部屋で起動します。"
						: "ステージの保存データを読めません。検証用の部屋で起動します。");
				}
				generatedRecords = MakeRecordsFromLayout(MakeTestRoom());
				records = &generatedRecords;
			}
			const Json& kindValues = document.GetKindValues();
			const auto forEachOfKind = [&](const char* kind, const auto& function) {
				for (const SceneObjectRecord& record : *records) {
					if (record.Kind == kind) {
						function(record);
					}
				}
			};
			// 知らない種類は作れない。保存データの書き間違いに気づけるよう知らせる。
			for (const SceneObjectRecord& record : *records) {
				if (!IsKnownKind(record.Kind)) {
					Engine::LogError("知らない種類の物は作れません: " + record.Name + "（" + record.Kind + "）");
				}
			}
			const SceneObjectRecord& cameraRecord = *FindSingleRecord(*records, Kind::Camera);
			const SceneObjectRecord& playerRecord = *FindSingleRecord(*records, Kind::Player);
			const SceneObjectRecord& goalRecord = *FindSingleRecord(*records, Kind::Goal);
			const SceneObjectRecord& stageFlowRecord = *FindSingleRecord(*records, Kind::StageFlow);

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
			forEachOfKind(Kind::Floor, [&](const SceneObjectRecord& record) {
				auto floor = CreateFloor();
				ApplyRecord(*floor, record, kindValues);
				m_grounds.push_back(std::move(floor));
			});
			forEachOfKind(Kind::Wall, [&](const SceneObjectRecord& record) {
				auto wall = CreateWall(ReadRecordFlag(record, "window"));
				ApplyRecord(*wall, record, kindValues);
				m_stageObjects.push_back(std::move(wall));
			});
			forEachOfKind(Kind::Pillar, [&](const SceneObjectRecord& record) {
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
			forEachOfKind(Kind::Crate, [&](const SceneObjectRecord& record) {
				auto crate = CreateCrate();
				ApplyRecord(*crate, record, kindValues);
				m_stageObjects.push_back(std::move(crate));
			});

			// 隠れ場所を置き、主人公が出入りできるよう登録する。
			auto* playerHiding = m_player->GetComponent<Game::Component::PlayerHiding>();
			std::vector<const Game::Component::HidingSpot*> hidingSpots;
			forEachOfKind(Kind::Locker, [&](const SceneObjectRecord& record) {
				auto locker = CreateHidingSpot();
				ApplyRecord(*locker, record, kindValues);
				auto* spot = locker->GetComponent<Game::Component::HidingSpot>();
				playerHiding->AddHidingSpot(spot);
				hidingSpots.push_back(spot);
				m_stageObjects.push_back(std::move(locker));
			});

			forEachOfKind(Kind::Light, [&](const SceneObjectRecord& record) {
				auto light = CreateLight();
				ApplyRecord(*light, record, kindValues);
				m_stageObjects.push_back(std::move(light));
			});

			// 鬼を置く。巡回路は壁を避け、開始直後に主人公が視界へ入らない向きから歩き出す（--stagecheckで確かめる）。
			Transform* playerTransform = m_player->GetComponent<Transform>();
			auto* playerController = m_player->GetComponent<Game::Component::PlayerController>();
			forEachOfKind(Kind::Enemy, [&](const SceneObjectRecord& record) {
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
			m_isBuiltFromDocument = false;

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

		bool GameScene::SaveScene()
		{
			return StageDocument::Instance().Save();
		}

		bool GameScene::RevertScene()
		{
			return StageDocument::Instance().Reload();
		}

		bool GameScene::HasUnsavedChanges() const
		{
			return StageDocument::Instance().IsDirty();
		}

		void GameScene::MarkChanged()
		{
			StageDocument::Instance().MarkDirty();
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
			// 検証用の部屋は保存データから作っていないので、書き戻さない。
			if (!m_isBuiltFromDocument) {
				return;
			}
			StageDocument& document = StageDocument::Instance();
			Json& kindValues = document.GetKindValues();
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
				for (SceneObjectRecord& record : document.GetObjects()) {
					if (record.Name == object.GetName()) {
						record.Values = Engine::Editor::WriteObjectValues(object, Engine::Editor::PropertyScopeFilter::InstanceOnly);
						break;
					}
				}
			});
		}

		bool GameScene::CheckSavedScene(std::string& detail)
		{
			if (!m_isBuiltFromDocument) {
				detail = "保存データから組み立てていない";
				return false;
			}
			const StageDocument& document = StageDocument::Instance();
			// 今のシーンから書き出した一覧が、読み込んだ一覧と1文字も違わないこと（保存するたびに値が揺れない）。
			std::vector<SceneObjectRecord> captured = document.GetObjects();
			int missing = 0;
			for (SceneObjectRecord& record : captured) {
				bool found = false;
				ForEachOwnedObject([&](GameObject& object) {
					if (!found && object.GetName() == record.Name) {
						record.Values = Engine::Editor::WriteObjectValues(object, Engine::Editor::PropertyScopeFilter::InstanceOnly);
						found = true;
					}
				});
				missing += found ? 0 : 1;
			}
			const std::string loadedText = StageDocument::DumpObjects(document.GetObjects());
			const std::string capturedText = StageDocument::DumpObjects(captured);
			// 書き出した文字列を読み直して、もう一度書き出しても同じになること。
			std::vector<SceneObjectRecord> reparsed;
			std::string error;
			const bool canReparse = StageDocument::ParseObjects(capturedText, reparsed, error) &&
				StageDocument::DumpObjects(reparsed) == capturedText;

			// 保存してある調整値が、読み込んだ後のComponentの値と同じこと。
			int changedKindValues = 0;
			std::string firstChanged;
			std::set<std::string> checkedKinds;
			ForEachOwnedObject([&](GameObject& object) {
				const auto saved = document.GetKindValues().find(object.GetKind());
				if (object.GetKind().empty() || saved == document.GetKindValues().end() ||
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
