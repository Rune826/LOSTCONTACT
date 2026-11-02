#include "GameScene.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include "../../../Engine/Component/Collider/BoxCollider/BoxCollider.h"
#include "../../../Engine/Component/Collider/CapsuleCollider/CapsuleCollider.h"
#include "../../../Engine/Component/ModelRenderer/ModelRenderer.h"
#include "../../../Engine/Component/TextureRenderer/TextureRenderer.h"
#include "../../../Engine/Component/Transform/Transform.h"
#include "../../../Engine/Manager/GameObjectManager/GameObjectManager.h"
#include "../../../Engine/Renderer/Renderer.h"
#include "../../../Engine/Utility/DebugUI.h"
#include "../../Component/EnemyAwarenessHud/EnemyAwarenessHud.h"
#include "../../Component/EnemyController/EnemyController.h"
#include "../../Component/EnemySleepVisual/EnemySleepVisual.h"
#include "../../Component/EnemyVision/EnemyVision.h"
#include "../../Component/HidingSpot/HidingSpot.h"
#include "../../Component/PlayerCamera/PlayerCamera.h"
#include "../../Component/PlayerController/PlayerController.h"
#include "../../Component/PlayerFootsteps/PlayerFootsteps.h"
#include "../../Component/PlayerHiding/PlayerHiding.h"
#include "../../Component/PlayerPostureVisual/PlayerPostureVisual.h"
#include "../../Component/PlayerTranquilizer/PlayerTranquilizer.h"
#include "../../Component/RetryController/RetryController.h"
#include "../../Component/SelfTest/SelfTest.h"
#include "../../Component/StageFlow/StageFlow.h"
#include "../../Component/StageResultOverlay/StageResultOverlay.h"
#include "../../Manager/NoiseManager/NoiseManager.h"

using namespace Engine::Component;
using namespace Engine::Manager;

namespace {
	// 部屋の固定物で当たり判定の設定がずれないよう、共通処理にまとめる。
	// 壁・柱はプレイヤーと鬼の両方を押し戻す（鬼は壁を通り抜けない）。
	void ConfigureStaticWall(BoxCollider* collider)
	{
		collider->SetTag(ObjectType::Wall);
		collider->SetLayer(CollisionLayer::Wall);
		collider->SetLayerMask(LayerMask::FromLayers(
			{ CollisionLayer::Player, CollisionLayer::Enemy }));
		collider->SetStatic(true);
	}

	void ConfigureStaticGround(BoxCollider* collider)
	{
		collider->SetTag(ObjectType::Ground);
		collider->SetLayer(CollisionLayer::Ground);
		collider->SetLayerMask(LayerMask::FromLayers(
			{ CollisionLayer::Player, CollisionLayer::Enemy }));
		collider->SetStatic(true);
	}

	// 平行光源をゲーム中に試すための調整ウィンドウ。値は試行用で、正式値はRenderer.cppの初期値。
	// Rendererは光の進む向きを持つため、光源のある方位と高さへ変換して操作させる。
	void DrawDirectionalLightDebugUI()
	{
		if (ImGui::Begin("平行光源")) {
			Engine::LIGHT light = Engine::Renderer::GetLight();
			Vector3 toLight(-light.Direction.x, -light.Direction.y, -light.Direction.z);
			toLight.Normalize();
			bool enabled = light.Enable != FALSE;
			float azimuth = std::atan2(toLight.x, toLight.z) * 180.0f / PI;
			if (azimuth < 0.0f) {
				azimuth += 360.0f;
			}
			float elevation = std::asin(std::clamp(toLight.y, -1.0f, 1.0f)) * 180.0f / PI;
			float ambient = light.Ambient.x;
			float diffuse = light.Diffuse.x;

			bool changed = ImGui::Checkbox("有効", &enabled);
			changed |= ImGui::SliderFloat("方位", &azimuth, 0.0f, 360.0f, "%.0f°");
			changed |= ImGui::SliderFloat("高さ", &elevation, 5.0f, 90.0f, "%.0f°");
			changed |= ImGui::SliderFloat("環境光", &ambient, 0.0f, 1.0f, "%.2f");
			changed |= ImGui::SliderFloat("拡散光", &diffuse, 0.0f, 2.0f, "%.2f");
			if (changed) {
				const float azimuthRadian = azimuth * PI / 180.0f;
				const float elevationRadian = elevation * PI / 180.0f;
				const float horizontal = std::cos(elevationRadian);
				light.Enable = enabled ? TRUE : FALSE;
				light.Direction = Vector4(
					-horizontal * std::sin(azimuthRadian),
					-std::sin(elevationRadian),
					-horizontal * std::cos(azimuthRadian),
					0.0f);
				light.Ambient = Color(ambient, ambient, ambient, 1.0f);
				light.Diffuse = Color(diffuse, diffuse, diffuse, 1.0f);
				Engine::Renderer::SetLight(light);
			}
			ImGui::Text("光の進む向き: (%.2f, %.2f, %.2f)",
				light.Direction.x, light.Direction.y, light.Direction.z);
			ImGui::Text("光に正対する面: %.2f / 裏側の面: %.2f", ambient + diffuse, ambient);
		}
		ImGui::End();
	}

