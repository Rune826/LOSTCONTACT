#include "StagePrefabs.h"

#include <string>

#include "PrefabSettings.h"
#include "../../Engine/Component/Collider/BoxCollider/BoxCollider.h"
#include "../../Engine/Component/DirectionalLight/DirectionalLight.h"
#include "../../Engine/Component/ModelRenderer/ModelRenderer.h"
#include "../../Engine/Component/TextureRenderer/TextureRenderer.h"
#include "../../Engine/Component/Transform/Transform.h"
#include "../Component/HidingSpot/HidingSpot.h"
#include "../Component/RetryController/RetryController.h"
#include "../Component/StageFlow/StageFlow.h"
#include "../Component/StageResultOverlay/StageResultOverlay.h"

using namespace Engine;
using namespace Engine::Component;

namespace Game {
	namespace Prefab {
		namespace {
			constexpr const char* KitTexture = "Assets/BuildingKit/FBX/Textures/colormap.png";
			// 箱・ロッカー・目標地点は、SampleCube（一辺20、原点中心）を伸ばして作る。
			constexpr const char* CubeModelPath = "Assets/Models/SampleCube.obj";
			constexpr float CubeModelSize = 20.0f;

			// 隠れ場所（ロッカー）。幅50・高さ110・奥行き40の暗い箱に、正面(+Z)へ明るい扉を付けて向きを示す。
			// 企画書「隠れる（初版の値）」：正面から60以内でEを押すと入れる。主人公は正面の、体が触れない位置に立つ。
			const Vector3 LockerSize(50.0f, 110.0f, 40.0f);
			const Color LockerBodyColor(0.20f, 0.28f, 0.22f, 1.0f);
			const Color LockerDoorColor(0.45f, 0.55f, 0.47f, 1.0f);
			constexpr float LockerDoorInset = 5.0f;
			constexpr float LockerDoorThickness = 2.0f;
			constexpr float LockerUseDistance = 60.0f;
			constexpr float LockerFrontGap = 5.0f;

			// 物陰の箱。しゃがめば鬼の視線が通らない。
			const Vector3 CrateSize(60.0f, 60.0f, 60.0f);
			const Color CrateColor(0.55f, 0.42f, 0.28f, 1.0f);

			// 目標地点の印。遠くからも見えるよう、印の上に薄く光る柱を立てる。
			constexpr float GoalPlateHeight = 1.0f;
			constexpr float GoalPillarWidth = 24.0f;
			constexpr float GoalPillarHeight = 160.0f;
			constexpr float GoalPillarOpacity = 0.35f;
			const Color GoalColor(1.0f, 0.9f, 0.35f, 1.0f);

			// 結果表示のフェードの秒数。
			constexpr float ResultFadeSeconds = 0.5f;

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

			std::unique_ptr<GameObject> CreateKitPiece(
				const char* fileName,
				const Vector3& scale = KitPieceScale)
			{
				auto object = std::make_unique<GameObject>();
				// 表示だけでなく当たり判定も同じ向きへ回すため、回転と拡大率はTransform側に持つ。
				auto* transform = object->AddComponent<Transform>();
				transform->SetScale(scale);
				object->AddComponent<ModelRenderer>(
					std::string("Assets/BuildingKit/FBX/") + fileName);
				object->AddComponent<TextureRenderer>(KitTexture);
				return object;
			}

#ifdef _DEBUG
			std::unique_ptr<GameObject> CreateSelfTestBox(const Vector3& size)
			{
				auto cover = std::make_unique<GameObject>();
				cover->AddComponent<Transform>(Vector3(0.0f, -1000.0f, 0.0f));
				auto* model = cover->AddComponent<ModelRenderer>(CubeModelPath);
				model->SetPoseOffset(
					Matrix4x4::CreateScale(size / CubeModelSize) *
					Matrix4x4::CreateTranslation(0.0f, size.y * 0.5f, 0.0f));
				model->SetDiffuseColorOverride(Color(0.55f, 0.55f, 0.55f, 1.0f));
				auto* collider = cover->AddComponent<BoxCollider>(size, Vector3(0.0f, size.y * 0.5f, 0.0f));
				ConfigureStaticWall(collider);
				return cover;
			}
#endif
		}

		std::unique_ptr<GameObject> CreateWall(bool hasWindow)
		{
			auto wall = CreateKitPiece(hasWindow ? "wall-window-square.fbx" : "wall.fbx");
			// 窓のある外壁も部屋の外へは通り抜けられない境界として扱う。
			auto* collider = wall->AddComponent<BoxCollider>(wall->GetComponent<ModelRenderer>());
			ConfigureStaticWall(collider);
			return wall;
		}

		std::unique_ptr<GameObject> CreateFloor()
		{
			auto floor = CreateKitPiece("floor.fbx");
			auto* collider = floor->AddComponent<BoxCollider>(floor->GetComponent<ModelRenderer>());
			ConfigureStaticGround(collider);
			return floor;
		}

		std::unique_ptr<GameObject> CreatePillar()
		{
			auto pillar = CreateKitPiece("column-thin.fbx", PillarScale);
			auto* collider = pillar->AddComponent<BoxCollider>(pillar->GetComponent<ModelRenderer>());
			ConfigureStaticWall(collider);
			return pillar;
		}

