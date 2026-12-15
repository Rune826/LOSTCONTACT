//! @file StagePrefabs.cpp
//! @brief 部屋の物の組み立て方の実装

#include "StagePrefabs.h"

#include <string>

#include "../PrefabKind/PrefabKind.h"
#include "../PrefabSettings.h"
#include "../../../Engine/Component/Collider/BoxCollider/BoxCollider.h"
#include "../../../Engine/Component/DirectionalLight/DirectionalLight.h"
#include "../../../Engine/Component/LocalLight/LocalLight.h"
#include "../../../Engine/Component/ModelRenderer/ModelRenderer.h"
#include "../../../Engine/Component/ReflectionProbe/ReflectionProbe.h"
#include "../../../Engine/Component/Transform/Transform.h"
#include "../../../Engine/Resource/Model/ModelResource.h"
#include "../../../Engine/Utility/Debug/Debug.h"
#include "../../Component/HidingSpot/HidingSpot.h"
#include "../../Component/StageFlow/StageFlow.h"
#include "../../Component/StageResultOverlay/StageResultOverlay.h"

using namespace Engine;
using namespace Engine::Component;

namespace Game {
	namespace Prefab {
		namespace {
			//! 箱・ロッカー・目標地点の見た目に使うモデル。SampleCube（一辺20、原点中心）を伸ばして作る。
			constexpr const char* CubeModelPath = "Assets/Models/SampleCube.obj";
			constexpr float CubeModelSize = 20.0f;	//!< SampleCubeの一辺

			//! 隠れ場所（ロッカー）の大きさ。幅50・高さ110・奥行き40。
			//! @detail 暗い箱に、正面(+Z)へ明るい扉を付けて向きを示す。
			const Vector3 LockerSize(50.0f, 110.0f, 40.0f);
			const Color LockerBodyColor(0.20f, 0.28f, 0.22f, 1.0f);	//!< ロッカーの箱の色（暗い）
			const Color LockerDoorColor(0.45f, 0.55f, 0.47f, 1.0f);	//!< ロッカーの扉の色（明るい）
			constexpr float LockerDoorInset = 5.0f;					//!< 扉を箱の縁から内側へ寄せる幅
			constexpr float LockerDoorThickness = 2.0f;				//!< 扉の厚み
			//! 隠れ場所へ入れる、正面からの距離。
			//! @detail 企画書「隠れる（初版の値）」：正面から60以内でEを押すと入れる。
			constexpr float LockerUseDistance = 60.0f;
			//! 入る時にPlayerが立つ位置の、ロッカーの正面とPlayerの体の間の隙間（Playerは正面の、体が触れない位置に立つ）。
			constexpr float LockerFrontGap = 5.0f;

			//! 物陰の箱の大きさ。しゃがめばEnemyの視線が通らない。
			//! @detail 見た目はSFのキットの箱（一辺100、原点が箱の中心）を縮めて使う。
			const Vector3 CrateSize(60.0f, 60.0f, 60.0f);
			constexpr float CrateModelSize = 100.0f;	//!< SFのキットの箱の一辺

			//--------------------------------------------------------------
			//! @name 壁・床・柱の当たり判定の大きさ
			//! @detail Transformの拡大率を掛ける前の値。以前使っていたBuilding Kitのモデルと同じ大きさにしてある
			//! （幅200・高さ240。マップの拡大率0.75で区画幅150・高さ180になる）。
			//! 見た目をSFのキットへ替えても、壁の位置・カバー・視線・巡回の道筋が変わらないようにするため。
			//--------------------------------------------------------------
			//!@{

			constexpr float WallLength = 200.0f;			//!< 壁の長さ（Z方向）
			constexpr float WallHeight = 240.0f;			//!< 壁と柱の高さ
			constexpr float WallThickness = 10.0f;			//!< 壁の厚み（X方向）
			constexpr float WindowWallThickness = 20.0f;	//!< 窓のある壁の厚み（X方向）
			constexpr float FloorSize = 200.0f;				//!< 床の一辺
			constexpr float FloorModelThickness = 10.0f;	//!< 床の厚み
			constexpr float PillarSize = 40.0f;				//!< 柱の太さ（X・Z方向）

