#include "StagePrefabs.h"

#include <string>

#include "PrefabSettings.h"
#include "../../Engine/Component/Collider/BoxCollider/BoxCollider.h"
#include "../../Engine/Component/DirectionalLight/DirectionalLight.h"
#include "../../Engine/Component/ModelRenderer/ModelRenderer.h"
#include "../../Engine/Component/TextureRenderer/TextureRenderer.h"
#include "../../Engine/Component/Transform/Transform.h"
#include "../../Engine/Resource/Model/ModelResource.h"
#include "../../Engine/Utility/Debug.h"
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

			// SFのモジュールキット。部品は1マスが4×4（モデルの単位）で、壁は「マスの西の辺（-X）に立ち、東（+X）を向いた板」として
			// 作られている。Y軸で回して、ほかの辺へ向ける（+90°で北の辺、-90°で南の辺、180°で東の辺）。
			constexpr const char* SciFiKitFolder = "Assets/Stage/SciFiKit/";
			constexpr float SciFiKitTileUnits = 4.0f;
			// ステージの1マスの幅（今のステージの格子と同じ）。
			constexpr float StageTileSize = 150.0f;

			// キットの部品を1つ作る（見た目だけ）。yawDegreesはY軸の回転。材質ごとの画像はモデルが持つので、TextureRendererは付けない。
			std::unique_ptr<GameObject> CreateSciFiKitPiece(
				const char* name, const Vector3& position, float yawDegrees, float scale)
			{
				auto object = std::make_unique<GameObject>();
				auto* transform = object->AddComponent<Transform>(position);
				transform->SetRotation(Quaternion::CreateFromYawPitchRoll(DirectX::XMConvertToRadians(yawDegrees), 0.0f, 0.0f));
				transform->SetScale(scale);
				object->AddComponent<ModelRenderer>(std::string(SciFiKitFolder) + name + ".fbx");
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

		std::vector<std::unique_ptr<GameObject>> CreateSciFiKitTrialRoom(const Vector3& origin)
		{
			std::vector<std::unique_ptr<GameObject>> objects;
			// 床の板を1枚読み、その幅がステージの1マスになる拡大率を決める（FBXの単位の扱いに左右されないよう、読んだ大きさから求める）。
			float scale = StageTileSize / SciFiKitTileUnits;
			{
				auto probe = CreateSciFiKitPiece("Platform_Metal", origin, 0.0f, 1.0f);
				const auto* model = probe->GetComponent<ModelRenderer>();
				if (!model || !model->GetModel() || model->GetModel()->GetBounds().Size.x <= 0.0f) {
					LogError("SFのキットの床（Platform_Metal.fbx）を読み込めません。Assets/Stage/SciFiKit を確かめてください。");
					return objects;
				}
				const Engine::Resource::ModelBounds& bounds = model->GetModel()->GetBounds();
				scale = StageTileSize / bounds.Size.x;
				LogInfo("SFのキット: 床の大きさ (" + std::to_string(bounds.Size.x) + ", " + std::to_string(bounds.Size.y) + ", " +
					std::to_string(bounds.Size.z) + ")、拡大率 " + std::to_string(scale));
			}
			const float tile = StageTileSize;
			const auto add = [&](const char* name, const Vector3& offset, float yawDegrees = 0.0f) {
				objects.push_back(CreateSciFiKitPiece(name, origin + offset, yawDegrees, scale));
			};

			// 床：3×3マス。中央の十字を金属の板、四隅を暗い板にする。
			for (int z = -1; z <= 1; ++z) {
				for (int x = -1; x <= 1; ++x) {
					const bool isCross = x == 0 || z == 0;
					add(isCross ? "Platform_Metal" : "Platform_DarkPlates", Vector3(x * tile, 0.0f, z * tile));
				}
			}
			// 壁：下（高さ0〜3）と上（高さ3〜5）を積む。西・東・北の3面。南は開けておく。
			for (int index = -1; index <= 1; ++index) {
				// 西（回さない）
				add("WallBand_Straight", Vector3(-tile, 0.0f, index * tile), 0.0f);
				add("TopCables_Straight", Vector3(-tile, 0.0f, index * tile), 0.0f);
				// 東（180°）。中央は窓のある壁。
				add(index == 0 ? "WallAstra_Straight_Flat_Window" : "WallAstra_Straight_Flat", Vector3(tile, 0.0f, index * tile), 180.0f);
				add("TopPlastic_Straight", Vector3(tile, 0.0f, index * tile), 180.0f);
				// 北（+90°）。中央は扉。
				if (index != 0) {
					add("WallAstra_Straight", Vector3(index * tile, 0.0f, tile), 90.0f);
					add("TopSimple_Straight", Vector3(index * tile, 0.0f, tile), 90.0f);
				}
			}
			// 扉：北の辺の中央。枠は辺の線の上に置き、扉は左右の2枚（片方を180°回す）。
			add("Door_Frame_Square", Vector3(0.0f, 0.0f, tile * 1.5f));
			add("Door_Simple", Vector3(0.0f, 0.0f, tile * 1.5f));
			add("Door_Simple", Vector3(0.0f, 0.0f, tile * 1.5f), 180.0f);
			// 柱：四隅と、南の開いた側の両端。
			add("Column_Simple", Vector3(-tile * 1.5f, 0.0f, tile * 1.5f));
			add("Column_Simple", Vector3(tile * 1.5f, 0.0f, tile * 1.5f));
			add("Column_Round", Vector3(-tile * 1.5f, 0.0f, -tile * 1.5f));
			add("Column_Round", Vector3(tile * 1.5f, 0.0f, -tile * 1.5f));
			add("Column_Pipes", Vector3(-tile * 0.5f, 0.0f, tile * 1.3f));
			// 小物：箱（原点が箱の中心なので、半分の高さだけ上げる）、樽、端末、収納箱。
			add("Prop_Crate3", Vector3(-110.0f, 0.5f * scale, 40.0f), 15.0f);
			add("Prop_Crate3", Vector3(-150.0f, 0.5f * scale, 85.0f), -10.0f);
			add("Prop_Crate4", Vector3(-110.0f, 1.5f * scale, 40.0f), 40.0f);
			add("Prop_Barrel_Large", Vector3(150.0f, 0.0f, 150.0f));
			add("Prop_Barrel_Large", Vector3(175.0f, 0.0f, 120.0f));
			add("Prop_Computer", Vector3(60.0f, 0.0f, 190.0f), 180.0f);
			add("Prop_Chest", Vector3(120.0f, 0.0f, -60.0f), -30.0f);

			// 床の当たり判定（南の外側にも立てるよう、部屋より広くする）。
			{
				constexpr float GroundThickness = 10.0f;
				auto ground = std::make_unique<GameObject>();
				ground->AddComponent<Transform>(origin);
				auto* collider = ground->AddComponent<BoxCollider>(
					Vector3(tile * 7.0f, GroundThickness, tile * 7.0f), Vector3(0.0f, -GroundThickness * 0.5f, 0.0f));
				ConfigureStaticGround(collider);
				objects.push_back(std::move(ground));
			}
			return objects;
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