	// Building KitのFBXは幅200、高さ240。0.75倍で区画幅150、高さ180に揃える。
	constexpr float KitScale = 0.75f;
	constexpr float CellSize = 200.0f * KitScale;
	constexpr float WallHeight = 240.0f * KitScale;
	constexpr float FloorThickness = 10.0f * KitScale;
	constexpr int RoomCells = 5;
	constexpr const char* KitTexture = "Assets/BuildingKit/FBX/Textures/colormap.png";

	// 移動とカメラを確かめるための仮の部屋。企画書のステージ（施設）ができたら置き換える。
	// 奇数行・奇数列が区画の中心で、その間の文字が区画を隔てる壁になる。
	// #=壁、.=通路、S=開始区画。偶数行・偶数列は柱の交点。
	// 部屋の中の壁は、物陰に隠れる・カメラが壁を避ける確認用の遮蔽物。
	// 開始区画は、カメラが背後の壁へ埋まらないよう部屋の中央に置く。
	constexpr int StartColumn = 5;
	constexpr int StartRow = 5;
	constexpr std::array<std::string_view, RoomCells * 2 + 1> RoomLayout = {
		"###########",
		"#.........#",
		"#.........#",
		"#.....#...#",
		"#..#......#",
		"#....S....#",
		"#......#..#",
		"#.#.......#",
		"#.........#",
		"#.........#",
		"###########",
	};
	static_assert([] {
		for (const auto row : RoomLayout) {
			if (row.size() != RoomLayout.size()) { return false; }
		}
		return true;
	}(), "部屋の各行は11文字に揃えてください。");
	static_assert(RoomLayout[StartRow][StartColumn] == 'S', "開始区画の位置とSを揃えてください。");

	// 仮プレイヤーはSampleCube（一辺20、原点中心）を見た目だけ縦長に伸ばし、人の背丈に見立てる。
	// Transformは足元に置いてScaleを1のままにし、当たり判定は背丈と同じ明示サイズのCapsuleにする。
	// （モデル自動フィットのCapsuleは縦Scaleを円柱部分にしか掛けないため、立方体を伸ばしても球になる）
	constexpr const char* PlayerModelPath = "Assets/Models/SampleCube.obj";
	constexpr float PlayerHeight = 90.0f;
	// 企画書「走る・しゃがむ（初版の値）」のしゃがんだ時の背丈。見た目と鬼の視線の高さに使い、当たり判定は変えない。
	constexpr float PlayerCrouchHeight = 55.0f;
	constexpr float PlayerRadius = 15.0f;
	constexpr float SampleCubeSize = 20.0f;
	constexpr float PlayerStartHeight = 5.0f;
	// 隠れ場所（ロッカー）。幅50・高さ110・奥行き40の暗い箱に、正面(+Z)へ明るい扉を付けて向きを示す。
	// 企画書「隠れる（初版の値）」：正面から60以内でEを押すと入れる。主人公は正面の、体が触れない位置に立つ。
	const Engine::Vector3 LockerSize(50.0f, 110.0f, 40.0f);
	const Engine::Color LockerBodyColor(0.20f, 0.28f, 0.22f, 1.0f);
	const Engine::Color LockerDoorColor(0.45f, 0.55f, 0.47f, 1.0f);
	constexpr float LockerDoorInset = 5.0f;
	constexpr float LockerDoorThickness = 2.0f;
	constexpr float LockerUseDistance = 60.0f;
	constexpr float LockerFrontGap = 5.0f;

