#include "GameScene.h"

#include <Windows.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cwchar>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include "../../../Engine/Application/Application.h"
#include "../../../Engine/Component/Collider/BoxCollider/BoxCollider.h"
#include "../../../Engine/Component/Collider/CapsuleCollider/CapsuleCollider.h"
#include "../../../Engine/Component/DirectionalLight/DirectionalLight.h"
#include "../../../Engine/Component/ModelRenderer/ModelRenderer.h"
#include "../../../Engine/Component/TextureRenderer/TextureRenderer.h"
#include "../../../Engine/Component/Transform/Transform.h"
#include "../../../Engine/Editor/JsonPropertyVisitor.h"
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
#include "../../Manager/SceneManager/SceneManager.h"
#include "../../Utility/HumanFigure.h"
#include "../SceneDocument.h"
#include "../SceneType.h"

using namespace Engine::Component;
using namespace Engine::Manager;

namespace {
	using Game::Scene::Json;
	using Game::Scene::SceneObjectRecord;
	using Game::Scene::StageDocument;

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

	// Building KitのFBXは幅200、高さ240。0.75倍で区画幅150、高さ180に揃える。
	constexpr float KitScale = 0.75f;
	constexpr float CellSize = 200.0f * KitScale;
	constexpr float WallHeight = 240.0f * KitScale;
	constexpr float FloorThickness = 10.0f * KitScale;
	constexpr const char* KitTexture = "Assets/BuildingKit/FBX/Textures/colormap.png";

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


	// 種類の名前。シーンのJSONの "kind" と GameObject::GetKind で使い、どの組み立て方で作るかを決める。
	// 変えると保存済みのJSONを読めなくなる。
	namespace Kind {
		constexpr const char* Camera = "Camera";
		constexpr const char* Player = "Player";
		constexpr const char* Floor = "Floor";
		constexpr const char* Wall = "Wall";
		constexpr const char* Pillar = "Pillar";
		constexpr const char* Goal = "Goal";
		constexpr const char* Crate = "Crate";
		constexpr const char* Locker = "Locker";
		constexpr const char* Light = "Light";
		constexpr const char* Enemy = "Enemy";
		constexpr const char* StageFlow = "StageFlow";
	}

	// エディタのヒエラルキーに出す、種類の表示名。
	const char* GetKindDisplayLabel(std::string_view kind) noexcept
	{
		if (kind == Kind::Camera) { return "カメラ"; }
		if (kind == Kind::Player) { return "主人公"; }
		if (kind == Kind::Floor) { return "床"; }
		if (kind == Kind::Wall) { return "壁"; }
		if (kind == Kind::Pillar) { return "柱"; }
		if (kind == Kind::Goal) { return "目標地点"; }
		if (kind == Kind::Crate) { return "箱"; }
		if (kind == Kind::Locker) { return "隠れ場所"; }
		if (kind == Kind::Light) { return "平行光源"; }
		if (kind == Kind::Enemy) { return "鬼"; }
		if (kind == Kind::StageFlow) { return "進行"; }
		return "その他";
	}

	Engine::Vector3 GridPosition(int column, int row)
	{
		// 左上の区画の中心が(0, 0, 0)となり、壁の境界は区画幅の半分ずつずれる。
		return Engine::Vector3(
			(column - 1) * CellSize * 0.5f,
			0.0f,
			(row - 1) * CellSize * 0.5f);
	}

	// ---------------------------------------------------------------------------------------------
	// 種類ごとの組み立て。どれも原点に、その種類の初期の拡大率で作る。位置・向き・拡大率は、作った後に
	// 保存データ（SceneObjectRecord）のTransformの値で決まる。
	// ---------------------------------------------------------------------------------------------
	const Engine::Vector3 KitPieceScale(KitScale, KitScale, KitScale);
	const Engine::Vector3 PillarScale(0.2f, KitScale, 0.2f);

	std::unique_ptr<Engine::GameObject> CreateKitPiece(
		const char* fileName,
		const Engine::Vector3& scale = KitPieceScale)
	{
		auto object = std::make_unique<Engine::GameObject>();
		// 表示だけでなく当たり判定も同じ向きへ回すため、回転と拡大率はTransform側に持つ。
		auto* transform = object->AddComponent<Transform>();
		transform->SetScale(scale);
		object->AddComponent<ModelRenderer>(
			std::string("Assets/BuildingKit/FBX/") + fileName);
		object->AddComponent<TextureRenderer>(KitTexture);
		return object;
	}

	// 壁。wall.fbxはZ方向に長いので、横の辺ではY軸へ90度回して置く。
	std::unique_ptr<Engine::GameObject> CreateWall(bool hasWindow)
	{
		auto wall = CreateKitPiece(hasWindow ? "wall-window-square.fbx" : "wall.fbx");
		// 窓のある外壁も部屋の外へは通り抜けられない境界として扱う。
		auto* collider = wall->AddComponent<BoxCollider>(wall->GetComponent<ModelRenderer>());
		ConfigureStaticWall(collider);
		return wall;
	}

	// 床。床モデルは原点から上へ10あるため、その厚み（FloorThickness）だけ下げて置くと上面がY=0に揃う。
	std::unique_ptr<Engine::GameObject> CreateFloor()
	{
		auto floor = CreateKitPiece("floor.fbx");
		auto* collider = floor->AddComponent<BoxCollider>(floor->GetComponent<ModelRenderer>());
		ConfigureStaticGround(collider);
		return floor;
	}

