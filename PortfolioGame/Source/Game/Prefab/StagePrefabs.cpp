#include "StagePrefabs.h"

#include <string>

#include "PrefabKind.h"
#include "PrefabSettings.h"
#include "../../Engine/Component/Collider/BoxCollider/BoxCollider.h"
#include "../../Engine/Component/DirectionalLight/DirectionalLight.h"
#include "../../Engine/Component/LocalLight/LocalLight.h"
#include "../../Engine/Component/ModelRenderer/ModelRenderer.h"
#include "../../Engine/Component/ReflectionProbe/ReflectionProbe.h"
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

			// 物陰の箱。しゃがめば鬼の視線が通らない。見た目はSFのキットの箱（一辺100、原点が箱の中心）を縮めて使う。
			const Vector3 CrateSize(60.0f, 60.0f, 60.0f);
			constexpr float CrateModelSize = 100.0f;

			// 壁・床・柱の当たり判定の大きさ（Transformの拡大率を掛ける前）。以前使っていたBuilding Kitのモデルと同じ大きさにしてある
			// （幅200・高さ240。マップの拡大率0.75で区画幅150・高さ180になる）。見た目をSFのキットへ替えても、
			// 壁の位置・カバー・視線・巡回の道筋が変わらないようにするため。
			constexpr float WallLength = 200.0f;
			constexpr float WallHeight = 240.0f;
			constexpr float WallThickness = 10.0f;
			constexpr float WindowWallThickness = 20.0f;
			constexpr float FloorSize = 200.0f;
			constexpr float FloorModelThickness = 10.0f;
			constexpr float PillarSize = 40.0f;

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

			// SFのモジュールキット。部品は1マスが4×4（モデルの単位）で、壁は「マスの西の辺（-X）に立ち、東（+X）を向いた板」として
			// 作られている。Y軸で回して、ほかの辺へ向ける（+90°で北の辺、-90°で南の辺、180°で東の辺）。
			constexpr const char* SciFiKitFolder = "Assets/Stage/SciFiKit/";
			constexpr float SciFiKitTileUnits = 4.0f;
			// キットのFBXは cm 単位で、1マスが400。壁・床の当たり判定（1マス200）に合わせて半分に縮める。
			constexpr float SciFiKitModelScale = FloorSize / 400.0f;
			// 縮めた後の、キットの高さ（5 m → 250）と、マスの中心から辺までの距離。
			constexpr float SciFiKitHalfTile = FloorSize * 0.5f;
			// 窓のある壁の板は奥行きが深いので、表と裏の板が突き抜け合わないよう、面を中心からこの距離に置く。
			constexpr float WindowWallFaceOffset = 12.5f;
			// 柱の見た目（丸い柱、直径100・高さ500のモデル）の太さと高さ。Transformの拡大率（0.2, 0.75, 0.2）を掛ける前の値で、
			// 掛けた後に直径14・高さ187.5になる。
			constexpr float PillarVisualDiameter = 70.0f;
			constexpr float PillarVisualHeight = 250.0f;

			// キットの部品を、このGameObjectの見た目として足す。offsetは、部品のモデルに掛ける行列（Transformより先に掛かる）。
			// 材質ごとの画像はモデルが持つので、TextureRendererは付けない。
			ModelRenderer* AddSciFiKitModel(GameObject& object, const char* name, const Matrix4x4& offset)
			{
				auto* model = object.AddComponent<ModelRenderer>(std::string(SciFiKitFolder) + name + ".fbx");
				model->SetPoseOffset(offset);
				return model;
			}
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
			auto wall = std::make_unique<GameObject>();
			wall->AddComponent<Transform>()->SetScale(KitPieceScale);
			// 見た目：キットの壁は「マスの西の辺に立ち、東を向いた片面の板」。板をマスの半分だけ東へずらして面を中心へ寄せ、
			// 表（+X向き）と、それをY軸で180°回した裏（-X向き）の2枚を背中合わせに置く。下（高さ0〜3 m）と上（3〜5 m）を積む。
			// 面は、当たり判定の表面（厚みの半分）に合わせる。カバーで背中を付けた時に、体と壁の間が空かない。
			const float faceOffset = hasWindow ? WindowWallFaceOffset : WallThickness * 0.5f;
			const Matrix4x4 front =
				Matrix4x4::CreateScale(SciFiKitModelScale) *
				Matrix4x4::CreateTranslation(SciFiKitHalfTile + faceOffset, 0.0f, 0.0f);
			const Matrix4x4 back = front * Matrix4x4::CreateRotationY(Engine::PI);
			const char* lower = hasWindow ? "WallAstra_Straight_Flat_Window" : "WallAstra_Straight_Flat";
			for (const Matrix4x4& side : { front, back }) {
				AddSciFiKitModel(*wall, lower, side);
				AddSciFiKitModel(*wall, "TopSimple_Straight", side);
			}
			// 窓のある外壁も部屋の外へは通り抜けられない境界として扱う。
			auto* collider = wall->AddComponent<BoxCollider>(
				Vector3(hasWindow ? WindowWallThickness : WallThickness, WallHeight, WallLength),
				Vector3(0.0f, WallHeight * 0.5f, 0.0f));
			ConfigureStaticWall(collider);
			return wall;
		}

		std::unique_ptr<GameObject> CreateFloor()
		{
			auto floor = std::make_unique<GameObject>();
			floor->AddComponent<Transform>()->SetScale(KitPieceScale);
			// 見た目：キットの床は厚みの無い板。床の物は厚みの分だけ下げて置かれるので、板を当たり判定の上面まで上げる。
			AddSciFiKitModel(*floor, "Platform_Metal",
				Matrix4x4::CreateScale(SciFiKitModelScale) *
				Matrix4x4::CreateTranslation(0.0f, FloorModelThickness, 0.0f));
			auto* collider = floor->AddComponent<BoxCollider>(
				Vector3(FloorSize, FloorModelThickness, FloorSize),
				Vector3(0.0f, FloorModelThickness * 0.5f, 0.0f));
			ConfigureStaticGround(collider);
			return floor;
		}

		std::unique_ptr<GameObject> CreatePillar()
		{
			auto pillar = std::make_unique<GameObject>();
			pillar->AddComponent<Transform>()->SetScale(PillarScale);
			// 見た目：キットの丸い柱（直径100・高さ500）。柱のTransformは横だけ細く縮めてあるので、その分を見た目の側で戻す。
			AddSciFiKitModel(*pillar, "Column_Round",
				Matrix4x4::CreateScale(PillarVisualDiameter / 100.0f, PillarVisualHeight / 500.0f, PillarVisualDiameter / 100.0f));
			auto* collider = pillar->AddComponent<BoxCollider>(
				Vector3(PillarSize, WallHeight, PillarSize),
				Vector3(0.0f, WallHeight * 0.5f, 0.0f));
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
			// 見た目：キットの箱（原点が箱の中心）を一辺60へ縮め、底が床に付くよう半分の高さだけ上げる。
			AddSciFiKitModel(*crate, "Prop_Crate3",
				Matrix4x4::CreateScale(CrateSize / CrateModelSize) *
				Matrix4x4::CreateTranslation(0.0f, CrateSize.y * 0.5f, 0.0f));
			auto* collider = crate->AddComponent<BoxCollider>(CrateSize, Vector3(0.0f, CrateSize.y * 0.5f, 0.0f));
			ConfigureStaticWall(collider);
			return crate;
		}

		std::unique_ptr<GameObject> CreateProp(const PropDefinition& definition)
		{
			auto prop = std::make_unique<GameObject>();
			prop->AddComponent<Transform>();
			const Matrix4x4 scale = Matrix4x4::CreateScale(definition.Scale);
			auto* model = AddSciFiKitModel(*prop, definition.Model, scale);
			// 大きさは、読んだモデルから取る（部品ごとの数値を表に持たない）。読めなかった時は、見た目も当たり判定も無い物になる。
			const auto& resource = model->GetModel();
			if (!resource || !resource->HasBounds()) {
				LogError(std::string("小物の部品を読み込めません: ") + definition.Model);
				return prop;
			}
			const Engine::Resource::ModelBounds& bounds = resource->GetBounds();
			// 底が原点より下にある部品（原点が中心の箱、床へ埋める通気口など）は、底が床に付くよう上げる。
			const float lift = bounds.Min.y < 0.0f ? -bounds.Min.y * definition.Scale : 0.0f;
			if (lift > 0.0f) {
				model->SetPoseOffset(scale * Matrix4x4::CreateTranslation(0.0f, lift, 0.0f));
			}
			if (definition.IsSolid) {
				auto* collider = prop->AddComponent<BoxCollider>(
					bounds.Size * definition.Scale, bounds.Center * definition.Scale + Vector3(0.0f, lift, 0.0f));
				ConfigureStaticWall(collider);
			}
			return prop;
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

		std::unique_ptr<GameObject> CreateLamp()
		{
			auto lamp = std::make_unique<GameObject>();
			lamp->AddComponent<Transform>();
			// 見た目：キットの横長の照明器具（下向きに付ける物）。ステージの1マス150に合わせた大きさ（0.375倍）にする。
			AddSciFiKitModel(*lamp, "Prop_Light_Wide", Matrix4x4::CreateScale(StageTileSize / 400.0f));
			lamp->AddComponent<LocalLight>();
			return lamp;
		}

		std::unique_ptr<GameObject> CreateReflectionProbe()
		{
			auto probe = std::make_unique<GameObject>();
			probe->AddComponent<Transform>();
			probe->AddComponent<Engine::Component::ReflectionProbe>();
			return probe;
		}

		std::unique_ptr<GameObject> CreateStageFlow(
			Transform* player,
			Game::Component::PlayerController* playerController,
			Game::Component::PlayerHiding* playerHiding,
			Game::Component::PlayerHealth* playerHealth,
			const Vector3& goalCenter,
			float goalHalfSize,
			const std::vector<Game::Component::EnemyController*>& enemies)
		{
			auto flow = std::make_unique<GameObject>();
			auto* stageFlow = flow->AddComponent<Game::Component::StageFlow>(player, playerController);
			stageFlow->SetPlayerHealth(playerHealth);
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
			// 小物：表（PrefabKind）にある物を全部、ステージへ置く時と同じ作り方（CreateProp）で並べる。
			// 見た目・大きさ・当たり判定（物陰として使えるか）を、ここでまとめて確かめられる。
			struct PropPlacement {
				const char* Kind;
				Vector3 Offset;		// 部屋の中心から
				float YawDegrees;
			};
			const PropPlacement placements[] = {
				// 手前の列：当たり判定を持つ物
				{ "PropBarrel", Vector3(-205.0f, 0.0f, -20.0f), 0.0f },
				{ "PropComputer", Vector3(-140.0f, 0.0f, -20.0f), 0.0f },
				{ "PropChest", Vector3(-65.0f, 0.0f, -20.0f), 0.0f },
				{ "PropCrateLarge", Vector3(70.0f, 0.0f, -20.0f), 0.0f },
				{ "PropItemHolder", Vector3(130.0f, 0.0f, -20.0f), 0.0f },
				{ "PropFan", Vector3(180.0f, 0.0f, -70.0f), 0.0f },
				// 奥の列：飾り（当たり判定を持たない物）
				{ "PropCable", Vector3(-190.0f, 0.0f, 80.0f), 0.0f },
				{ "PropVent", Vector3(-100.0f, 0.0f, 80.0f), 0.0f },
				{ "PropAccessPoint", Vector3(0.0f, 0.0f, 80.0f), 90.0f },
				{ "PropVentBig", Vector3(95.0f, 0.0f, 80.0f), 0.0f },
				{ "PropVentSmall", Vector3(185.0f, 0.0f, 80.0f), 0.0f },
				// 幅のある物
				{ "PropPipeHolder", Vector3(0.0f, 0.0f, 165.0f), 0.0f },
				{ "PropCableLong", Vector3(0.0f, 0.0f, -85.0f), 90.0f },
			};
			for (const PropPlacement& placement : placements) {
				const PropDefinition* definition = FindPropDefinition(placement.Kind);
				if (!definition) {
					continue;
				}
				auto prop = CreateProp(*definition);
				auto* transform = prop->GetComponent<Transform>();
				transform->SetPosition(origin + placement.Offset);
				transform->SetRotation(
					Quaternion::CreateFromYawPitchRoll(DirectX::XMConvertToRadians(placement.YawDegrees), 0.0f, 0.0f));
				objects.push_back(std::move(prop));
			}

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

		std::unique_ptr<GameObject> CreateSelfTestWallPiece(const Vector3& size)
		{
			return CreateSelfTestBox(size);
		}
#endif
	} // namespace Prefab
} // namespace Game