	// 目標地点（企画書「クリア条件（初版の値）」）。仮の部屋の北東の隅（区画(4,4)の中心）に、幅60の光る床の印を置き、
	// 遠くからも見えるよう、印の上に薄く光る柱を立てる。主人公の体が印に触れたらクリア。
	const Engine::Vector3 GoalCenter(600.0f, 0.0f, 600.0f);
	constexpr float GoalHalfSize = 30.0f;
	constexpr float GoalPlateHeight = 1.0f;
	constexpr float GoalPillarWidth = 24.0f;
	constexpr float GoalPillarHeight = 160.0f;
	constexpr float GoalPillarOpacity = 0.35f;
	const Engine::Color GoalColor(1.0f, 0.9f, 0.35f, 1.0f);

	// 足音の効果音。Pythonで合成した短い「ドン」という音（44.1kHz・モノラル・16bit）。
	constexpr const char* FootstepSoundPath = "Assets/Sounds/Footstep.wav";

	// 仮の鬼はプレイヤーと同じ背丈の箱。紺色の体に、正面(+Z)の目の高さへ黄色い帯を付けて向きを示す。
	const Engine::Color EnemyBodyColor(0.25f, 0.30f, 0.65f, 1.0f);
	const Engine::Color EnemyVisorColor(1.0f, 0.85f, 0.2f, 1.0f);
	// 麻酔銃で眠っている間の体の色（暗い紺）。目の帯は消す。
	const Engine::Color EnemySleepingColor(0.10f, 0.12f, 0.28f, 1.0f);
	constexpr float EnemyVisorWidth = 24.0f;
	constexpr float EnemyVisorHeight = 8.0f;
	constexpr float EnemyVisorDepth = 6.0f;
	// 企画書「鬼の視界」の目の高さ。帯の中心もここへそろえる。
	constexpr float EnemyEyeHeight = 80.0f;
	// 気づきゲージは頭の少し上に出す。
	constexpr float EnemyGaugeHeight = PlayerHeight + 20.0f;
	// 追跡で止まる距離。主人公と鬼の体（半径15ずつ）が触れる手前。
	constexpr float EnemyChaseStopDistance = PlayerRadius * 2.0f + 5.0f;

	// 企画書「捕獲とリトライ（初版の値）」。追跡で止まる距離より大きくし、追いつけば必ず捕まるようにする。
	constexpr float CaptureDistance = 40.0f;
	static_assert(CaptureDistance >= EnemyChaseStopDistance, "捕獲距離は追跡で止まる距離以上にしてください。");
	constexpr float ResultFadeSeconds = 0.5f;

	// 企画書「麻酔銃（初版の値）」。
	constexpr int TranquilizerAmmo = 3;
	constexpr float TranquilizerRange = 1000.0f;
	constexpr float TranquilizerCooldownSeconds = 1.0f;
	constexpr float TranquilizerSleepSeconds = 30.0f;
	constexpr float TranquilizerShotNoiseRadius = 150.0f;
	constexpr float TranquilizerImpactNoiseRadius = 300.0f;
	constexpr float EnemyWakeSuspicion = 0.5f;
	// 構えの肩越し視点。注視点から60まで寄り、注視点を右へ30ずらす。0.15秒で切り替える。
	constexpr float AimCameraDistance = 60.0f;
	constexpr float AimShoulderOffset = 30.0f;
	constexpr float AimBlendSeconds = 0.15f;

	Engine::Vector3 GridPosition(int column, int row)
	{
		// 左上の区画の中心が(0, 0, 0)となり、壁の境界は区画幅の半分ずつずれる。
		return Engine::Vector3(
			(column - 1) * CellSize * 0.5f,
			0.0f,
			(row - 1) * CellSize * 0.5f);
	}