			//!@}

			//--------------------------------------------------------------
			//! @name 目標地点の印
			//! @detail 遠くからも見えるよう、印の上に薄く光る柱を立てる。
			//--------------------------------------------------------------
			//!@{

			constexpr float GoalPlateHeight = 1.0f;			//!< 床の印の厚み
			constexpr float GoalPillarWidth = 24.0f;		//!< 光る柱の太さ
			constexpr float GoalPillarHeight = 160.0f;		//!< 光る柱の高さ
			constexpr float GoalPillarOpacity = 0.35f;		//!< 光る柱の不透明度
			const Color GoalColor(1.0f, 0.9f, 0.35f, 1.0f);	//!< 印と柱の色

			//!@}

			//! 結果表示のフェードの秒数。
			constexpr float ResultFadeSeconds = 0.5f;

			//----------------------------------------------------------------------------
			//! 壁・柱・箱などの当たり判定を、動かない壁として設定する。
			//! @detail 部屋の固定物で当たり判定の設定がずれないよう、共通処理にまとめる。
			//! 壁・柱はPlayerとEnemyの両方を押し戻す（Enemyは壁を通り抜けない）。
			//! @param [in,out] collider 設定する当たり判定
			//----------------------------------------------------------------------------
			void ConfigureStaticWall(BoxCollider* collider)
			{
				collider->SetLayer(CollisionLayer::Wall);
				collider->SetLayerMask(LayerMask::FromLayers(
					{ CollisionLayer::Player, CollisionLayer::Enemy }));
				collider->SetStatic(true);
			}

			//----------------------------------------------------------------------------
			//! 床の当たり判定を、動かない地面として設定する。
			//! @detail PlayerとEnemyの両方を押し戻す。
			//! @param [in,out] collider 設定する当たり判定
			//----------------------------------------------------------------------------
			void ConfigureStaticGround(BoxCollider* collider)
			{
				collider->SetLayer(CollisionLayer::Ground);
				collider->SetLayerMask(LayerMask::FromLayers(
					{ CollisionLayer::Player, CollisionLayer::Enemy }));
				collider->SetStatic(true);
			}

			//! SFのモジュールキットの部品を置いてあるフォルダ。
			//! @detail 部品は1マスが4×4（モデルの単位）で、壁は「マスの西の辺（-X）に立ち、東（+X）を向いた板」として作られている。
			//! Y軸で回して、ほかの辺へ向ける（+90°で北の辺、-90°で南の辺、180°で東の辺）。
			constexpr const char* SciFiKitFolder = "Assets/Stage/SciFiKit/";
			constexpr float SciFiKitTileUnits = 4.0f;	//!< キットの1マスの幅（モデルの単位）
			//! キットの部品を縮める拡大率。
			//! @detail キットのFBXは cm 単位で、1マスが400。壁・床の当たり判定（1マス200）に合わせて半分に縮める。
			constexpr float SciFiKitModelScale = FloorSize / 400.0f;
			//! 縮めた後の、マスの中心から辺までの距離。
			//! @detail 縮めた後のキットの高さは、5 m → 250 になる。
			constexpr float SciFiKitHalfTile = FloorSize * 0.5f;
			//! 窓のある壁の板の面を、中心から置く距離。
			//! @detail 窓のある壁の板は奥行きが深いので、表と裏の板が突き抜け合わないよう、面を中心からこの距離に置く。
			constexpr float WindowWallFaceOffset = 12.5f;
			//! 柱の見た目（丸い柱、直径100・高さ500のモデル）の太さ。
			//! @detail Transformの拡大率（0.2, 0.75, 0.2）を掛ける前の値で、掛けた後に直径14・高さ187.5になる。
			constexpr float PillarVisualDiameter = 70.0f;
			//! 柱の見た目の高さ（Transformの拡大率を掛ける前）。
			constexpr float PillarVisualHeight = 250.0f;

