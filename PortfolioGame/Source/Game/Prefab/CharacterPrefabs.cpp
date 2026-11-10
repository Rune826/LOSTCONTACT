#include "CharacterPrefabs.h"

#include <string>

#include "PrefabSettings.h"
#include "../../Engine/Component/Animator/Animator.h"
#include "../../Engine/Component/Collider/CapsuleCollider/CapsuleCollider.h"
#include "../../Engine/Component/ModelRenderer/ModelRenderer.h"
#include "../../Engine/Component/SkinnedModelRenderer/SkinnedModelRenderer.h"
#include "../../Engine/Component/Transform/Transform.h"
#include "../../Engine/Manager/AnimationManager/AnimationManager.h"
#include "../../Engine/Manager/ModelManager/ModelManager.h"
#include "../../Engine/Resource/Model/SkinnedModelResource.h"
#include "../../Engine/Utility/Debug.h"
#include "../Component/CharacterFigure/CharacterFigure.h"
#include "../Component/CharacterPreview/CharacterPreview.h"
#include "../Component/EnemyAwarenessHud/EnemyAwarenessHud.h"
#include "../Component/EnemyController/EnemyController.h"
#include "../Component/EnemyVision/EnemyVision.h"
#include "../Component/PlayerCamera/PlayerCamera.h"
#include "../Component/PlayerController/PlayerController.h"
#include "../Component/PlayerCover/PlayerCover.h"
#include "../Component/PlayerFootsteps/PlayerFootsteps.h"
#include "../Component/PlayerHiding/PlayerHiding.h"
#include "../Component/PlayerTranquilizer/PlayerTranquilizer.h"
#include "../Utility/HumanFigure.h"

using namespace Engine;
using namespace Engine::Component;

namespace Game {
	namespace Prefab {
		namespace {
			// 足音の効果音。Pythonで合成した短い「ドン」という音（44.1kHz・モノラル・16bit）。
			constexpr const char* FootstepSoundPath = "Assets/Sounds/Footstep.wav";

			// 足元の丸い影。半径22の黒い円盤を、薄く（不透明度0.35）重ねる。
			constexpr float ShadowRadius = 22.0f;
			constexpr float ShadowOpacity = 0.35f;
			// 企画書「鬼の視界」の目の高さ。人型の目（腰から68）もほぼこの高さにある。
			constexpr float EnemyEyeHeight = 80.0f;
			// 気づきゲージは頭の少し上に出す。
			constexpr float EnemyGaugeHeight = PlayerHeight + 20.0f;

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

			// 企画書「見た目（初版の値）」の人型の色。主人公は濃紺の潜入服（頭は同じ色の頭巾で顔だけ出す）に橙のゴーグル、手足の先は濃い灰色。
			// 鬼は赤い体に白い角と黄色く光る目、脚は暗い赤。眠ると体が暗くなり目が消える（CharacterFigure）。
			Game::Component::CharacterFigure::Palette MakePlayerPalette()
			{
				using Role = Game::Utility::HumanFigure::Role;
				Game::Component::CharacterFigure::Palette palette;
				palette.Set(Role::Skin, Color(0.14f, 0.18f, 0.28f, 1.0f));
				palette.Set(Role::Face, Color(0.86f, 0.70f, 0.58f, 1.0f));
				palette.Set(Role::Torso, Color(0.16f, 0.21f, 0.32f, 1.0f));
				palette.Set(Role::Pelvis, Color(0.12f, 0.15f, 0.24f, 1.0f));
				palette.Set(Role::Arm, Color(0.16f, 0.21f, 0.32f, 1.0f));
				palette.Set(Role::Hand, Color(0.22f, 0.22f, 0.24f, 1.0f));
				palette.Set(Role::Leg, Color(0.12f, 0.15f, 0.24f, 1.0f));
				palette.Set(Role::Foot, Color(0.20f, 0.20f, 0.22f, 1.0f));
				palette.Set(Role::Accent, Color(1.0f, 0.55f, 0.15f, 1.0f));
				palette.Set(Role::Weapon, Color(0.28f, 0.28f, 0.30f, 1.0f));
				return palette;
			}