	std::unique_ptr<Engine::GameObject> CreateKitPiece(
		const char* fileName,
		const Engine::Vector3& position,
		float yaw = 0.0f,
		const Engine::Vector3& scale = Engine::Vector3(KitScale, KitScale, KitScale))
	{
		auto object = std::make_unique<Engine::GameObject>();
		auto* transform = object->AddComponent<Transform>(position);
		transform->SetScale(scale);
		// 表示だけでなく当たり判定も同じ向きへ回すため、Transform側へ回転を設定する。
		transform->SetEulerAngles(0.0f, yaw, 0.0f);
		object->AddComponent<ModelRenderer>(
			std::string("Assets/BuildingKit/FBX/") + fileName);
		object->AddComponent<TextureRenderer>(KitTexture);
		return object;
	}

	std::unique_ptr<Engine::GameObject> CreateWall(
		const Engine::Vector3& position, float yaw, bool hasWindow = false)
	{
		auto wall = CreateKitPiece(
			hasWindow ? "wall-window-square.fbx" : "wall.fbx", position, yaw);
		// 窓のある外壁も部屋の外へは通り抜けられない境界として扱う。
		auto* collider = wall->AddComponent<BoxCollider>(wall->GetComponent<ModelRenderer>());
		ConfigureStaticWall(collider);
		return wall;
	}

	std::unique_ptr<Engine::GameObject> CreateFloor(float x, float z)
	{
		// 床モデルは原点から上へ10あるため、その厚みだけ下げて上面をY=0に揃える。
		auto floor = CreateKitPiece("floor.fbx", Engine::Vector3(x, -FloorThickness, z));
		auto* collider = floor->AddComponent<BoxCollider>(floor->GetComponent<ModelRenderer>());
		ConfigureStaticGround(collider);
		return floor;
	}

#ifdef _DEBUG
	// 自己検証で使う低い物陰（幅80・高さ60・厚さ10の灰色の箱）。しゃがめば視線が通らない高さ。
	// 自己検証が使う時だけ所定の位置へ動かし、それ以外は床の下へ退かしておく。
	std::unique_ptr<Engine::GameObject> CreateSelfTestLowCover()
	{
		const Engine::Vector3 size(80.0f, 60.0f, 10.0f);
		auto cover = std::make_unique<Engine::GameObject>();
		cover->AddComponent<Transform>(Engine::Vector3(0.0f, -1000.0f, 0.0f));
		auto* model = cover->AddComponent<ModelRenderer>(PlayerModelPath);
		model->SetPoseOffset(
			Engine::Matrix4x4::CreateScale(size / SampleCubeSize) *
			Engine::Matrix4x4::CreateTranslation(0.0f, size.y * 0.5f, 0.0f));
		model->SetDiffuseColorOverride(Engine::Color(0.55f, 0.55f, 0.55f, 1.0f));
		auto* collider = cover->AddComponent<BoxCollider>(size, Engine::Vector3(0.0f, size.y * 0.5f, 0.0f));
		ConfigureStaticWall(collider);
		return cover;
	}
#endif

	// 隠れ場所（ロッカー）を置く。yawは正面の向き（+Zを0としたラジアン）。壁・柱と同じく、主人公も鬼も通り抜けない。
	std::unique_ptr<Engine::GameObject> CreateHidingSpot(const Engine::Vector3& position, float yaw)
	{
		auto locker = std::make_unique<Engine::GameObject>();
		auto* transform = locker->AddComponent<Transform>(position);
		transform->SetEulerAngles(0.0f, yaw, 0.0f);

		auto* body = locker->AddComponent<ModelRenderer>(PlayerModelPath);
		body->SetPoseOffset(
			Engine::Matrix4x4::CreateScale(LockerSize / SampleCubeSize) *
			Engine::Matrix4x4::CreateTranslation(0.0f, LockerSize.y * 0.5f, 0.0f));
		body->SetDiffuseColorOverride(LockerBodyColor);
		const Engine::Vector3 doorSize(
			LockerSize.x - LockerDoorInset * 2.0f, LockerSize.y - LockerDoorInset * 2.0f, LockerDoorThickness);
		auto* door = locker->AddComponent<ModelRenderer>(PlayerModelPath);
		door->SetPoseOffset(
			Engine::Matrix4x4::CreateScale(doorSize / SampleCubeSize) *
			Engine::Matrix4x4::CreateTranslation(0.0f, LockerSize.y * 0.5f, LockerSize.z * 0.5f + LockerDoorThickness * 0.5f));
		door->SetDiffuseColorOverride(LockerDoorColor);

		auto* collider = locker->AddComponent<BoxCollider>(LockerSize, Engine::Vector3(0.0f, LockerSize.y * 0.5f, 0.0f));
		ConfigureStaticWall(collider);
		locker->AddComponent<Game::Component::HidingSpot>(
			LockerSize.z * 0.5f + PlayerRadius + LockerFrontGap, LockerUseDistance);
		return locker;
	}