	// 壁の接合部を揃える細い柱。
	std::unique_ptr<Engine::GameObject> CreatePillar()
	{
		auto pillar = CreateKitPiece("column-thin.fbx", PillarScale);
		auto* collider = pillar->AddComponent<BoxCollider>(pillar->GetComponent<ModelRenderer>());
		ConfigureStaticWall(collider);
		return pillar;
	}

	// 隠れ場所（ロッカー）。正面は+Zで、向きはTransformの回転で決める。壁・柱と同じく、主人公も鬼も通り抜けない。
	std::unique_ptr<Engine::GameObject> CreateHidingSpot()
	{
		auto locker = std::make_unique<Engine::GameObject>();
		locker->AddComponent<Transform>();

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

	std::unique_ptr<Engine::GameObject> CreateCrate()
	{
		auto crate = std::make_unique<Engine::GameObject>();
		crate->AddComponent<Transform>();
		auto* model = crate->AddComponent<ModelRenderer>(PlayerModelPath);
		model->SetPoseOffset(
			Engine::Matrix4x4::CreateScale(CrateSize / SampleCubeSize) *
			Engine::Matrix4x4::CreateTranslation(0.0f, CrateSize.y * 0.5f, 0.0f));
		model->SetDiffuseColorOverride(CrateColor);
		auto* collider = crate->AddComponent<BoxCollider>(CrateSize, Engine::Vector3(0.0f, CrateSize.y * 0.5f, 0.0f));
		ConfigureStaticWall(collider);
		return crate;
	}

	// 目標地点の見た目（床の印と、半透明の柱）。当たり判定は持たず、クリアの判定はStageFlowが位置で行う。
	std::unique_ptr<Engine::GameObject> CreateGoalMarker()
	{
		auto goal = std::make_unique<Engine::GameObject>();
		goal->AddComponent<Transform>();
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

	// 平行光源。位置を持たず、Rendererの光を調整するだけ。
	std::unique_ptr<Engine::GameObject> CreateLight()
	{
		auto light = std::make_unique<Engine::GameObject>();
		light->AddComponent<DirectionalLight>();
		return light;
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
				// 部位の色と姿勢はCharacterFigureが決めるので、インスペクターと保存データには出さない。
				renderer->SetEditorHidden(true);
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
			shadow->SetEditorHidden(true);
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
		// 鬼の位置と向きは巡回路の最初の地点から決まる（EnemyController）。Transformは保存しない。
		enemy->SetTransformDerived(true);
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
		vision->SetEyeHeight(EnemyEyeHeight);
		// 頭は背丈の少し下、胴は背丈の半分へ視線を通す。しゃがむと両方が低くなる。
		vision->SetTargetSightHeights(PlayerHeight - 10.0f, PlayerHeight * 0.5f);
		vision->SetTargetCrouchSightHeights(PlayerCrouchHeight - 5.0f, PlayerCrouchHeight * 0.5f);
		vision->SetTargetPosture(playerPosture);
		vision->SetTargetHiding(playerHiding);
		auto* controller = enemy->AddComponent<Game::Component::EnemyController>(std::move(waypoints));
		// 追跡中は、主人公の体と鬼の体が触れる手前で止まる。その距離で捕獲が成立する。
		controller->SetChaseStopDistance(EnemyChaseStopDistance);
		controller->SetWakeSuspicion(EnemyWakeSuspicion);
		enemy->AddComponent<Game::Component::EnemyAwarenessHud>(EnemyGaugeHeight);
		// 見た目（角と光る目の付いた赤い人型）。EnemyControllerの状態（追跡・眠り）を読むため、その後に追加する。
		auto* figure = AddCharacterFigure(*enemy, "oni", Game::Utility::HumanFigure::CreateOniParts(), MakeOniPalette());
		figure->SetEnemySource(controller);
		return enemy;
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
				if (std::string_view(GetKindDisplayLabel(record.Kind)) == "その他") {
					Engine::LogError("知らない種類の物は作れません: " + record.Name + "（" + record.Kind + "）");
				}
			}
			const SceneObjectRecord& cameraRecord = *FindSingleRecord(*records, Kind::Camera);
			const SceneObjectRecord& playerRecord = *FindSingleRecord(*records, Kind::Player);
			const SceneObjectRecord& goalRecord = *FindSingleRecord(*records, Kind::Goal);
			const SceneObjectRecord& stageFlowRecord = *FindSingleRecord(*records, Kind::StageFlow);

			{
				// カメラオブジェクトを生成。
				m_camera = std::make_unique<GameObject>();
				// プレイヤーオブジェクトを生成。
				m_player = std::make_unique<GameObject>();
				// カメラにトランスフォームコンポーネントを追加
				m_camera->AddComponent<Transform>();
				// プレイヤーにトランスフォームコンポーネントを追加。開始位置は保存データの主人公の位置。
				auto* pTransform = m_player->AddComponent<Transform>(ReadRecordPosition(playerRecord));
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
				auto enemy = CreateEnemy(record.Name.c_str(), ReadRecordWaypoints(record),
					playerTransform, playerController, playerHiding);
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
			// カメラは追加した時（Init）に、追従の位置を読み込む前の値で行列を作っている。編集中はUpdateが走らないので、
			// 壁などを置き終えたここで追従し直し、エディタのゲーム窓にも開始時の視点が映るようにする。
			if (auto* playerCamera = m_camera->GetComponent<Game::Component::PlayerCamera>()) {
				playerCamera->RefollowTarget();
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