			//----------------------------------------------------------------------------
			//! キットの部品を、このGameObjectの見た目として足す。
			//! @detail 材質ごとの画像はモデルが持つ。
			//! @param [in,out] object 見た目を足すGameObject
			//! @param [in]     name   キットの部品の名前（拡張子なし）
			//! @param [in]     offset 部品のモデルに掛ける行列（Transformより先に掛かる）
			//! @return 足したModelRenderer
			//----------------------------------------------------------------------------
			ModelRenderer* AddSciFiKitModel(GameObject& object, const char* name, const Matrix4x4& offset)
			{
				auto* model = object.AddComponent<ModelRenderer>(std::string(SciFiKitFolder) + name + ".fbx");
				model->SetPoseOffset(offset);
				return model;
			}
			//! ステージの1マスの幅（今のステージの格子と同じ）。
			constexpr float StageTileSize = 150.0f;

			//----------------------------------------------------------------------------
			//! キットの部品を1つ作る（見た目だけ）。
			//! @detail 材質ごとの画像はモデルが持つ。
			//! @param [in] name       キットの部品の名前（拡張子なし）
			//! @param [in] position   置く位置
			//! @param [in] yawDegrees Y軸の回転（度）
			//! @param [in] scale      拡大率
			//! @return 部品のGameObject
			//----------------------------------------------------------------------------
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
			//----------------------------------------------------------------------------
			//! 自己検証で使う灰色の箱を作る。
			//! @detail 床の下へ退かして作り、自己検証が使う時だけ所定の位置へ動かす。名前と種類は付けない。
			//! 当たり判定は壁と同じ設定にする。
			//! @param [in] size 箱の大きさ（底が原点）
			//! @return 箱のGameObject
			//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 壁を作る。
		//! @detail Z方向に長いので、横の辺ではY軸へ90度回して置く。表と裏の両面に板を置く。
		//----------------------------------------------------------------------------
		std::unique_ptr<GameObject> CreateWall(bool hasWindow)
		{
			auto wall = std::make_unique<GameObject>();
			wall->AddComponent<Transform>()->SetScale(KitPieceScale);
			// 見た目：キットの壁は「マスの西の辺に立ち、東を向いた片面の板」。
			// 板をマスの半分だけ東へずらして面を中心へ寄せ、表（+X向き）と、それをY軸で180°回した裏（-X向き）の2枚を背中合わせに置く。
			// 下（高さ0〜3 m）と上（3〜5 m）を積む。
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

		//----------------------------------------------------------------------------
		//! 床を作る。
		//! @detail 上面がY=0になるのは、マップで厚みの分だけ下げて置くため。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 壁の接合部に立てる細い柱を作る。
		//! @detail 当たり判定は壁と同じ設定にする。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 隠れ場所（ロッカー）を作る。
		//! @detail 正面は+Zで、向きはTransformの回転で決める。壁・柱と同じく、PlayerもEnemyも通り抜けない。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 物陰の箱（企画書「ステージ（初版の値）」：腰の高さの箱、高さ60）を作る。
		//! @detail 壁と同じく、PlayerもEnemyも通り抜けず、カメラとEnemyの視線と麻酔銃の弾を遮る。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 小物（PrefabKind.hの表の1行）を作る。
		//! @detail キットの部品を1つ、表の拡大率で置く。底が原点より下にある部品は、底が床に付くよう上げる。
		//! 当たり判定を持つ小物は、読んだモデルを包む箱を、壁や箱と同じ設定で付ける。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 目標地点の見た目（床の印と、半透明の柱）を作る。
		//! @detail 当たり判定は持たず、クリアの判定はStageFlowが位置で行う。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 平行光源を作る。
		//! @detail 位置を持たず（Transformも付けない）、Rendererの光を調整するだけ。
		//----------------------------------------------------------------------------
		std::unique_ptr<GameObject> CreateLight()
		{
			auto light = std::make_unique<GameObject>();
			light->AddComponent<DirectionalLight>();
			return light;
		}

		//----------------------------------------------------------------------------
		//! 照明（場所ごとの明かり）を作る。
		//! @detail 置いた位置から真下を照らすスポットライトと、照明器具の見た目。当たり判定は持たない。
		//----------------------------------------------------------------------------
		std::unique_ptr<GameObject> CreateLamp()
		{
			auto lamp = std::make_unique<GameObject>();
			lamp->AddComponent<Transform>();
			// 見た目：キットの横長の照明器具（下向きに付ける物）。ステージの1マス150に合わせた大きさ（0.375倍）にする。
			AddSciFiKitModel(*lamp, "Prop_Light_Wide", Matrix4x4::CreateScale(StageTileSize / 400.0f));
			lamp->AddComponent<LocalLight>();
			return lamp;
		}

		//----------------------------------------------------------------------------
		//! 反射のプローブ（IBL）を作る。
		//! @detail 置いた位置から周りの景色を撮り、箱の中の物の環境光と映り込みに使う。見た目も当たり判定も持たない。
		//----------------------------------------------------------------------------
		std::unique_ptr<GameObject> CreateReflectionProbe()
		{
			auto probe = std::make_unique<GameObject>();
			probe->AddComponent<Transform>();
			probe->AddComponent<Engine::Component::ReflectionProbe>();
			return probe;
		}

		//----------------------------------------------------------------------------
		//! ステージの決着（StageFlow）と結果表示・リトライを作る。
		//! @detail PlayerとEnemyのLateUpdateの後で判定するため、それらより後に作る。
		//! 引数はどれも非所有参照で、作った物はこれらより先に破棄する。
		//----------------------------------------------------------------------------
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
			// 決着の後の扱い（倒れた時の表示とメニュー・クリア画面への切り替え）はInitでStageFlowを参照するため、
			// StageFlowの後に追加する。
			flow->AddComponent<Game::Component::StageResultOverlay>(ResultFadeSeconds);
			return flow;
		}