	// 目標地点の見た目（床の印と、半透明の柱）。当たり判定は持たず、クリアの判定はStageFlowが位置で行う。
	std::unique_ptr<Engine::GameObject> CreateGoalMarker()
	{
		auto goal = std::make_unique<Engine::GameObject>();
		goal->AddComponent<Transform>(GoalCenter);
		auto* plate = goal->AddComponent<ModelRenderer>(PlayerModelPath);
		// 床（上面Y=0）と重なってちらつかないよう、印は床から少しだけ浮かせる。
		plate->SetPoseOffset(
			Engine::Matrix4x4::CreateScale(GoalHalfSize * 2.0f / SampleCubeSize, GoalPlateHeight / SampleCubeSize, GoalHalfSize * 2.0f / SampleCubeSize) *
			Engine::Matrix4x4::CreateTranslation(0.0f, GoalPlateHeight * 0.5f + 0.5f, 0.0f));
		plate->SetDiffuseColorOverride(GoalColor);
		auto* pillar = goal->AddComponent<ModelRenderer>(PlayerModelPath);
		pillar->SetPoseOffset(
			Engine::Matrix4x4::CreateScale(GoalPillarWidth / SampleCubeSize, GoalPillarHeight / SampleCubeSize, GoalPillarWidth / SampleCubeSize) *
			Engine::Matrix4x4::CreateTranslation(0.0f, GoalPillarHeight * 0.5f, 0.0f));
		pillar->SetDiffuseColorOverride(GoalColor);
		pillar->SetOpacity(GoalPillarOpacity);
		return goal;
	}

