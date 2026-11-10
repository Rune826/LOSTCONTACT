// GameSceneの、自己検証（--selftest）・ステージの検査（--stagecheck）・性能の計測（--perf）の設置。
// 遊ぶための組み立て（GameScene.cpp）と分けておく。どれも組み立てた物を全て参照するので、OnBuildの最後に作る。
#include "GameScene.h"

#include <memory>
#include <utility>

#include "../../../Engine/Component/Transform/Transform.h"
#include "../../Component/CharacterFigure/CharacterFigure.h"
#include "../../Component/EnemyController/EnemyController.h"
#include "../../Component/EnemyVision/EnemyVision.h"
#include "../../Component/PerfProbe/PerfProbe.h"
#include "../../Component/PlayerCamera/PlayerCamera.h"
#include "../../Component/PlayerController/PlayerController.h"
#include "../../Component/PlayerCover/PlayerCover.h"
#include "../../Component/PlayerFootsteps/PlayerFootsteps.h"
#include "../../Component/PlayerHiding/PlayerHiding.h"
#include "../../Component/PlayerTranquilizer/PlayerTranquilizer.h"
#include "../../Component/SelfTest/SelfTest.h"
#include "../../Component/StageCheck/StageCheck.h"
#include "../../Prefab/PrefabKind.h"
#include "../../Prefab/PrefabSettings.h"
#include "../../Prefab/StagePrefabs.h"

namespace Game {
	namespace Scene {
		void GameScene::InstallDiagnostics(const StageParts& parts)
		{
			using Engine::GameObject;
			using Engine::Component::Transform;
			auto* playerTransform = m_player->GetComponent<Transform>();
			auto* playerController = m_player->GetComponent<Game::Component::PlayerController>();

#ifdef _DEBUG
			// Debugビルドを --selftest 付きで起動した時だけ、自己検証を置く。
			if (Game::Component::SelfTest::IsRequested()) {
				// 自己検証が使う時だけ所定の位置へ動かす灰色の箱。マップには無いので、名前と種類を付けずに所有する。
				GameObject* cover = Own(Prefab::CreateSelfTestLowCover());
				GameObject* cornerBox = Own(Prefab::CreateSelfTestCornerBox());
				Game::Component::SelfTest::Targets targets;
				targets.Player = playerTransform;
				targets.PlayerControl = playerController;
				for (GameObject* enemy : parts.Enemies) {
					targets.Enemies.push_back({
						enemy->GetComponent<Game::Component::EnemyController>(),
						enemy->GetComponent<Game::Component::EnemyVision>(),
						enemy->GetComponent<Transform>() });
				}
				targets.Footsteps = m_player->GetComponent<Game::Component::PlayerFootsteps>();
				targets.Hiding = m_player->GetComponent<Game::Component::PlayerHiding>();
				targets.PlayerFigure = m_player->GetComponent<Game::Component::CharacterFigure>();
				targets.Cover = m_player->GetComponent<Game::Component::PlayerCover>();
				targets.Tranquilizer = m_player->GetComponent<Game::Component::PlayerTranquilizer>();
				targets.Camera = m_camera->GetComponent<Game::Component::PlayerCamera>();
				targets.Stage = parts.Flow;
				targets.LowCover = cover->GetComponent<Transform>();
				targets.CornerBox = cornerBox->GetComponent<Transform>();
				auto selfTest = std::make_unique<GameObject>();
				selfTest->AddComponent<Game::Component::SelfTest>(std::move(targets));
				m_diagnostics = Own(std::move(selfTest));
				return;
			}
			// Debugビルドを --stagecheck 付きで起動した時だけ、ステージの検査を置く（自己検証とは別に起動する）。
			if (Game::Component::StageCheck::IsRequested()) {
				Game::Component::StageCheck::Targets targets;
				for (GameObject* floor : parts.Floors) {
					targets.FloorCenters.push_back(floor->GetComponent<Transform>()->GetPosition());
				}
				targets.CellSize = Prefab::CellSize;
				targets.WallKind = Prefab::Kind::Wall;
				targets.GoalCenter = parts.GoalCenter;
				targets.Player = playerTransform;
				targets.PlayerControl = playerController;
				for (GameObject* enemy : parts.Enemies) {
					auto* controller = enemy->GetComponent<Game::Component::EnemyController>();
					targets.Enemies.push_back({
						enemy->GetName(),
						controller,
						enemy->GetComponent<Game::Component::EnemyVision>(),
						controller->GetWaypoints() });
				}
				targets.HidingSpots = parts.HidingSpots;
				targets.CheckSavedScene = [this](std::string& detail) { return CheckSavedScene(detail); };
				auto stageCheck = std::make_unique<GameObject>();
				stageCheck->AddComponent<Game::Component::StageCheck>(std::move(targets));
				m_diagnostics = Own(std::move(stageCheck));
				return;
			}
#endif
			// --perf 付きで起動した時（Debug・Releaseどちらでも）は、性能の計測を置く。自己検証・ステージの検査とは同時に行わない。
			if (Game::Component::PerfProbe::IsRequested()) {
				auto perfProbe = std::make_unique<GameObject>();
				perfProbe->AddComponent<Game::Component::PerfProbe>(playerController);
				m_diagnostics = Own(std::move(perfProbe));
			}
		}
	} // namespace Scene
} // namespace Game