			Game::Component::CharacterFigure::Palette MakeOniPalette()
			{
				using Role = Game::Utility::HumanFigure::Role;
				Game::Component::CharacterFigure::Palette palette;
				palette.Set(Role::Skin, Color(0.78f, 0.22f, 0.20f, 1.0f));
				palette.Set(Role::Torso, Color(0.62f, 0.14f, 0.13f, 1.0f));
				palette.Set(Role::Pelvis, Color(0.32f, 0.08f, 0.08f, 1.0f));
				palette.Set(Role::Arm, Color(0.62f, 0.14f, 0.13f, 1.0f));
				palette.Set(Role::Hand, Color(0.78f, 0.22f, 0.20f, 1.0f));
				palette.Set(Role::Leg, Color(0.32f, 0.08f, 0.08f, 1.0f));
				palette.Set(Role::Foot, Color(0.12f, 0.10f, 0.10f, 1.0f));
				palette.Set(Role::Horn, Color(0.95f, 0.92f, 0.80f, 1.0f));
				palette.Set(Role::Eyes, Color(1.0f, 0.85f, 0.2f, 1.0f));
				return palette;
			}

			// 人型の部位（作ったモデルはModelManagerへ名前で登録し、全員で共有する）をModelRendererとして足し、
			// 関節で動かすCharacterFigureを最後に足す。extraPartsは主人公のゴーグルや鬼の角など。
			Game::Component::CharacterFigure* AddCharacterFigure(
				GameObject& object,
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
					shadow->SetDiffuseColorOverride(Color(0.0f, 0.0f, 0.0f, 1.0f));
					shadow->SetOpacity(ShadowOpacity);
				}
				return object.AddComponent<Game::Component::CharacterFigure>(std::move(renderers), shadow, palette, PlayerHeight);
			}
		}