	// 巡回路を歩く仮の鬼。視界で主人公を探し、頭上に気づきゲージを出す。
	// playerとplayerPostureは見る相手の非所有参照。鬼はプレイヤーより先に破棄する。
	std::unique_ptr<Engine::GameObject> CreateEnemy(
		const char* label,
		int debugWindowSlot,
		std::vector<Engine::Vector3> waypoints,
		Transform* player,
		const Game::Component::PlayerController* playerPosture,
		const Game::Component::PlayerHiding* playerHiding)
	{
		auto enemy = std::make_unique<Engine::GameObject>();
		enemy->AddComponent<Transform>(waypoints.empty() ? Engine::Vector3::Zero : waypoints.front());

		// 見た目はプレイヤーと同じ立方体を伸ばして使い、拡散色だけを個体ごとに変える。
		auto* body = enemy->AddComponent<ModelRenderer>(PlayerModelPath);
		body->SetPoseOffset(
			Engine::Matrix4x4::CreateScale(
				PlayerRadius * 2.0f / SampleCubeSize,
				PlayerHeight / SampleCubeSize,
				PlayerRadius * 2.0f / SampleCubeSize) *
			Engine::Matrix4x4::CreateTranslation(0.0f, PlayerHeight * 0.5f, 0.0f));
		body->SetDiffuseColorOverride(EnemyBodyColor);
		auto* visor = enemy->AddComponent<ModelRenderer>(PlayerModelPath);
		visor->SetPoseOffset(
			Engine::Matrix4x4::CreateScale(
				EnemyVisorWidth / SampleCubeSize,
				EnemyVisorHeight / SampleCubeSize,
				EnemyVisorDepth / SampleCubeSize) *
			Engine::Matrix4x4::CreateTranslation(0.0f, EnemyEyeHeight, PlayerRadius));
		visor->SetDiffuseColorOverride(EnemyVisorColor);

		// 鬼は壁・柱に押し戻されて通り抜けず、プレイヤーとは押し合う。
		// 床とは判定せず、高さはEnemyControllerが巡回路の高さに保つ（重力を持たない）。
		auto* collider = enemy->AddComponent<CapsuleCollider>(
			PlayerRadius, PlayerHeight, Engine::Vector3(0.0f, PlayerHeight * 0.5f, 0.0f));
		collider->SetTag(ObjectType::Enemy);
		collider->SetLayer(CollisionLayer::Enemy);
		collider->SetLayerMask(LayerMask::FromLayers(
			{ CollisionLayer::Player, CollisionLayer::Wall }));
		collider->SetStatic(false);

		// EnemyControllerとEnemyAwarenessHudがInitでEnemyVisionを参照するため、視界を先に追加する。
		auto* vision = enemy->AddComponent<Game::Component::EnemyVision>(player);
		vision->SetDebugLabel(label);
		vision->SetDebugWindowSlot(debugWindowSlot);
		vision->SetEyeHeight(EnemyEyeHeight);
		// 頭は背丈の少し下、胴は背丈の半分へ視線を通す。しゃがむと両方が低くなる。
		vision->SetTargetSightHeights(PlayerHeight - 10.0f, PlayerHeight * 0.5f);
		vision->SetTargetCrouchSightHeights(PlayerCrouchHeight - 5.0f, PlayerCrouchHeight * 0.5f);
		vision->SetTargetPosture(playerPosture);
		vision->SetTargetHiding(playerHiding);
		auto* controller = enemy->AddComponent<Game::Component::EnemyController>(std::move(waypoints));
		controller->SetDebugLabel(label);
		// 追跡中は、主人公の体と鬼の体が触れる手前で止まる。その距離で捕獲が成立する。
		controller->SetChaseStopDistance(EnemyChaseStopDistance);
		controller->SetWakeSuspicion(EnemyWakeSuspicion);
		enemy->AddComponent<Game::Component::EnemyAwarenessHud>(EnemyGaugeHeight);
		// 眠っている間の見た目。EnemyControllerの状態を読むため、その後に追加する。
		enemy->AddComponent<Game::Component::EnemySleepVisual>(
			controller, body, visor, EnemyBodyColor, EnemySleepingColor);
		return enemy;
	}
}

