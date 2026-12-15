//! @file GameSceneDiagnostics.cpp
//! @brief GameSceneの、ゲームのSceneの中で動く確認（自己検証・ステージの検査・性能の計測など）の設置
//! @detail 置くのは、自己検証（`--selftest`）・ステージの検査（`--stagecheck`）・性能の計測（`--perf`）・
//! キャラクターの確認（`--charpreview`）・キットの確認（`--kitpreview`）・結果の画面の確認（`--resultpreview`）。
//! 遊ぶための組み立て（GameScene.cpp）と分けておく。どれも組み立てた物を全て参照するので、OnBuildの最後に作る。

#include "GameScene.h"

#include <cwchar>
#include <memory>
#include <utility>

#include <Windows.h>

#include "../../../Engine/Component/Transform/Transform.h"
#include "../../Component/CharacterFigure/CharacterFigure.h"
#include "../../Component/CharacterPreview/CharacterPreview.h"
#include "../../Component/EnemyController/EnemyController.h"
#include "../../Component/EnemyFootsteps/EnemyFootsteps.h"
#include "../../Component/EnemyGun/EnemyGun.h"
#include "../../Component/EnemyVision/EnemyVision.h"
#include "../../Component/PerfProbe/PerfProbe.h"
#include "../../Component/PlayerCamera/PlayerCamera.h"
#include "../../Component/PlayerController/PlayerController.h"
#include "../../Component/PlayerCover/PlayerCover.h"
#include "../../Component/PlayerDamageScreen/PlayerDamageScreen.h"
#include "../../Component/PlayerFootsteps/PlayerFootsteps.h"
#include "../../Component/PlayerHealth/PlayerHealth.h"
#include "../../Component/PlayerHiding/PlayerHiding.h"
#include "../../Component/PlayerTranquilizer/PlayerTranquilizer.h"
#include "../../Component/ResultPreview/ResultPreview.h"
#include "../../Component/SelfTest/SelfTest.h"
#include "../../Component/StageCheck/StageCheck.h"
#include "../../Prefab/CharacterPrefabs/CharacterPrefabs.h"
#include "../../Prefab/PrefabKind/PrefabKind.h"
#include "../../Prefab/PrefabSettings.h"
#include "../../Prefab/StagePrefabs/StagePrefabs.h"
#include "../../Utility/DiagnosticRun/DiagnosticRun.h"
#include "../../../Engine/Utility/LaunchOptions/LaunchOptions.h"

namespace Game {
	namespace Scene {
		namespace {
			//--------------------------------------------------------------
			//! @name キャラクターの確認（`--charpreview`）
			//! @detail 並べるモデルとモーション。Playerの開始位置の右前の空いた床に、カメラの方を向けて並べる。
			//--------------------------------------------------------------
			//!@{

			constexpr const char* AlienSoldierModel = "Assets/Characters/AlienSoldier/AlienSoldier.fbx";	//!< Playerのモデル
			constexpr const char* GasMaskModel = "Assets/Characters/GasMask/GasMask.fbx";					//!< Enemyのモデル
			constexpr float PreviewForward = 60.0f;		//!< Playerの開始位置から前（+Z）への距離
			constexpr float PreviewRight = 50.0f;		//!< Playerの開始位置から右（+X）への、1体目までの距離
			constexpr float PreviewSpacing = 55.0f;		//!< 並べる間隔
			constexpr float PreviewSecondsPerClip = 3.0f;	//!< 1つのモーションを再生する秒数

			//!@}

			//--------------------------------------------------------------
			//! @name SFのモジュールキットの確認（`--kitpreview`）
			//! @detail ステージの外の離れた所に小部屋を組み、Playerをその中へ置く。
			//--------------------------------------------------------------
			//!@{

			constexpr const wchar_t* KitPreviewArgument = L"--kitpreview";	//!< 確認を頼む起動引数
			const Engine::Vector3 KitPreviewOrigin(-1500.0f, 0.0f, 300.0f);		//!< 小部屋を組む位置
			//! 小部屋の中心から、Playerを置く所まで（南の開いた側の少し内側）。
			const Engine::Vector3 KitPreviewPlayerOffset(0.0f, Prefab::PlayerStartHeight, -150.0f);

			//!@}

			//----------------------------------------------------------------------------
			//! SFのモジュールキットの確認（`--kitpreview`）を頼まれているかを返す。
			//! @retval true  頼まれている
			//! @retval false 頼まれていない
			//----------------------------------------------------------------------------
			bool IsKitPreviewRequested() noexcept
			{
				return Engine::LaunchOptions::Has(KitPreviewArgument);
			}