		//----------------------------------------------------------------------------
		//! SFのモジュールキットの確認用の小部屋（`--kitpreview`）を組む。
		//! @detail キットは `Assets/Stage/SciFiKit`（Quaternius Modular Sci-Fi MegaKit、CC0）。
		//! originを床の中心にして、3×3マス（1マス150）の部屋を組む。南（-Z）の壁は置かず、そこから中を見られる。
		//! 小物は、表（PrefabKind）にある物を全部並べる（ステージへ置く時と同じ作りなので、当たり判定を持つ小物は物陰として試せる）。
		//! 壁は見た目だけで、ほかに床の当たり判定を持つ。名前と種類は付けないので、保存もヒエラルキーへの表示もされない。
		//----------------------------------------------------------------------------
		std::vector<std::unique_ptr<GameObject>> CreateSciFiKitTrialRoom(const Vector3& origin)
		{
			std::vector<std::unique_ptr<GameObject>> objects;
			// 床の板を1枚読み、その幅がステージの1マスになる拡大率を決める
			// （FBXの単位の扱いに左右されないよう、読んだ大きさから求める）。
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
		//----------------------------------------------------------------------------
		//! 自己検証で使う低い物陰（幅80・高さ60・厚さ10）を作る。
		//! @detail しゃがめば視線が通らない高さ。床の下へ退かして作り、自己検証が使う時だけ所定の位置へ動かす。
		//----------------------------------------------------------------------------
		std::unique_ptr<GameObject> CreateSelfTestLowCover()
		{
			return CreateSelfTestBox(Vector3(80.0f, 60.0f, 10.0f));
		}

		//----------------------------------------------------------------------------
		//! カバーで角を回り込む確認用の高い箱（60×110×60）を作る。
		//! @detail どの面にも体が全部隠れる。床の下へ退かして作り、自己検証が使う時だけ所定の位置へ動かす。
		//----------------------------------------------------------------------------
		std::unique_ptr<GameObject> CreateSelfTestCornerBox()
		{
			return CreateSelfTestBox(Vector3(60.0f, 110.0f, 60.0f));
		}

		//----------------------------------------------------------------------------
		//! 自己検証で使う仮の壁を、大きさを決めて作る。
		//! @detail 出口を押さえる確認用の小部屋を組む。床の下へ退かして作り、自己検証が使う時だけ所定の位置へ動かす。
		//----------------------------------------------------------------------------
		std::unique_ptr<GameObject> CreateSelfTestWallPiece(const Vector3& size)
		{
			return CreateSelfTestBox(size);
		}
#endif
	} // namespace Prefab
} // namespace Game