		// 壁・柱と同じく、主人公も鬼も通り抜けない。
		std::unique_ptr<GameObject> CreateHidingSpot()
		{
			auto locker = std::make_unique<GameObject>();
			locker->AddComponent<Transform>();

			auto* body = locker->AddComponent<ModelRenderer>(CubeModelPath);
			body->SetPoseOffset(
				Matrix4x4::CreateScale(LockerSize / CubeModelSize) *
				Matrix4x4::CreateTranslation(0.0f, LockerSize.y * 0.5f, 0.0f));
			body->SetDiffuseColorOverride(LockerBodyColor);
			const Vector3 doorSize(
				LockerSize.x - LockerDoorInset * 2.0f, LockerSize.y - LockerDoorInset * 2.0f, LockerDoorThickness);
			auto* door = locker->AddComponent<ModelRenderer>(CubeModelPath);
			door->SetPoseOffset(
				Matrix4x4::CreateScale(doorSize / CubeModelSize) *
				Matrix4x4::CreateTranslation(0.0f, LockerSize.y * 0.5f, LockerSize.z * 0.5f + LockerDoorThickness * 0.5f));
			door->SetDiffuseColorOverride(LockerDoorColor);

			auto* collider = locker->AddComponent<BoxCollider>(LockerSize, Vector3(0.0f, LockerSize.y * 0.5f, 0.0f));
			ConfigureStaticWall(collider);
			locker->AddComponent<Game::Component::HidingSpot>(
				LockerSize.z * 0.5f + PlayerRadius + LockerFrontGap, LockerUseDistance);
			return locker;
		}

		// 壁と同じく、主人公も鬼も通り抜けず、カメラと鬼の視線と麻酔銃の弾を遮る。
		std::unique_ptr<GameObject> CreateCrate()
		{
			auto crate = std::make_unique<GameObject>();
			crate->AddComponent<Transform>();
			auto* model = crate->AddComponent<ModelRenderer>(CubeModelPath);
			model->SetPoseOffset(
				Matrix4x4::CreateScale(CrateSize / CubeModelSize) *
				Matrix4x4::CreateTranslation(0.0f, CrateSize.y * 0.5f, 0.0f));
			model->SetDiffuseColorOverride(CrateColor);
			auto* collider = crate->AddComponent<BoxCollider>(CrateSize, Vector3(0.0f, CrateSize.y * 0.5f, 0.0f));
			ConfigureStaticWall(collider);
			return crate;
		}

		std::unique_ptr<GameObject> CreateGoalMarker()
		{
			auto goal = std::make_unique<GameObject>();
			goal->AddComponent<Transform>();
			auto* plate = goal->AddComponent<ModelRenderer>(CubeModelPath);
			// 床（上面Y=0）と重なってちらつかないよう、印は床から少しだけ浮かせる。
			plate->SetPoseOffset(
				Matrix4x4::CreateScale(GoalHalfSize * 2.0f / CubeModelSize, GoalPlateHeight / CubeModelSize, GoalHalfSize * 2.0f / CubeModelSize) *
				Matrix4x4::CreateTranslation(0.0f, GoalPlateHeight * 0.5f + 0.5f, 0.0f));
			plate->SetDiffuseColorOverride(GoalColor);
			auto* pillar = goal->AddComponent<ModelRenderer>(CubeModelPath);
			pillar->SetPoseOffset(
				Matrix4x4::CreateScale(GoalPillarWidth / CubeModelSize, GoalPillarHeight / CubeModelSize, GoalPillarWidth / CubeModelSize) *
				Matrix4x4::CreateTranslation(0.0f, GoalPillarHeight * 0.5f, 0.0f));
			pillar->SetDiffuseColorOverride(GoalColor);
			pillar->SetOpacity(GoalPillarOpacity);
			return goal;
		}

		std::unique_ptr<GameObject> CreateLight()
		{
			auto light = std::make_unique<GameObject>();
			light->AddComponent<DirectionalLight>();
			return light;
		}

		std::unique_ptr<GameObject> CreateStageFlow(
			Transform* player,
			Game::Component::PlayerController* playerController,
			Game::Component::PlayerHiding* playerHiding,
			const Vector3& goalCenter,
			float goalHalfSize,
			const std::vector<Game::Component::EnemyController*>& enemies)
		{
			auto flow = std::make_unique<GameObject>();
			auto* stageFlow = flow->AddComponent<Game::Component::StageFlow>(player, playerController);
			stageFlow->SetCaptureDistance(CaptureDistance);
			stageFlow->SetPlayerHiding(playerHiding);
			stageFlow->SetGoal(goalCenter, goalHalfSize, PlayerRadius);
			for (Game::Component::EnemyController* enemy : enemies) {
				stageFlow->AddEnemy(enemy);
			}
			// 表示とリトライはInitでStageFlowを参照するため、StageFlowの後に追加する。
			flow->AddComponent<Game::Component::StageResultOverlay>(ResultFadeSeconds);
			flow->AddComponent<Game::Component::RetryController>();
			return flow;
		}

#ifdef _DEBUG
		std::unique_ptr<GameObject> CreateSelfTestLowCover()
		{
			return CreateSelfTestBox(Vector3(80.0f, 60.0f, 10.0f));
		}

		std::unique_ptr<GameObject> CreateSelfTestCornerBox()
		{
			return CreateSelfTestBox(Vector3(60.0f, 110.0f, 60.0f));
		}
#endif
	} // namespace Prefab
} // namespace Game
