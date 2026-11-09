#include "GameScene.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <span>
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
#include "../../../Engine/Manager/ModelManager/ModelManager.h"
#include "../../../Engine/Renderer/Renderer.h"
#include "../../../Engine/Utility/Debug.h"
#include "../../../Engine/Utility/DebugUI.h"
#include "../../Component/CharacterFigure/CharacterFigure.h"
#include "../../Component/EnemyAwarenessHud/EnemyAwarenessHud.h"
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
#include "../../Component/RetryController/RetryController.h"
#include "../../Component/SelfTest/SelfTest.h"
#include "../../Component/StageCheck/StageCheck.h"
#include "../../Component/StageFlow/StageFlow.h"
#include "../../Component/StageResultOverlay/StageResultOverlay.h"
#include "../../Manager/NoiseManager/NoiseManager.h"
#include "../../Utility/HumanFigure.h"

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
		if (Engine::DebugUI::BeginDebugPanel("全体", "平行光源")) {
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
			Engine::DebugUI::EndDebugPanel();
		}
	}

	// Building KitのFBXは幅200、高さ240。0.75倍で区画幅150、高さ180に揃える。
	constexpr float KitScale = 0.75f;
	constexpr float CellSize = 200.0f * KitScale;
	constexpr float WallHeight = 240.0f * KitScale;
	constexpr float FloorThickness = 10.0f * KitScale;
	constexpr const char* KitTexture = "Assets/BuildingKit/FBX/Textures/colormap.png";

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

	// 企画書「ステージ（初版の値）」。施設の1フロア（9×7区画）。南西の入口から北東の保管庫を目指す。
	// 区画の割り当て（列i・行j）: 入口 i0-2,j0-1 / 倉庫 i3-8,j0-1 / 廊下 j2 / 事務室 i0-2,j3-6 /
	// 北の通路 i3,j3-6 / 研究室 i4-5,j3-6 / 前室 i6-8,j3 / 保管庫 i6-8,j4-6。部屋の間の壁に出入口を空けてある。
	constexpr std::array<std::string_view, 15> StageLayout = {
		".#.#.#.#.#.#.#.#.#.",
		"#.................#",
		"...................",
		"#S....#...........#",
		".#...#.#...#.#...#.",
		"#.................#",
		".#...#...#...#...#.",
		"#.....#.#.........#",
		".............#...#.",
		"#.......#...#.....#",
		"...................",
		"#.....#.....#.....#",
		"...................",
		"#.....#.#...#....G#",
		".#.#.#.#.#.#.#.#.#.",
	};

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
	static_assert(IsValidLayout(StageLayout), "ステージの配置表が正しくありません。");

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

	// 目標地点（企画書「クリア条件（初版の値）」）。配置表のGの区画の中心に、幅60の光る床の印を置き、
	// 遠くからも見えるよう、印の上に薄く光る柱を立てる。主人公の体が印に触れたらクリア。
	constexpr float GoalHalfSize = 30.0f;
	constexpr float GoalPlateHeight = 1.0f;
	constexpr float GoalPillarWidth = 24.0f;
	constexpr float GoalPillarHeight = 160.0f;
	constexpr float GoalPillarOpacity = 0.35f;
	const Engine::Color GoalColor(1.0f, 0.9f, 0.35f, 1.0f);

	// 足音の効果音。Pythonで合成した短い「ドン」という音（44.1kHz・モノラル・16bit）。
	constexpr const char* FootstepSoundPath = "Assets/Sounds/Footstep.wav";

	// 企画書「見た目（初版の値）」の人型の色。主人公は濃紺の潜入服（頭は同じ色の頭巾で顔だけ出す）に橙のゴーグル、手足の先は濃い灰色。
	// 鬼は赤い体に白い角と黄色く光る目、脚は暗い赤。眠ると体が暗くなり目が消える（CharacterFigure）。
	Game::Component::CharacterFigure::Palette MakePlayerPalette()
	{
		using Role = Game::Utility::HumanFigure::Role;
		Game::Component::CharacterFigure::Palette palette;
		palette.Set(Role::Skin, Engine::Color(0.14f, 0.18f, 0.28f, 1.0f));
		palette.Set(Role::Face, Engine::Color(0.86f, 0.70f, 0.58f, 1.0f));
		palette.Set(Role::Torso, Engine::Color(0.16f, 0.21f, 0.32f, 1.0f));
		palette.Set(Role::Pelvis, Engine::Color(0.12f, 0.15f, 0.24f, 1.0f));
		palette.Set(Role::Arm, Engine::Color(0.16f, 0.21f, 0.32f, 1.0f));
		palette.Set(Role::Hand, Engine::Color(0.22f, 0.22f, 0.24f, 1.0f));
		palette.Set(Role::Leg, Engine::Color(0.12f, 0.15f, 0.24f, 1.0f));
		palette.Set(Role::Foot, Engine::Color(0.20f, 0.20f, 0.22f, 1.0f));
		palette.Set(Role::Accent, Engine::Color(1.0f, 0.55f, 0.15f, 1.0f));
		palette.Set(Role::Weapon, Engine::Color(0.28f, 0.28f, 0.30f, 1.0f));
		return palette;
	}

	Game::Component::CharacterFigure::Palette MakeOniPalette()
	{
		using Role = Game::Utility::HumanFigure::Role;
		Game::Component::CharacterFigure::Palette palette;
		palette.Set(Role::Skin, Engine::Color(0.78f, 0.22f, 0.20f, 1.0f));
		palette.Set(Role::Torso, Engine::Color(0.62f, 0.14f, 0.13f, 1.0f));
		palette.Set(Role::Pelvis, Engine::Color(0.32f, 0.08f, 0.08f, 1.0f));
		palette.Set(Role::Arm, Engine::Color(0.62f, 0.14f, 0.13f, 1.0f));
		palette.Set(Role::Hand, Engine::Color(0.78f, 0.22f, 0.20f, 1.0f));
		palette.Set(Role::Leg, Engine::Color(0.32f, 0.08f, 0.08f, 1.0f));
		palette.Set(Role::Foot, Engine::Color(0.12f, 0.10f, 0.10f, 1.0f));
		palette.Set(Role::Horn, Engine::Color(0.95f, 0.92f, 0.80f, 1.0f));
		palette.Set(Role::Eyes, Engine::Color(1.0f, 0.85f, 0.2f, 1.0f));
		return palette;
	}
	// 足元の丸い影。半径22の黒い円盤を、薄く（不透明度0.35）重ねる。
	constexpr float ShadowRadius = 22.0f;
	constexpr float ShadowOpacity = 0.35f;
	// 企画書「鬼の視界」の目の高さ。人型の目（腰から68）もほぼこの高さにある。
	constexpr float EnemyEyeHeight = 80.0f;
	// 気づきゲージは頭の少し上に出す。
	constexpr float EnemyGaugeHeight = PlayerHeight + 20.0f;
	// 追跡で止まる距離。主人公と鬼の体（半径15ずつ）が触れる手前。
	constexpr float EnemyChaseStopDistance = PlayerRadius * 2.0f + 5.0f;

	// 企画書「捕獲とリトライ（初版の値）」。追跡で止まる距離より大きくし、追いつけば必ず捕まるようにする。
	constexpr float CaptureDistance = 40.0f;
	static_assert(CaptureDistance >= EnemyChaseStopDistance, "捕獲距離は追跡で止まる距離以上にしてください。");
	constexpr float ResultFadeSeconds = 0.5f;

	// 企画書「カバー（初版の値）」。体の表面から12以内の壁へ、壁へ向かう向きから35°以内で0.2秒押し続けると入る。横移動は毎秒40。
	constexpr float CoverReach = 12.0f;
	constexpr float CoverPushSeconds = 0.2f;
	constexpr float CoverMaxAngleDegrees = 35.0f;
	constexpr float CoverSideSpeed = 40.0f;
	// 壁の端で構えた時に体を出す距離（体の幅30と少し）と、出す・戻すのにかける秒数（構えの視点の切り替えと同じ）。
	constexpr float CoverLeanDistance = 32.0f;
	constexpr float CoverLeanSeconds = 0.15f;
	// 角を回り込む時に動く速さ（企画書「カバー（初版の値）」の「角」。回り込む道は1面あたり約40〜70なので、0.2〜0.4秒で回る）。
	constexpr float CoverCornerSpeed = 180.0f;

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
	// 自己検証で使う灰色の箱。低い物陰（幅80・高さ60・厚さ10。しゃがめば視線が通らない高さ）と、
	// カバーで角を回り込む確認用の高い箱（60×110×60。どの面にも体が全部隠れる）。
	// 自己検証が使う時だけ所定の位置へ動かし、それ以外は床の下へ退かしておく。
	const Engine::Vector3 SelfTestLowCoverSize(80.0f, 60.0f, 10.0f);
	const Engine::Vector3 SelfTestCornerBoxSize(60.0f, 110.0f, 60.0f);
	std::unique_ptr<Engine::GameObject> CreateSelfTestBox(const Engine::Vector3& size)
	{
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

	// 物陰の箱（企画書「ステージ（初版の値）」：腰の高さの箱、高さ60）。しゃがめば鬼の視線が通らない。
	// 壁と同じく、主人公も鬼も通り抜けず、カメラと鬼の視線と麻酔銃の弾を遮る。
	const Engine::Vector3 CrateSize(60.0f, 60.0f, 60.0f);
	const Engine::Color CrateColor(0.55f, 0.42f, 0.28f, 1.0f);

	std::unique_ptr<Engine::GameObject> CreateCrate(const Engine::Vector3& position)
	{
		auto crate = std::make_unique<Engine::GameObject>();
		crate->AddComponent<Transform>(position);
		auto* model = crate->AddComponent<ModelRenderer>(PlayerModelPath);
		model->SetPoseOffset(
			Engine::Matrix4x4::CreateScale(CrateSize / SampleCubeSize) *
			Engine::Matrix4x4::CreateTranslation(0.0f, CrateSize.y * 0.5f, 0.0f));
		model->SetDiffuseColorOverride(CrateColor);
		auto* collider = crate->AddComponent<BoxCollider>(CrateSize, Engine::Vector3(0.0f, CrateSize.y * 0.5f, 0.0f));
		ConfigureStaticWall(collider);
		return crate;
	}

	// 区画(column, row)の中心（配置表の添字ではなく区画の番号）。区画(0, 0)が原点。
	Engine::Vector3 CellCenter(int column, int row)
	{
		return Engine::Vector3(column * CellSize, 0.0f, row * CellSize);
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

	// 1つの遊び場（部屋やステージ）の中身。配置表と、隠れ場所・箱・鬼の巡回路。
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

	// 企画書「ステージ（初版の値）」。ロッカーは壁の線から30だけ内側に、背を壁へ付けて置く。
	// 箱と隠れ場所は、鬼の巡回路（鬼の体の半径15を含む）に掛からない位置にしてある（--stagecheckで確かめる）。
	StageDefinition MakeStage()
	{
		StageDefinition stage;
		stage.Layout = StageLayout;
		stage.Lockers = {
			{ Engine::Vector3(900.0f, 0.0f, 255.0f), 0.0f },		// 廊下の南の壁の前（北向き）
			{ Engine::Vector3(-45.0f, 0.0f, 750.0f), PI * 0.5f },	// 事務室の西の外壁の前（東向き）
			{ Engine::Vector3(600.0f, 0.0f, 945.0f), PI },			// 研究室の北の外壁の前（南向き）
			{ Engine::Vector3(1245.0f, 0.0f, 450.0f), -PI * 0.5f } };	// 保管庫の前室の東の外壁の前（西向き）
		stage.Crates = {
			Engine::Vector3(675.0f, 0.0f, 75.0f),	// 倉庫
			Engine::Vector3(975.0f, 0.0f, 75.0f),	// 倉庫
			Engine::Vector3(225.0f, 0.0f, 675.0f),	// 事務室
			Engine::Vector3(600.0f, 0.0f, 525.0f),	// 研究室
			Engine::Vector3(900.0f, 0.0f, 600.0f) };	// 保管庫
		stage.Enemies = {
			// 廊下を東の端から西の端まで往復する。
			{ "鬼A", { CellCenter(8, 2), CellCenter(0, 2) } },
			// 事務室から北の通路を通って研究室まで行き、同じ道を戻る。
			{ "鬼B", { CellCenter(0, 4), CellCenter(3, 4), CellCenter(3, 5), CellCenter(5, 5), CellCenter(3, 5), CellCenter(3, 4) } },
			// 保管庫の真ん中を東西に往復して見張る。前室からの出入口（南）は扇形の外になる。
			{ "鬼C", { CellCenter(6, 5), CellCenter(8, 5) } } };
		return stage;
	}

	// 目標地点の見た目（床の印と、半透明の柱）。当たり判定は持たず、クリアの判定はStageFlowが位置で行う。
	std::unique_ptr<Engine::GameObject> CreateGoalMarker(const Engine::Vector3& center)
	{
		auto goal = std::make_unique<Engine::GameObject>();
		goal->AddComponent<Transform>(center);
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

	// 人型の部位（作ったモデルはModelManagerへ名前で登録し、全員で共有する）をModelRendererとして足し、
	// 関節で動かすCharacterFigureを最後に足す。extraPartsは主人公のゴーグルや鬼の角など。
	Game::Component::CharacterFigure* AddCharacterFigure(
		Engine::GameObject& object,
		const char* modelPrefix,
		std::vector<Game::Utility::HumanFigure::PartDefinition> extraParts,
		const Game::Component::CharacterFigure::Palette& palette)
	{
		std::vector<Game::Component::CharacterFigure::PartRenderer> renderers;
		const auto addParts = [&](const std::vector<Game::Utility::HumanFigure::PartDefinition>& parts, const std::string& prefix) {
			for (std::size_t i = 0; i < parts.size(); ++i) {
				const Game::Utility::HumanFigure::PartDefinition& part = parts[i];
				auto model = Engine::Manager::ModelManager::Instance().CreateFromMeshData(
					"Generated/HumanFigure/" + prefix + std::to_string(i), part.Vertices, part.Indices);
				if (!model) {
					Engine::LogError("人型の部位のモデルを作れませんでした: " + Engine::Manager::ModelManager::Instance().GetLastError());
					continue;
				}
				auto* renderer = object.AddComponent<ModelRenderer>(model);
				std::vector<Vector3> points;
				points.reserve(part.Vertices.size());
				for (const Engine::Resource::ModelVertex& vertex : part.Vertices) {
					points.push_back(vertex.Position);
				}
				renderers.push_back({ renderer, part.Bone, part.ColorRole, std::move(points) });
			}
		};
		addParts(Game::Utility::HumanFigure::CreateBodyParts(), "body_");
		addParts(extraParts, std::string(modelPrefix) + "_");

		auto shadowModel = Engine::Manager::ModelManager::Instance().CreateFromMeshData(
			"Generated/HumanFigure/shadow", Game::Utility::HumanFigure::CreateShadowDisc(ShadowRadius).Vertices,
			Game::Utility::HumanFigure::CreateShadowDisc(ShadowRadius).Indices);
		ModelRenderer* shadow = nullptr;
		if (shadowModel) {
			shadow = object.AddComponent<ModelRenderer>(shadowModel);
			shadow->SetDiffuseColorOverride(Engine::Color(0.0f, 0.0f, 0.0f, 1.0f));
			shadow->SetOpacity(ShadowOpacity);
		}
		return object.AddComponent<Game::Component::CharacterFigure>(std::move(renderers), shadow, palette, PlayerHeight);
	}

	// 巡回路を歩く鬼。視界で主人公を探し、頭上に気づきゲージを出す。
	// playerとplayerPostureは見る相手の非所有参照。鬼はプレイヤーより先に破棄する。
	std::unique_ptr<Engine::GameObject> CreateEnemy(
		const char* label,
		std::vector<Engine::Vector3> waypoints,
		Transform* player,
		const Game::Component::PlayerController* playerPosture,
		const Game::Component::PlayerHiding* playerHiding)
	{
		auto enemy = std::make_unique<Engine::GameObject>();
		enemy->AddComponent<Transform>(waypoints.empty() ? Engine::Vector3::Zero : waypoints.front());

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
		// 見た目（角と光る目の付いた赤い人型）。EnemyControllerの状態（追跡・眠り）を読むため、その後に追加する。
		auto* figure = AddCharacterFigure(*enemy, "oni", Game::Utility::HumanFigure::CreateOniParts(), MakeOniPalette());
		figure->SetEnemySource(controller);
		figure->SetDebugLabel(label);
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

			// 自己検証は、配置を決めてある検証用の部屋で行う。それ以外は企画書のステージで遊ぶ。
#ifdef _DEBUG
			const bool useTestRoom = Game::Component::SelfTest::IsRequested();
#else
			const bool useTestRoom = false;
#endif
			const StageDefinition stage = useTestRoom ? MakeTestRoom() : MakeStage();
			const int layoutRows = static_cast<int>(stage.Layout.size());
			const int layoutColumns = static_cast<int>(stage.Layout[0].size());
			const Vector3 goalCenter = FindLayoutCell(stage.Layout, 'G');

			{
				// カメラオブジェクトを生成。
				m_camera = std::make_unique<GameObject>();
				// プレイヤーオブジェクトを生成。
				m_player = std::make_unique<GameObject>();
				// カメラにトランスフォームコンポーネントを追加
				m_camera->AddComponent<Transform>();
				// プレイヤーにトランスフォームコンポーネントを追加
				auto* pTransform = m_player->AddComponent<Transform>(
					FindLayoutCell(stage.Layout, 'S') + Vector3(0.0f, PlayerStartHeight, 0.0f));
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
				// カバー。同じフレームのPlayerController::Updateが決めた入力の向きを読み、LateUpdateで壁の端に止めるため直後に追加する。
				auto* cover = m_player->AddComponent<Game::Component::PlayerCover>(pController, PlayerRadius);
				cover->SetEnterParameters(CoverReach, CoverPushSeconds, DirectX::XMConvertToRadians(CoverMaxAngleDegrees));
				cover->SetSideSpeed(CoverSideSpeed);
				cover->SetLeanParameters(CoverLeanDistance, CoverLeanSeconds);
				cover->SetCornerSpeed(CoverCornerSpeed);
				cover->SetCamera(playerCamera);
				// 見た目（ゴーグルを付けた人型と、構えた時だけ右手に持つ麻酔銃）。PlayerControllerの姿勢を読むため、その後に追加する。
				std::vector<Game::Utility::HumanFigure::PartDefinition> playerExtras =
					Game::Utility::HumanFigure::CreateGoggleParts();
				playerExtras.push_back(Game::Utility::HumanFigure::CreateTranquilizerPart());
				auto* playerFigure = AddCharacterFigure(*m_player, "player", std::move(playerExtras), MakePlayerPalette());
				playerFigure->SetPlayerSource(pController);
				playerFigure->SetDebugLabel("主人公");
				// カバーは見た目の体の広がりで、体が全部壁の陰に入る所を決める。
				cover->SetFigure(playerFigure);
				// 足音（鬼が聞く物音と、スピーカーの効果音）。PlayerControllerの姿勢を読むため、その後に追加する。
				m_player->AddComponent<Game::Component::PlayerFootsteps>(pController, FootstepSoundPath);
				// 隠れ場所への出入り。隠れ場所と鬼の視界は、それらを作った後で登録する。
				m_player->AddComponent<Game::Component::PlayerHiding>(pController, playerFigure, playerCollider);
				// 麻酔銃。押し戻し後のカメラで撃つためLateUpdateで動き、鬼の視界（鬼のLateUpdate）より先に当たりを決める。
				auto* tranquilizer = m_player->AddComponent<Game::Component::PlayerTranquilizer>(pController, playerCamera);
				tranquilizer->SetMaxAmmo(TranquilizerAmmo);
				tranquilizer->SetRange(TranquilizerRange);
				tranquilizer->SetCooldownSeconds(TranquilizerCooldownSeconds);
				tranquilizer->SetSleepSeconds(TranquilizerSleepSeconds);
				tranquilizer->SetNoiseRadii(TranquilizerShotNoiseRadius, TranquilizerImpactNoiseRadius);
			}

			// 床を1区画ずつ敷く。床の継ぎ目と壁の配置間隔を同じCellSizeへ揃える。
			for (int row = 0; row < layoutRows / 2; ++row) {
				for (int column = 0; column < layoutColumns / 2; ++column) {
					m_grounds.push_back(CreateFloor(column * CellSize, row * CellSize));
				}
			}

			for (int row = 0; row < layoutRows; ++row) {
				for (int column = 0; column < layoutColumns; ++column) {
					// 区画の中心と柱の交点を除き、壁のある辺だけを生成する。
					if ((row % 2) == (column % 2)) { continue; }
					if (stage.Layout[row][column] != '#') { continue; }
					const bool isBoundary = row == 0 || column == 0 ||
						row == layoutRows - 1 || column == layoutColumns - 1;
					// wall.fbxはZ方向に長い。横の辺ではY軸へ90度回して配置する。
					const float yaw = (row % 2 == 0) ? PI * 0.5f : 0.0f;
					m_stageObjects.push_back(CreateWall(GridPosition(column, row), yaw,
						isBoundary && (row + column) % 4 == 1));
				}
			}

			// 壁の接合部を細い柱で揃える。壁のない交点には柱を置かない。
			for (int row = 0; row < layoutRows; row += 2) {
				for (int column = 0; column < layoutColumns; column += 2) {
					const auto hasWall = [&](int x, int z) {
						if (x < 0 || z < 0 || x >= layoutColumns || z >= layoutRows) { return false; }
						return stage.Layout[z][x] == '#';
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

			// 目標地点の見た目と、物陰の箱。
			m_stageObjects.push_back(CreateGoalMarker(goalCenter));
			for (const Vector3& position : stage.Crates) {
				m_stageObjects.push_back(CreateCrate(position));
			}

			// 隠れ場所を置き、主人公が出入りできるよう登録する。
			auto* playerHiding = m_player->GetComponent<Game::Component::PlayerHiding>();
			std::vector<const Game::Component::HidingSpot*> hidingSpots;
			for (const LockerPlacement& placement : stage.Lockers) {
				auto locker = CreateHidingSpot(placement.Position, placement.Yaw);
				auto* spot = locker->GetComponent<Game::Component::HidingSpot>();
				playerHiding->AddHidingSpot(spot);
				hidingSpots.push_back(spot);
				m_stageObjects.push_back(std::move(locker));
			}

			// 鬼を置く。巡回路は配置表の壁を避け、開始直後に主人公が視界へ入らない向きから歩き出す。
			Transform* playerTransform = m_player->GetComponent<Transform>();
			auto* playerController = m_player->GetComponent<Game::Component::PlayerController>();
			for (std::size_t i = 0; i < stage.Enemies.size(); ++i) {
				m_enemies.push_back(CreateEnemy(stage.Enemies[i].Label, stage.Enemies[i].Waypoints,
					playerTransform, playerController, playerHiding));
			}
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
			stageFlow->SetGoal(goalCenter, GoalHalfSize, PlayerRadius);
			for (const auto& enemy : m_enemies) {
				stageFlow->AddEnemy(enemy->GetComponent<Game::Component::EnemyController>());
			}
			// 表示とリトライはInitでStageFlowを参照するため、StageFlowの後に追加する。
			m_stageFlow->AddComponent<Game::Component::StageResultOverlay>(ResultFadeSeconds);
			m_stageFlow->AddComponent<Game::Component::RetryController>();

#ifdef _DEBUG
			// Debugビルドを --selftest 付きで起動した時だけ、自己検証を置く。全てを参照するので最後に作る。
			if (Game::Component::SelfTest::IsRequested()) {
				auto cover = CreateSelfTestBox(SelfTestLowCoverSize);
				auto cornerBox = CreateSelfTestBox(SelfTestCornerBoxSize);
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
				targets.Layout.assign(stage.Layout.begin(), stage.Layout.end());
				targets.Player = playerTransform;
				targets.PlayerControl = playerController;
				for (std::size_t i = 0; i < m_enemies.size(); ++i) {
					targets.Enemies.push_back({
						stage.Enemies[i].Label,
						m_enemies[i]->GetComponent<Game::Component::EnemyController>(),
						m_enemies[i]->GetComponent<Game::Component::EnemyVision>(),
						stage.Enemies[i].Waypoints });
				}
				targets.HidingSpots = std::move(hidingSpots);
				m_selfTest = std::make_unique<GameObject>();
				m_selfTest->AddComponent<Game::Component::StageCheck>(std::move(targets));
			}
#endif
			// --perf 付きで起動した時（Debug・Releaseどちらでも）は、性能の計測を置く。自己検証・ステージの検査とは同時に行わない。
			if (!m_selfTest && Game::Component::PerfProbe::IsRequested()) {
				m_selfTest = std::make_unique<GameObject>();
				m_selfTest->AddComponent<Game::Component::PerfProbe>(m_player->GetComponent<Game::Component::PlayerController>());
			}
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