			//----------------------------------------------------------------------------
			//! 結果の画面の確認（`--resultpreview=down|clear`）を頼まれているかを返す。
			//! @detail Debugビルドだけ。Releaseビルドでは、いつもfalse。
			//! @retval true  頼まれていて、まだ起こしていない
			//! @retval false 頼まれていない、またはもう起こした
			//----------------------------------------------------------------------------
			bool IsResultPreviewRequested() noexcept
			{
#ifdef _DEBUG
				return Game::Component::ResultPreview::IsRequested();
#else
				return false;
#endif
			}
		}

		//----------------------------------------------------------------------------
		//! 起動引数で、ゲームのSceneの中で動く確認を頼まれているかを返す。
		//! @detail 診断の結果ファイル・キャラクターの確認・キットの確認・結果の画面の確認のどれかを頼まれていればtrue。
		//! 頼まれていれば、最初のSceneをタイトル画面ではなくゲームにする。
		//----------------------------------------------------------------------------
		bool GameScene::IsDiagnosticRunRequested() noexcept
		{
			return Utility::DiagnosticRun::GetRequestedResultFile() != nullptr ||
				Game::Component::CharacterPreview::IsRequested() ||
				IsKitPreviewRequested() ||
				IsResultPreviewRequested();
		}

		//----------------------------------------------------------------------------
		//! 起動引数に応じて、自己検証・ステージの検査・性能の計測のどれかを最後に作る。
		//! @detail 自己検証（`--selftest`）・ステージの検査（`--stagecheck`）・結果の画面の確認はDebugビルドだけで、
		//! どれか1つを置いたら、ほかは置かない。性能の計測（`--perf`）は、それらを置かなかった時だけ置く。
		//! キットの確認とキャラクターの確認は見るだけの物で、ほかの確認と同時に置ける。
		//! 確認は全てを参照するので、逆順の破棄で最初に消える。
		//----------------------------------------------------------------------------
		void GameScene::InstallDiagnostics(const StageParts& parts)
		{
			using Engine::GameObject;
			using Engine::Component::Transform;
			auto* playerTransform = m_player->GetComponent<Transform>();
			auto* playerController = m_player->GetComponent<Game::Component::PlayerController>();

			// --kitpreview 付きで起動した時は、SFのモジュールキットで組んだ小部屋をステージの外に置き、Playerをその中へ動かす。
			// 見るだけの物で、エディタ（F1）も使える。ステージの配置（マップ）は変えない。
			if (IsKitPreviewRequested()) {
				for (auto& object : Prefab::CreateSciFiKitTrialRoom(KitPreviewOrigin)) {
					Own(std::move(object));
				}
				playerTransform->SetPosition(KitPreviewOrigin + KitPreviewPlayerOffset);
			}

			// --charpreview 付きで起動した時は、骨で動かすモデルをPlayerの前に並べ、モーションを順に再生する。
			// 見るだけの物で、ほかの診断とも同時に置ける。Player・Enemyの見た目は変えない。
			if (Game::Component::CharacterPreview::IsRequested()) {
				const Engine::Vector3 origin =
					playerTransform->GetPosition() + Engine::Vector3(PreviewRight, -Prefab::PlayerStartHeight, PreviewForward);
				Prefab::CharacterPreviewDesc alien;
				alien.Position = origin;
				alien.Yaw = Engine::PI;
				alien.ModelPath = AlienSoldierModel;
				alien.ClipPaths = {
					"Assets/Characters/AlienSoldier/Idle.fbx",
					"Assets/Characters/AlienSoldier/Walking.fbx",
					"Assets/Characters/AlienSoldier/Running.fbx",
					"Assets/Characters/AlienSoldier/Crouch Idle.fbx",
					"Assets/Characters/AlienSoldier/Crouch Walking.fbx",
					"Assets/Characters/AlienSoldier/Pistol Idle.fbx",
					"Assets/Characters/AlienSoldier/Cover Stand Look Left.fbx",
					"Assets/Characters/AlienSoldier/Cover Stand Look Right.fbx",
					"Assets/Characters/AlienSoldier/Cover Crouch Look Left.fbx",
					"Assets/Characters/AlienSoldier/Cover Crouch Look Right.fbx",
					"Assets/Characters/AlienSoldier/PlayerDying.fbx",
				};
				alien.SecondsPerClip = PreviewSecondsPerClip;

				Prefab::CharacterPreviewDesc guard;
				guard.Position = origin + Engine::Vector3(PreviewSpacing, 0.0f, 0.0f);
				guard.Yaw = Engine::PI;
				guard.ModelPath = GasMaskModel;
				guard.ClipPaths = {
					// 物陰で使うしゃがみ（Mixamo）。しゃがみ待機2本・立つ→しゃがむ・しゃがむ→立つ。
					"Assets/Characters/GasMask/Crouch Idle.fbx",
					"Assets/Characters/GasMask/Idle Crouching.fbx",
					"Assets/Characters/GasMask/Stand To Crouch.fbx",
					"Assets/Characters/GasMask/Crouch To Standing With Rifle.fbx",
					"Assets/Characters/GasMask/Rifle Idle.fbx",
					"Assets/Characters/GasMask/Walk With Rifle.fbx",
					"Assets/Characters/GasMask/Rifle Run Slow.fbx",
					"Assets/Characters/GasMask/Rifle Run Fast.fbx",
					"Assets/Characters/GasMask/Rifle Aiming Idle.fbx",
					"Assets/Characters/GasMask/Firing Rifle.fbx",
					"Assets/Characters/GasMask/Slim Shooter Pack/reloading.fbx",
					"Assets/Characters/GasMask/EnemySleep.fbx",
				};
				guard.SecondsPerClip = PreviewSecondsPerClip;

				// しゃがみ待機の上に、上半身（背骨から先）だけ構えを重ねる度合いを往復させる。
				// 構えた上半身の向きを保つ重ね方（CharacterFigureと同じ）なので、しゃがんでも上半身はまっすぐ前を狙う。
				Prefab::CharacterPreviewDesc crouchAim;
				crouchAim.Position = origin + Engine::Vector3(0.0f, 0.0f, -PreviewSpacing);
				crouchAim.Yaw = Engine::PI;
				crouchAim.ModelPath = AlienSoldierModel;
				crouchAim.ClipPaths = { "Assets/Characters/AlienSoldier/Crouch Idle.fbx" };
				crouchAim.UpperBone = "mixamorig:Spine";
				crouchAim.UpperClipPath = "Assets/Characters/AlienSoldier/Pistol Idle.fbx";
				crouchAim.KeepUpperOrientation = true;

				// 下半身は歩き続け、上半身（背骨から先）だけを待機の構えで上書きする度合いを往復させる。
				Prefab::CharacterPreviewDesc layered;
				layered.Position = origin + Engine::Vector3(PreviewSpacing * 2.0f, 0.0f, 0.0f);
				layered.Yaw = Engine::PI;
				layered.ModelPath = GasMaskModel;
				layered.ClipPaths = { "Assets/Characters/GasMask/Walk With Rifle.fbx" };
				layered.UpperBone = "mixamorig:Spine";
				layered.UpperClipPath = "Assets/Characters/GasMask/Rifle Idle.fbx";

				// Enemyのしゃがみ待機を1体に1本ずつ（左：Crouch Idle、右：Idle Crouching）。
				Prefab::CharacterPreviewDesc guardCrouchA;
				guardCrouchA.Position = origin + Engine::Vector3(PreviewSpacing, 0.0f, -PreviewSpacing);
				guardCrouchA.Yaw = Engine::PI;
				guardCrouchA.ModelPath = GasMaskModel;
				guardCrouchA.ClipPaths = { "Assets/Characters/GasMask/Crouch Idle.fbx" };
				Prefab::CharacterPreviewDesc guardCrouchB = guardCrouchA;
				guardCrouchB.Position = origin + Engine::Vector3(PreviewSpacing * 2.0f, 0.0f, -PreviewSpacing);
				guardCrouchB.ClipPaths = { "Assets/Characters/GasMask/Idle Crouching.fbx" };

				for (const Prefab::CharacterPreviewDesc& desc : { alien, guard, layered, crouchAim, guardCrouchA, guardCrouchB }) {
					if (auto preview = Prefab::CreateCharacterPreview(desc)) {
						Own(std::move(preview));
					}
				}
			}

#ifdef _DEBUG
			// Debugビルドを --selftest 付きで起動した時だけ、自己検証を置く。
			if (Game::Component::SelfTest::IsRequested()) {
				// 自己検証が使う時だけ所定の位置へ動かす灰色の箱。マップには無いので、名前と種類を付けずに所有する。
				GameObject* cover = Own(Prefab::CreateSelfTestLowCover());
				GameObject* cornerBox = Own(Prefab::CreateSelfTestCornerBox());
				// ステージへ置く時と同じ作りの樽を2本（細い物へのカバーの確認用）。使う時まで床の下へ退かしておく。
				Transform* barrels[2] = { nullptr, nullptr };
				if (const Prefab::PropDefinition* barrel = Prefab::FindPropDefinition("PropBarrel")) {
					for (Transform*& transform : barrels) {
						transform = Own(Prefab::CreateProp(*barrel))->GetComponent<Transform>();
						transform->SetPosition(Engine::Vector3(0.0f, -1000.0f, 0.0f));
					}
				}
				Game::Component::SelfTest::Targets targets;
				targets.Player = playerTransform;
				targets.PlayerControl = playerController;
				for (GameObject* enemy : parts.Enemies) {
					targets.Enemies.push_back({
						enemy->GetComponent<Game::Component::EnemyController>(),
						enemy->GetComponent<Game::Component::EnemyVision>(),
						enemy->GetComponent<Transform>(),
						enemy->GetComponent<Game::Component::EnemyGun>(),
						enemy->GetComponent<Game::Component::EnemyFootsteps>() });
				}
				targets.Footsteps = m_player->GetComponent<Game::Component::PlayerFootsteps>();
				targets.Hiding = m_player->GetComponent<Game::Component::PlayerHiding>();
				targets.Health = m_player->GetComponent<Game::Component::PlayerHealth>();
				targets.DamageScreen = m_player->GetComponent<Game::Component::PlayerDamageScreen>();
				targets.PlayerFigure = m_player->GetComponent<Game::Component::CharacterFigure>();
				targets.Cover = m_player->GetComponent<Game::Component::PlayerCover>();
				targets.Tranquilizer = m_player->GetComponent<Game::Component::PlayerTranquilizer>();
				targets.Camera = m_camera->GetComponent<Game::Component::PlayerCamera>();
				targets.Stage = parts.Flow;
				targets.LowCover = cover->GetComponent<Transform>();
				targets.CornerBox = cornerBox->GetComponent<Transform>();
				// 出口を押さえる確認用の小部屋の仮の壁（南・北は東西に長く、西の2枚の間が扉）。
				for (const Engine::Vector3& size : {
					Engine::Vector3(260.0f, 110.0f, 20.0f), Engine::Vector3(260.0f, 110.0f, 20.0f),
					Engine::Vector3(20.0f, 110.0f, 115.0f), Engine::Vector3(20.0f, 110.0f, 115.0f) }) {
					targets.RoomWalls.push_back(Own(Prefab::CreateSelfTestWallPiece(size))->GetComponent<Transform>());
				}
				// 物陰で撃ち合う確認用の低い箱。
				targets.CoverCrate = Own(Prefab::CreateSelfTestWallPiece(Engine::Vector3(80.0f, 60.0f, 40.0f)))->GetComponent<Transform>();
				targets.BarrelA = barrels[0];
				targets.BarrelB = barrels[1];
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
			// Debugビルドを --resultpreview=down|clear 付きで起動した時だけ、少し後に決着を起こす（結果の画面を目で確かめる）。
			// 起こすのは起動して最初のゲームのSceneだけ（RETRYで作り直した後は置かない）。
			if (IsResultPreviewRequested()) {
				auto resultPreview = std::make_unique<GameObject>();
				resultPreview->AddComponent<Game::Component::ResultPreview>(Game::Component::ResultPreview::GetRequestedMode(),
					m_player->GetComponent<Game::Component::PlayerHealth>(), playerTransform, parts.GoalCenter);
				m_diagnostics = Own(std::move(resultPreview));
				return;
			}
#endif
			// --perf 付きで起動した時（Debug・Releaseどちらでも）は、性能の計測を置く。自己検証・ステージの検査とは同時に行わない。
			if (Game::Component::PerfProbe::IsRequested()) {
				auto perfProbe = std::make_unique<GameObject>();
				std::vector<Game::Component::EnemyVision*> enemyVisions;
				for (GameObject* enemy : parts.Enemies) {
					enemyVisions.push_back(enemy->GetComponent<Game::Component::EnemyVision>());
				}
				perfProbe->AddComponent<Game::Component::PerfProbe>(playerController, std::move(enemyVisions));
				m_diagnostics = Own(std::move(perfProbe));
			}
		}
	} // namespace Scene
} // namespace Game