		PlayerParts CreatePlayer(const Vector3& start)
		{
			PlayerParts parts;
			// カメラオブジェクトを生成。
			parts.Camera = std::make_unique<GameObject>();
			// プレイヤーオブジェクトを生成。
			parts.Player = std::make_unique<GameObject>();
			// カメラにトランスフォームコンポーネントを追加
			parts.Camera->AddComponent<Transform>();
			// プレイヤーにトランスフォームコンポーネントを追加。
			auto* pTransform = parts.Player->AddComponent<Transform>(start);
			// カメラにプレイヤーカメラコンポーネントを追加（追従対象をプレイヤーに設定）
			auto* playerCamera = parts.Camera->AddComponent<Game::Component::PlayerCamera>(pTransform);
			// 背丈90の仮プレイヤーを、頭の少し上の後方から見下ろす。
			playerCamera->SetFollowOffset(Vector3(0.0f, 110.0f, -120.0f));
			playerCamera->SetLookAtOffset(Vector3(0.0f, 70.0f, 0.0f));
			playerCamera->SetAimView(AimCameraDistance, AimShoulderOffset, AimBlendSeconds);
			playerCamera->SetPerspective(
				DirectX::XMConvertToRadians(60.0f),
				0.1f,
				2000.0f);
			auto* playerCollider = parts.Player->AddComponent<CapsuleCollider>(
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
				parts.Player->AddComponent<Game::Component::PlayerController>(
					playerCamera,
					playerCollider);
			pController->SetTurnSpeed(DirectX::XMConvertToRadians(540.0f));	// 1秒あたり540度回転する。
			// カバー。同じフレームのPlayerController::Updateが決めた入力の向きを読み、LateUpdateで壁の端に止めるため直後に追加する。
			auto* cover = parts.Player->AddComponent<Game::Component::PlayerCover>(pController, PlayerRadius);
			cover->SetEnterParameters(CoverReach, CoverPushSeconds, DirectX::XMConvertToRadians(CoverMaxAngleDegrees));
			cover->SetSideSpeed(CoverSideSpeed);
			cover->SetLeanParameters(CoverLeanDistance, CoverLeanSeconds);
			cover->SetCornerSpeed(CoverCornerSpeed);
			cover->SetCamera(playerCamera);
			// 見た目（ゴーグルを付けた人型と、構えた時だけ右手に持つ麻酔銃）。PlayerControllerの姿勢を読むため、その後に追加する。
			std::vector<Game::Utility::HumanFigure::PartDefinition> playerExtras =
				Game::Utility::HumanFigure::CreateGoggleParts();
			playerExtras.push_back(Game::Utility::HumanFigure::CreateTranquilizerPart());
			auto* playerFigure = AddCharacterFigure(*parts.Player, "player", std::move(playerExtras), MakePlayerPalette());
			playerFigure->SetPlayerSource(pController);
			// カバーは見た目の体の広がりで、体が全部壁の陰に入る所を決める。
			cover->SetFigure(playerFigure);
			// 足音（鬼が聞く物音と、スピーカーの効果音）。PlayerControllerの姿勢を読むため、その後に追加する。
			parts.Player->AddComponent<Game::Component::PlayerFootsteps>(pController, FootstepSoundPath);
			// 隠れ場所への出入り。隠れ場所と鬼の視界は、それらを作った後で登録する。
			parts.Player->AddComponent<Game::Component::PlayerHiding>(pController, playerFigure, playerCollider);
			// 麻酔銃。押し戻し後のカメラで撃つためLateUpdateで動き、鬼の視界（鬼のLateUpdate）より先に当たりを決める。
			auto* tranquilizer = parts.Player->AddComponent<Game::Component::PlayerTranquilizer>(pController, playerCamera);
			tranquilizer->SetMaxAmmo(TranquilizerAmmo);
			tranquilizer->SetRange(TranquilizerRange);
			tranquilizer->SetCooldownSeconds(TranquilizerCooldownSeconds);
			tranquilizer->SetSleepSeconds(TranquilizerSleepSeconds);
			tranquilizer->SetNoiseRadii(TranquilizerShotNoiseRadius, TranquilizerImpactNoiseRadius);
			return parts;
		}

		std::unique_ptr<GameObject> CreateEnemy(
			std::vector<Vector3> waypoints,
			Transform* player,
			const Game::Component::PlayerController* playerPosture,
			const Game::Component::PlayerHiding* playerHiding)
		{
			auto enemy = std::make_unique<GameObject>();
			// 鬼の位置と向きは巡回路の最初の地点から決まる（EnemyController）。Transformは保存しない。
			enemy->SetTransformDerived(true);
			enemy->AddComponent<Transform>(waypoints.empty() ? Vector3::Zero : waypoints.front());

			// 鬼は壁・柱に押し戻されて通り抜けず、プレイヤーとは押し合う。
			// 床とは判定せず、高さはEnemyControllerが巡回路の高さに保つ（重力を持たない）。
			auto* collider = enemy->AddComponent<CapsuleCollider>(
				PlayerRadius, PlayerHeight, Vector3(0.0f, PlayerHeight * 0.5f, 0.0f));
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

		std::unique_ptr<GameObject> CreateCharacterPreview(const CharacterPreviewDesc& desc)
		{
			if (!desc.ModelPath) {
				return nullptr;
			}
			auto object = std::make_unique<GameObject>();
			object->AddComponent<Transform>(
				desc.Position,
				Quaternion::CreateFromYawPitchRoll(desc.Yaw, 0.0f, 0.0f),
				Vector3::One);

			auto* renderer = object->AddComponent<SkinnedModelRenderer>(desc.ModelPath);
			if (!renderer->IsReady()) {
				Engine::LogError("確認用のキャラクターを読み込めませんでした: " + renderer->GetLastError());
				return nullptr;
			}
			// モデルの背丈（バインド姿勢の頭の上）を主人公の背丈に合わせる。Mixamoのモデルは左手座標系へ直すと-Zを向くので、
			// GameObjectの前（+Z）を向くよう半回転させる。TransformのScaleは1のままにする（当たり判定などへ影響させない）。
			const float modelHeight = renderer->GetModel()->GetBounds().Max.y;
			const float scale = modelHeight > 0.0f ? PlayerHeight / modelHeight : 1.0f;
			renderer->SetModelOffset(
				Matrix4x4::CreateScale(scale) * Matrix4x4::CreateRotationY(Engine::PI));

			auto* animator = object->AddComponent<Animator>();
			auto& animations = Engine::Manager::AnimationManager::Instance();
			std::vector<std::shared_ptr<Engine::Resource::AnimationClipResource>> clips;
			for (const char* clipPath : desc.ClipPaths) {
				auto clip = animations.LoadClip(clipPath);
				if (!clip) {
					Engine::LogError("確認用のモーションを読み込めませんでした: " + animations.GetLastError());
					continue;
				}
				clips.push_back(std::move(clip));
			}

			int upperLayer = -1;
			std::shared_ptr<Engine::Resource::AnimationClipResource> upperClip;
			if (desc.UpperBone && desc.UpperClipPath) {
				upperClip = animations.LoadClip(desc.UpperClipPath);
				if (!upperClip) {
					Engine::LogError("確認用の上半身のモーションを読み込めませんでした: " + animations.GetLastError());
				}
				else {
					upperLayer = animator->AddLayer(desc.UpperBone);
				}
			}
			object->AddComponent<Game::Component::CharacterPreview>(
				animator, std::move(clips), desc.SecondsPerClip, upperLayer, std::move(upperClip));
			return object;
		}
	} // namespace Prefab
} // namespace Game