namespace Game {
	namespace Scene {
		void GameScene::Init()
		{
			m_lightDebugFunctionId = Engine::DebugUI::RegisterDebugFunction(
				DrawDirectionalLightDebugUI);
			// 前のSceneの物音を持ち越さない。
			Game::Manager::NoiseManager::Instance().Clear();

			{
				// カメラオブジェクトを生成。
				m_camera = std::make_unique<GameObject>();
				// プレイヤーオブジェクトを生成。
				m_player = std::make_unique<GameObject>();
				// カメラにトランスフォームコンポーネントを追加
				m_camera->AddComponent<Transform>();
				// プレイヤーにトランスフォームコンポーネントを追加
				auto* pTransform = m_player->AddComponent<Transform>(
					GridPosition(StartColumn, StartRow) + Vector3(0.0f, PlayerStartHeight, 0.0f));
				// カメラにプレイヤーカメラコンポーネントを追加（追従対象をプレイヤーに設定）
				auto* playerCamera = m_camera->AddComponent<Game::Component::PlayerCamera>(pTransform);
				// 背丈90の仮プレイヤーを、頭の少し上の後方から見下ろす。
				playerCamera->SetFollowOffset(Vector3(0.0f, 110.0f, -120.0f));
				playerCamera->SetLookAtOffset(Vector3(0.0f, 70.0f, 0.0f));
				playerCamera->SetAimView(AimCameraDistance, AimShoulderOffset, AimBlendSeconds);
				playerCamera->SetPerspective(
					DirectX::XMConvertToRadians(60.0f),
					0.1f,
					2000.0f);
				// 仮モデル。マテリアル色だけで描くため、TextureRendererは付けない。
				auto* pModel = m_player->AddComponent<ModelRenderer>(PlayerModelPath);
				auto* playerCollider = m_player->AddComponent<CapsuleCollider>(
					PlayerRadius, PlayerHeight, Vector3(0.0f, PlayerHeight * 0.5f, 0.0f));
				playerCollider->SetTag(ObjectType::Player);
				playerCollider->SetLayer(CollisionLayer::Player);
				playerCollider->SetLayerMask(LayerMask::FromLayers(
					{ CollisionLayer::Wall, CollisionLayer::Enemy,
						CollisionLayer::Ground, CollisionLayer::Item,
						CollisionLayer::Goal }));
				playerCollider->SetStatic(false);
				// Colliderを先に生成し、移動側が接触情報を安全に参照できるようにする。
				auto* pController =
					m_player->AddComponent<Game::Component::PlayerController>(
						playerCamera,
						playerCollider);
				pController->SetTurnSpeed(DirectX::XMConvertToRadians(540.0f));	// 1秒あたり540度回転する。
				// 原点中心の立方体を、底面が足元(Transform位置)に来る縦長の箱へ見た目だけ変形し、
				// しゃがむと低くする。PlayerControllerの姿勢を読むため、その後に追加する。
				m_player->AddComponent<Game::Component::PlayerPostureVisual>(
					pController, pModel, SampleCubeSize, PlayerRadius * 2.0f,
					PlayerHeight, PlayerCrouchHeight);
				// 足音（鬼が聞く物音と、スピーカーの効果音）。PlayerControllerの姿勢を読むため、その後に追加する。
				m_player->AddComponent<Game::Component::PlayerFootsteps>(pController, FootstepSoundPath);
				// 隠れ場所への出入り。隠れ場所と鬼の視界は、それらを作った後で登録する。
				m_player->AddComponent<Game::Component::PlayerHiding>(pController, pModel, playerCollider);
				// 麻酔銃。押し戻し後のカメラで撃つためLateUpdateで動き、鬼の視界（鬼のLateUpdate）より先に当たりを決める。
				auto* tranquilizer = m_player->AddComponent<Game::Component::PlayerTranquilizer>(pController, playerCamera);
				tranquilizer->SetMaxAmmo(TranquilizerAmmo);
				tranquilizer->SetRange(TranquilizerRange);
				tranquilizer->SetCooldownSeconds(TranquilizerCooldownSeconds);
				tranquilizer->SetSleepSeconds(TranquilizerSleepSeconds);
				tranquilizer->SetNoiseRadii(TranquilizerShotNoiseRadius, TranquilizerImpactNoiseRadius);
			}

			// 床を1区画ずつ敷く。床の継ぎ目と壁の配置間隔を同じCellSizeへ揃える。
			for (int row = 0; row < RoomCells; ++row) {
				for (int column = 0; column < RoomCells; ++column) {
					m_grounds.push_back(CreateFloor(column * CellSize, row * CellSize));
				}
			}

			for (int row = 0; row <= RoomCells * 2; ++row) {
				for (int column = 0; column <= RoomCells * 2; ++column) {
					// 区画の中心と柱の交点を除き、壁のある辺だけを生成する。
					if ((row % 2) == (column % 2)) { continue; }
					if (RoomLayout[row][column] != '#') { continue; }
					const bool isBoundary = row == 0 || column == 0 ||
						row == RoomCells * 2 || column == RoomCells * 2;
					// wall.fbxはZ方向に長い。横の辺ではY軸へ90度回して配置する。
					const float yaw = (row % 2 == 0) ? PI * 0.5f : 0.0f;
					m_stageObjects.push_back(CreateWall(GridPosition(column, row), yaw,
						isBoundary && (row + column) % 4 == 1));
				}
			}

			// 壁の接合部を細い柱で揃える。壁のない交点には柱を置かない。
			for (int row = 0; row <= RoomCells * 2; row += 2) {
				for (int column = 0; column <= RoomCells * 2; column += 2) {
					const auto hasWall = [](int x, int z) {
						if (x < 0 || z < 0 || x > RoomCells * 2 || z > RoomCells * 2) { return false; }
						return RoomLayout[z][x] == '#';
					};
					if (!hasWall(column - 1, row) && !hasWall(column + 1, row) &&
						!hasWall(column, row - 1) && !hasWall(column, row + 1)) { continue; }
					auto pillar = CreateKitPiece("column-thin.fbx", GridPosition(column, row),
						0.0f, Vector3(0.2f, KitScale, 0.2f));
					auto* collider = pillar->AddComponent<BoxCollider>(pillar->GetComponent<ModelRenderer>());
					ConfigureStaticWall(collider);
					m_stageObjects.push_back(std::move(pillar));
				}
			}

			// 目標地点の見た目。
			m_stageObjects.push_back(CreateGoalMarker());

			// 隠れ場所を2か所置く。西の外壁の前で東を向くものと、北の外壁の前で南を向くもの。
			// どちらも鬼の巡回路（X=0・Z=600の列）とは重ならない。
			auto* playerHiding = m_player->GetComponent<Game::Component::PlayerHiding>();
			for (const auto& [position, yaw] : {
				std::pair{ Vector3(-45.0f, 0.0f, 300.0f), PI * 0.5f },
				std::pair{ Vector3(450.0f, 0.0f, 645.0f), PI } }) {
				auto locker = CreateHidingSpot(position, yaw);
				playerHiding->AddHidingSpot(locker->GetComponent<Game::Component::HidingSpot>());
				m_stageObjects.push_back(std::move(locker));
			}

			// 仮の鬼を2体置く。巡回路は配置表の壁を避け、開始直後に主人公が視界へ入らない向きから歩き出す。
			// 鬼Aは外周を回り、鬼Bは奥の通路（区画の境目）を往復する。
			Transform* playerTransform = m_player->GetComponent<Transform>();
			auto* playerController = m_player->GetComponent<Game::Component::PlayerController>();
			m_enemies.push_back(CreateEnemy("鬼A", 0, {
				GridPosition(5, 1), GridPosition(9, 1), GridPosition(9, 9),
				GridPosition(1, 9), GridPosition(1, 1) }, playerTransform, playerController, playerHiding));
			m_enemies.push_back(CreateEnemy("鬼B", 1, {
				GridPosition(3, 8), GridPosition(8, 8) }, playerTransform, playerController, playerHiding));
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
			m_stageFlow = std::make_unique<GameObject>();
			auto* stageFlow = m_stageFlow->AddComponent<Game::Component::StageFlow>(
				playerTransform,
				playerController);
			stageFlow->SetCaptureDistance(CaptureDistance);
			stageFlow->SetPlayerHiding(playerHiding);
			stageFlow->SetGoal(GoalCenter, GoalHalfSize, PlayerRadius);
			for (const auto& enemy : m_enemies) {
				stageFlow->AddEnemy(enemy->GetComponent<Game::Component::EnemyController>());
			}
			// 表示とリトライはInitでStageFlowを参照するため、StageFlowの後に追加する。
			m_stageFlow->AddComponent<Game::Component::StageResultOverlay>(ResultFadeSeconds);
			m_stageFlow->AddComponent<Game::Component::RetryController>();

#ifdef _DEBUG
			// Debugビルドを --selftest 付きで起動した時だけ、自己検証を置く。全てを参照するので最後に作る。
			if (Game::Component::SelfTest::IsRequested()) {
				auto cover = CreateSelfTestLowCover();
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
				targets.Tranquilizer = m_player->GetComponent<Game::Component::PlayerTranquilizer>();
				targets.Camera = m_camera->GetComponent<Game::Component::PlayerCamera>();
				targets.Stage = stageFlow;
				targets.LowCover = cover->GetComponent<Transform>();
				m_stageObjects.push_back(std::move(cover));
				m_selfTest = std::make_unique<GameObject>();
				m_selfTest->AddComponent<Game::Component::SelfTest>(std::move(targets));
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
			Engine::DebugUI::UnregisterDebugFunction(m_lightDebugFunctionId);
			m_lightDebugFunctionId = 0;

			// Colliderを含む全GameObjectを破棄し、各Managerへの登録も解除する。
			// 主人公と鬼を参照するステージ進行を最初に、Playerへの参照を持つカメラと鬼をPlayerより先に破棄する。
			m_selfTest.reset();
			m_stageFlow.reset();
			m_camera.reset();
			m_enemies.clear();
			m_player.reset();
			m_stageObjects.clear();
			m_grounds.clear();

			// 所有Object破棄後、Manager側に残る非所有一覧も空にする。
			GameObjectManager::Instance().ClearGameObjects();
			Game::Manager::NoiseManager::Instance().Clear();
		}
	} // namespace Scene
} // namespace Game
