#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <string>
#include <utility>
#include <vector>
#include "Game.h"
#include "FrameTime.h"
#include "../../Engine/Application/Application.h"
#include "../../Engine/Component/Collider/Collider.h"
#include "../../Engine/Component/LocalLight/LocalLight.h"
#include "../../Engine/Component/ModelRenderer/ModelRenderer.h"
#include "../../Engine/Component/ReflectionProbe/ReflectionProbe.h"
#include "../../Engine/Component/SkinnedModelRenderer/SkinnedModelRenderer.h"
#include "../../Engine/Component/Transform/Transform.h"
#include "../../Engine/Editor/SceneEditor.h"
#include "../../Engine/GameObject/GameObject.h"
#include "../../Engine/Renderer/AmbientOcclusionRenderer.h"
#include "../../Engine/Renderer/GraphicsSettings.h"
#include "../../Engine/Renderer/ReflectionProbeRenderer.h"
#include "../../Engine/Renderer/Renderer.h"
#include "../../Engine/Resource/Model/ModelResource.h"
#include "../../Engine/Utility/Debug.h"
#include "../../Engine/Utility/DirectInput.h"
#include "../../Engine/Utility/DisplayPacer.h"
#include "../../Engine/Utility/ImGuiSystem.h"
#include "../../Engine/Utility/FpsController.h"
#include "../../Engine/Utility/FrameProfiler.h"
#include "../../Engine/Utility/FrameRateLimit.h"
#include "../Manager/FlashLightManager/FlashLightManager.h"
#include "../Manager/NavigationManager/NavigationManager.h"
#include "../Manager/SceneManager/SceneManager.h"
#include "../Component/StageResultOverlay/StageResultOverlay.h"
#include "../Utility/DiagnosticRun.h"
#include "../../Engine/Manager/AnimationManager/AnimationManager.h"
#include "../../Engine/Manager/ModelManager/ModelManager.h"
#include "../../Engine/Manager/ShaderManager/ShaderManager.h"
#include "../../Engine/Manager/TextureManager/TextureManager.h"
#include "../../Engine/Manager/EffectManager/EffectManager.h"
#include "../../Engine/Manager/ColliderManager/ColliderManager.h"
#include "../../Engine/Manager/GameObjectManager/GameObjectManager.h"
#include "../../Engine/Manager/InputManager/InputManager.h"
#include "../../Engine/Manager/AudioManager/AudioManager.h"

using namespace Engine;
using namespace Engine::Manager;
using namespace Game::Manager;

namespace {
	// 影を落とす範囲（シャドウマップで覆う球）を、動かない当たり判定（床・壁・柱・箱など）の広がりから決める。
	// 動く物（プレイヤー・警備兵）は使わない。使うと、歩くたびに範囲が変わって影の縁がちらつく。
	// 範囲が少し変わっただけで影が揺れないよう、中心と半径は切りのよい値へ丸める。
	bool ComputeShadowRange(Vector3& outCenter, float& outRadius)
	{
		constexpr float RangeStep = 64.0f;
		constexpr float RangeMargin = 64.0f;
		bool hasBounds = false;
		Vector3 minimum;
		Vector3 maximum;
		for (GameObject* object : GameObjectManager::Instance().GetGameObjects()) {
			if (!object) {
				continue;
			}
			auto* collider = object->GetComponent<Engine::Component::Collider>();
			if (!collider || !collider->IsActive() || !collider->IsStatic() || !collider->SyncBounds()) {
				continue;
			}
			const Engine::Component::AxisAlignedBoundingBox& bounds = collider->GetBroadPhaseBounds();
			if (!hasBounds) {
				minimum = bounds.Min;
				maximum = bounds.Max;
				hasBounds = true;
			}
			else {
				minimum = Vector3::Min(minimum, bounds.Min);
				maximum = Vector3::Max(maximum, bounds.Max);
			}
		}
		if (!hasBounds) {
			return false;
		}
		const Vector3 center = (minimum + maximum) * 0.5f;
		outCenter = Vector3(
			std::round(center.x / RangeStep) * RangeStep,
			std::round(center.y / RangeStep) * RangeStep,
			std::round(center.z / RangeStep) * RangeStep);
		const float radius = (maximum - minimum).Length() * 0.5f + RangeMargin;
		outRadius = std::ceil(radius / RangeStep) * RangeStep;
		return true;
	}

	// 動かない物の配置の「しるし」。位置・向き・大きさを全部まぜた値で、前のフレームと違えば、どれかが動いた・増えた・減った。
	// 明かりが焼いておいた影を描き直すきっかけに使う（エディタで壁を動かした時など）。
	std::uint64_t HashStaticScene(const std::vector<GameObject*>& staticObjects)
	{
		std::uint64_t hash = 1469598103934665603ull;
		const auto mix = [&hash](float value) {
			std::uint32_t bits = 0;
			std::memcpy(&bits, &value, sizeof(bits));
			hash = (hash ^ bits) * 1099511628211ull;
		};
		for (GameObject* object : staticObjects) {
			const auto* transform = object->GetComponent<Engine::Component::Transform>();
			if (!transform) {
				continue;
			}
			const Vector3 position = transform->GetPosition();
			const Quaternion rotation = transform->GetRotation();
			const Vector3 scale = transform->GetScale();
			for (const float value : { position.x, position.y, position.z, rotation.x, rotation.y, rotation.z, rotation.w, scale.x, scale.y, scale.z }) {
				mix(value);
			}
			// 置き方が同じでも、形が変われば影も変わる：モデルの差し替え・見た目だけの拡大や向き（エディタで小物の大きさを
			// 変えた時など）・表示の入り切りも、しるしへ入れる。
			if (const auto* model = object->GetComponent<Engine::Component::ModelRenderer>()) {
				const std::uintptr_t modelAddress = reinterpret_cast<std::uintptr_t>(model->GetModel().get());
				hash = (hash ^ static_cast<std::uint64_t>(modelAddress)) * 1099511628211ull;
				hash = (hash ^ (model->IsActive() ? 1ull : 0ull)) * 1099511628211ull;
				const Matrix4x4& pose = model->GetPoseOffset();
				for (const float value : { pose._11, pose._12, pose._13, pose._21, pose._22, pose._23, pose._31, pose._32, pose._33, pose._41, pose._42, pose._43 }) {
					mix(value);
				}
			}
		}
		return hash;
	}

	// 影を描くために、今のフレームの物を3つに分けて持つ。
	//   明かり　　：LocalLightを持つ物
	//   動く物　　：動く当たり判定を持つ物と、骨で動かすモデルの物（プレイヤー・警備兵）。毎フレーム位置や姿勢が変わる
	//   動かない物：見た目のモデルを持つ、それ以外の物（壁・床・柱・箱・小物・照明器具）
	// カメラや進行役のように、描かれない物はどれにも入れない（カメラは毎フレーム動くので、動かない物に数えると、
	// 動くたびに全部の影を焼き直すことになる）。
	struct RenderLists {
		std::vector<Engine::Component::LocalLight*> Lights;
		std::vector<Engine::Component::ReflectionProbe*> Probes;
		std::vector<GameObject*> StaticObjects;
		std::vector<GameObject*> MovingObjects;
	};
	RenderLists s_renderLists;

	// 動く物の、影を落とす範囲の球（足元から上へ上げた点を中心に、伸ばした腕や持ち物まで入る半径）。
	constexpr float MovingCasterCenterHeight = 45.0f;
	constexpr float MovingCasterRadius = 90.0f;

	void GatherRenderLists()
	{
		s_renderLists.Lights.clear();
		s_renderLists.Probes.clear();
		s_renderLists.StaticObjects.clear();
		s_renderLists.MovingObjects.clear();
		for (GameObject* object : GameObjectManager::Instance().GetGameObjects()) {
			if (!object) {
				continue;
			}
			if (auto* light = object->GetComponent<Engine::Component::LocalLight>()) {
				s_renderLists.Lights.push_back(light);
			}
			if (auto* probe = object->GetComponent<Engine::Component::ReflectionProbe>()) {
				s_renderLists.Probes.push_back(probe);
			}
			const auto* collider = object->GetComponent<Engine::Component::Collider>();
			if ((collider && collider->IsActive() && !collider->IsStatic()) ||
				object->GetComponent<Engine::Component::SkinnedModelRenderer>()) {
				s_renderLists.MovingObjects.push_back(object);
			}
			else if (object->GetComponent<Engine::Component::ModelRenderer>()) {
				s_renderLists.StaticObjects.push_back(object);
			}
		}
		// 動かない物の配置が前のフレームと違えば、焼いた影（平行光源・明かりごと）を全部描き直させる。
		// 警備兵が経路を引くメッシュも、壁や箱が動いていれば組み立て直す（エディタで止めたまま物を動かした時。
		// Sceneの作り直しは通らないので、ここで気づく）。メッシュの側でも当たり判定の置き方を見比べ、変わっていなければ何もしない。
		static std::uint64_t lastStaticHash = 0;
		const std::uint64_t staticHash = HashStaticScene(s_renderLists.StaticObjects);
		if (staticHash != lastStaticHash) {
			lastStaticHash = staticHash;
			Renderer::InvalidateLocalShadows();
			NavigationManager::Instance().RebuildIfChanged();
		}
	}

	bool IsInList(const std::vector<GameObject*>& list, const GameObject& object)
	{
		return std::find(list.begin(), list.end(), &object) != list.end();
	}

	// 影を落とさせる動かない物か。描画設定で「薄い物は影を落とさない」にしている時は、床に張り付いた薄い物
	// （ケーブル・通気口・床の板。床の近くに置かれていて、高さがこれより低い物）を外す。影がほとんど見えないのに、
	// 焼く時に描く数が増えるため。宙に浮いた薄い物（照明器具）は、影が床や壁へ離れて落ちて目に付くので、外さない。
	bool IsStaticShadowCaster(GameObject& object)
	{
		constexpr float ThinObjectHeight = 12.0f;
		constexpr float ThinObjectMaxBaseHeight = 20.0f;
		if (!IsInList(s_renderLists.StaticObjects, object)) {
			return false;
		}
		if (GraphicsSettings::Instance().Get().ThinObjectsCastShadow) {
			return true;
		}
		const auto* model = object.GetComponent<Engine::Component::ModelRenderer>();
		const auto* transform = object.GetComponent<Engine::Component::Transform>();
		if (!model || !transform || !model->GetModel() || !model->GetModel()->HasBounds() ||
			transform->GetPosition().y > ThinObjectMaxBaseHeight) {
			return true;
		}
		// 見た目用の追加の拡大（小物は部品を縮めて置く）も含めた、ワールドでの高さ。
		const Matrix4x4& pose = model->GetPoseOffset();
		const float poseScaleY = Vector3(pose._21, pose._22, pose._23).Length();
		const float height = model->GetModel()->GetBounds().Size.y * poseScaleY * std::abs(transform->GetScale().y);
		return height >= ThinObjectHeight;
	}

	// 平行光源の影。動かない物は、配置・光の向き・範囲が変わった時だけ焼く。動く物は毎フレーム、焼いた地図の上へ描き足す
	// （前のフレームで描いた所だけを焼いた地図から戻してから描くので、地図全体を描き直さない）。
	void UpdateDirectionalShadow()
	{
		Vector3 shadowCenter;
		float shadowRadius = 0.0f;
		// 始められない時（影が無効・光が無効・動かない物が無い）は、影なしで描かれる（前のフレームの地図も使わせない）。
		if (!ComputeShadowRange(shadowCenter, shadowRadius)) {
			Renderer::PrepareShadowPass(Vector3::Zero, 0.0f);
			return;
		}
		if (!Renderer::PrepareShadowPass(shadowCenter, shadowRadius)) {
			return;
		}
		if (Renderer::NeedsStaticShadowBake() && Renderer::BeginStaticShadowPass()) {
			GameObjectManager::Instance().DrawShadowCasters([](GameObject& object) {
				return IsStaticShadowCaster(object);
			});
			Renderer::EndShadowPass();
		}
		static std::vector<Renderer::ShadowCaster> casters;
		casters.clear();
		for (GameObject* object : s_renderLists.MovingObjects) {
			if (const auto* transform = object->GetComponent<Engine::Component::Transform>()) {
				casters.push_back({ transform->GetPosition() + Vector3(0.0f, MovingCasterCenterHeight, 0.0f), MovingCasterRadius });
			}
		}
		if (Renderer::BeginMovingShadowPass(casters.empty() ? nullptr : casters.data(), static_cast<uint32_t>(casters.size()))) {
			GameObjectManager::Instance().DrawShadowCasters([](GameObject& object) {
				return IsInList(s_renderLists.MovingObjects, object);
			});
			Renderer::EndShadowPass();
		}
		Renderer::FinishShadowPass();
	}

	// 今のフレームで、明かりを上限まで選んで減らしたか（反射のプローブを撮る時に、プローブに近い明かりへ選び直すかを決める）。
	bool s_isLocalLightsReduced = false;

	// 明かりの値を集めて、Rendererへ渡す。一度に計算する数（描画設定の上限）より多い時は、originに近い順に選ぶ。
	// 選んで減らした時はtrueを返す（originが変わると、渡す明かりも変わる）。
	// includeFlashesなら、一瞬だけ光る明かり（銃口の閃光。FlashLightManager）を先に入れる（上限で切られない）。
	// 反射のプローブを撮る時は入れない（一瞬の光を写し込まない）。
	bool SendLocalLights(const Vector3& origin, bool includeFlashes = true)
	{
		using Engine::Component::LocalLight;
		const std::size_t maximumLights = static_cast<std::size_t>((std::min)(
			static_cast<int>(Renderer::MaxLocalLights), GraphicsSettings::Instance().Get().MaxLocalLights));
		static std::vector<std::pair<float, LocalLightData>> entries;
		entries.clear();
		for (const LocalLight* light : s_renderLists.Lights) {
			LocalLightData data;
			if (light->BuildLightData(data)) {
				entries.emplace_back(Vector3::DistanceSquared(origin, light->GetPosition()), data);
			}
		}
		const bool isReduced = entries.size() > maximumLights;
		if (isReduced) {
			std::sort(entries.begin(), entries.end(), [](const auto& left, const auto& right) { return left.first < right.first; });
			entries.resize(maximumLights);
		}
		static std::vector<LocalLightData> selected;
		selected.clear();
		if (includeFlashes) {
			FlashLightManager::Instance().AppendLightData(selected);
		}
		// 一瞬の明かりの分だけ、場所ごとの明かりの枠を減らす（減らした分は、originから遠い物から外れる）。
		const std::size_t flashCount = (std::min)(selected.size(), maximumLights);
		selected.resize(flashCount);
		const std::size_t room = maximumLights - flashCount;
		if (entries.size() > room) {
			if (!isReduced) {
				std::sort(entries.begin(), entries.end(), [](const auto& left, const auto& right) { return left.first < right.first; });
			}
			entries.resize(room);
		}
		for (const auto& entry : entries) {
			selected.push_back(entry.second);
		}
		Renderer::SetLocalLights(selected.empty() ? nullptr : selected.data(), static_cast<uint32_t>(selected.size()));
		return isReduced;
	}

	// 全ての場所ごとの明かり（LocalLight）について、必要な影を描いてから、まとめてRendererへ渡す。
	//
	// 影：スポットライトごとに、明かりから見た距離を1枚の地図へ描く。壁や物の向こうへ光を届かせないため。
	// ・動かない物の影は、一度焼いたらそのまま使う。動かない物の配置が変わった時と、明かりを動かした時だけ焼き直す。
	// ・動く物が、明かりの照らす範囲へ入っている間は、毎フレーム、焼いた地図を写した上へ、その動く物だけを描き足す（人物の影）。
	//   出て行ったら、焼いた地図へ戻す。
	// ・焼く時は、その明かりの照らす範囲の近くにある物だけを描く。
	//
	// 一度に計算する数（描画設定の上限）より明かりが多い時は、カメラに近い順に選ぶ（カメラの位置は、直前に描いた時の物）。
	void UpdateLocalLights()
	{
		using Engine::Component::LocalLight;
		using Engine::Component::Transform;
		// 動かない物の、照らす範囲からの余裕（物の中心から端までの長さの見込み。拡大した物は、その分だけ広げる）。
		constexpr float StaticCasterMargin = 160.0f;
		// 動く物の、照らす範囲からの余裕（体の幅と、伸ばした腕の分）。
		constexpr float MovingCasterMargin = 45.0f;
		const std::uint32_t sceneVersion = Renderer::GetStaticSceneVersion();
		const GraphicsSettingsData& graphics = GraphicsSettings::Instance().Get();
		// カメラの位置（直前に描いた時の物）。
		const Vector3 eye = Renderer::GetCurrentViewMatrix().Invert().Translation();

		for (LocalLight* light : s_renderLists.Lights) {
			Matrix4x4 view;
			Matrix4x4 projection;
			if (!light->BuildShadowView(view, projection)) {
				continue;
			}
			// 動かない物を焼く（古くなった時だけ）。
			if (light->NeedsShadowUpdate(sceneVersion) &&
				Renderer::BeginLocalShadowPass(light->GetShadowSlot(), Renderer::LocalShadowPass::Static, view, projection)) {
				GameObjectManager::Instance().DrawShadowCasters([&](GameObject& object) {
					if (!IsStaticShadowCaster(object)) {
						return false;
					}
					const auto* transform = object.GetComponent<Transform>();
					if (!transform) {
						return false;
					}
					const Vector3 scale = transform->GetScale();
					const float size = (std::max)({ 1.0f, std::abs(scale.x), std::abs(scale.y), std::abs(scale.z) });
					return light->IsNearCone(transform->GetPosition(), StaticCasterMargin * size);
				});
				Renderer::EndLocalShadowPass();
				light->MarkShadowDrawn(sceneVersion);
			}
			// 照らす範囲へ入っている動く物。描画設定で絞っている時は、カメラから遠い明かりと、照らす範囲が画面に映っていない
			// 明かりには描き足さない（人物の影が見えない・ほとんど見えない所）。
			static std::vector<GameObject*> nearMovers;
			nearMovers.clear();
			bool drawsMovers = true;
			if (graphics.MovingShadowDistance > 0.0f &&
				Vector3::Distance(eye, light->GetPosition()) > graphics.MovingShadowDistance) {
				drawsMovers = false;
			}
			if (drawsMovers && graphics.MovingShadowOnlyOnScreen) {
				Vector3 litCenter;
				float litRadius = 0.0f;
				light->GetLitSphere(litCenter, litRadius);
				drawsMovers = Renderer::IsSphereInView(litCenter, litRadius);
			}
			for (GameObject* object : s_renderLists.MovingObjects) {
				const auto* transform = object->GetComponent<Transform>();
				if (drawsMovers && transform && light->IsNearCone(transform->GetPosition(), MovingCasterMargin)) {
					nearMovers.push_back(object);
				}
			}
			// 動く物を描き足す（照らす範囲に居る間は毎フレーム）。居なくなったら、焼いた地図へ戻す。
			if (!nearMovers.empty()) {
				if (Renderer::BeginLocalShadowPass(light->GetShadowSlot(), Renderer::LocalShadowPass::Moving, view, projection)) {
					GameObjectManager::Instance().DrawShadowCasters([&](GameObject& object) {
						return IsInList(nearMovers, object);
					});
					Renderer::EndLocalShadowPass();
					light->SetHasMovingShadow(true);
				}
			}
			else if (light->HasMovingShadow()) {
				Renderer::RestoreLocalShadow(light->GetShadowSlot());
				light->SetHasMovingShadow(false);
			}
		}

		// 明かりの値を集めて渡す（影を描いた後なので、影の地図の番号と行列も入る）。
		s_isLocalLightsReduced = SendLocalLights(eye);
	}

	// 値の並びをまぜる（FNV-1a 64ビット）。
	std::uint64_t MixHash(std::uint64_t hash, const void* data, std::size_t size) noexcept
	{
		const auto* bytes = static_cast<const unsigned char*>(data);
		for (std::size_t index = 0; index < size; ++index) {
			hash ^= bytes[index];
			hash *= 1099511628211ull;
		}
		return hash;
	}

	// 反射のプローブ（IBL）。周りの景色（動かない物）を撮り、シェーダーへ渡す。
	// 撮るのは、動かない物の配置と見た目・明かり（平行光源と照明の値）が変わった時、プローブを動かした時、画像を作り直した時だけ。
	// ・使える画像がまだ無いプローブ（ステージを読み込んだ直後・リトライの直後・描画設定で画像を作り直した後）は、そのフレームに全部撮る。
	//   1つずつ撮ると、揃うまでの数フレーム、撮れた部屋と撮れていない部屋（上下2色の環境光）が混ざり、部屋ごとに明るさが切り替わって見える。
	// ・前の画像が残っていて、古くなっただけのプローブ（エディタで照明や物を動かした時）は、1フレームに1つずつ撮り直す
	//   （撮り直すまでは、前の画像を使う。動かしている間、毎フレーム全部を撮り直さないため）。
	// 撮る時は、照明の影と平行光源の影がもう描いてあるので、ふつうの光の計算で描ける（UpdateLocalLightsの後に呼ぶ）。
	// ただし、影は「焼いた地図」（動かない物だけ）を読ませる。人物は撮らないので、人物の影だけが写るのを避ける。
	// 明かりは、プローブに近い順に選び直して渡す（明かりが上限より多い時、カメラに近い明かりだけで撮ると、
	// 遠い部屋のプローブに、その部屋の照明が写らない）。
	void UpdateReflectionProbes()
	{
		using Engine::Component::ReflectionProbe;
		ReflectionProbeRenderer::ApplyGraphicsSettings();
		if (!ReflectionProbeRenderer::IsAvailable() || s_renderLists.Probes.empty()) {
			ReflectionProbeRenderer::SetProbes(nullptr, 0);
			return;
		}
		// 撮った景色が古くなったかを見分ける値。
		std::uint64_t environmentKey = 1469598103934665603ull;
		const std::uint32_t sceneVersion = Renderer::GetStaticSceneVersion();
		const std::uint32_t generation = ReflectionProbeRenderer::GetGeneration();
		environmentKey = MixHash(environmentKey, &sceneVersion, sizeof(sceneVersion));
		environmentKey = MixHash(environmentKey, &generation, sizeof(generation));
		const LIGHT light = Renderer::GetLight();
		environmentKey = MixHash(environmentKey, &light, sizeof(light));
		// 動かない物の見た目（色・金属・粗さの置き換え、透明度）。配置のしるし（GetStaticSceneVersion）には入っていないので、
		// エディタで床の金属を変えた時などに撮り直すよう、ここで入れる。1つの物が、見た目のモデルを何個も持つ事がある（壁）。
		for (GameObject* object : s_renderLists.StaticObjects) {
			for (const auto& component : object->GetComponents()) {
				const auto* model = dynamic_cast<const Engine::Component::ModelRenderer*>(component.get());
				if (!model) {
					continue;
				}
				const Color& color = model->GetDiffuseColorOverride();
				const float values[] = {
					model->GetOpacity(),
					model->HasDiffuseColorOverride() ? 1.0f : 0.0f, color.x, color.y, color.z,
					model->HasSurfaceOverride() ? 1.0f : 0.0f, model->GetMetallicOverride(), model->GetRoughnessOverride() };
				environmentKey = MixHash(environmentKey, values, sizeof(values));
			}
		}
		for (const Engine::Component::LocalLight* localLight : s_renderLists.Lights) {
			LocalLightData data;
			if (localLight->BuildLightData(data)) {
				// 色・位置・向き・範囲だけ（影の地図の番号や行列は、撮った景色に関係しない）。
				environmentKey = MixHash(environmentKey, &data.PositionRange, sizeof(Vector4) * 4);
			}
		}

		bool hasRefreshed = false;		// 古くなっただけのプローブを、このフレームにもう撮り直したか
		bool hasCaptured = false;
		bool hasReselectedLights = false;
		for (ReflectionProbe* probe : s_renderLists.Probes) {
			if (!probe->NeedsCapture(environmentKey)) {
				continue;
			}
			const bool hasImage = probe->HasImage();
			if (hasImage && hasRefreshed) {
				continue;
			}
			const Vector3 position = probe->GetPosition();
			if (!hasCaptured) {
				hasCaptured = true;
				Renderer::SetStaticShadowMapsOnly(true);
			}
			// 明かりが上限より多い時は、このプローブに近い順に選び直す（SetLocalLightsがt2を付け直すので、焼いた地図へ替え直す）。
			// 一瞬の明かり（銃口の閃光）が出ている時も、それを抜いて渡し直す（映り込みと環境光に、一瞬の光を残さない）。
			if (hasReselectedLights || s_isLocalLightsReduced || FlashLightManager::Instance().GetCount() > 0) {
				hasReselectedLights = true;
				SendLocalLights(position, false);
				Renderer::SetStaticShadowMapsOnly(true);
			}
			for (uint32_t face = 0; face < 6; ++face) {
				if (ReflectionProbeRenderer::BeginCaptureFace(face, position)) {
					GameObjectManager::Instance().Draw([](GameObject& object) {
						return IsInList(s_renderLists.StaticObjects, object);
					});
					ReflectionProbeRenderer::EndCaptureFace();
				}
			}
			ReflectionProbeRenderer::FinishCapture(probe->GetSlot());
			probe->MarkCaptured(environmentKey);
			hasRefreshed = hasRefreshed || hasImage;
		}
		if (hasCaptured) {
			// 本番の描画のために、カメラに近い明かりと、使う地図（人物の影つき）へ戻す。
			if (hasReselectedLights) {
				SendLocalLights(Renderer::GetCurrentViewMatrix().Invert().Translation());
			}
			Renderer::SetStaticShadowMapsOnly(false);
		}

		static std::vector<ReflectionProbeRenderer::ProbeData> probes;
		probes.clear();
		for (const ReflectionProbe* probe : s_renderLists.Probes) {
			ReflectionProbeRenderer::ProbeData data;
			if (probe->BuildProbeData(data)) {
				probes.push_back(data);
			}
		}
		ReflectionProbeRenderer::SetProbes(probes.empty() ? nullptr : probes.data(), static_cast<uint32_t>(probes.size()));
	}
}

namespace Game {
	namespace {
		// 起動を始めた時刻（起動の内訳を出すために覚える）。
		std::chrono::steady_clock::time_point s_startupBegin{};

		// 起動引数に指定の文字列が含まれているか。
		bool HasCommandLineOption(const wchar_t* option) noexcept
		{
			const wchar_t* commandLine = GetCommandLineW();
			return commandLine && std::wcsstr(commandLine, option) != nullptr;
		}

		// 起動引数 --fps=N（1〜1000）の N。無い・範囲の外なら0。
		// 付けると、画面のリフレッシュレートに合わせるのをやめ、毎秒 N コマになるよう待つ（コマの数で動きが変わらない事を確かめる時に使う）。
		// 起動した後は、シーンエディタのツールバーでも変えられる（→ Engine::FrameRateLimit）。
		int ReadRequestedFps() noexcept
		{
			constexpr const wchar_t* Option = L"--fps=";
			const wchar_t* commandLine = GetCommandLineW();
			const wchar_t* found = commandLine ? std::wcsstr(commandLine, Option) : nullptr;
			if (!found) {
				return 0;
			}
			const long value = std::wcstol(found + std::wcslen(Option), nullptr, 10);
			return value >= FrameRateLimit::MinimumFps && value <= FrameRateLimit::MaximumFps ? static_cast<int>(value) : 0;
		}

		// 起動引数 --display=windowed / borderless / fullscreen で選んだ画面への出し方。無ければ false。
		bool ReadRequestedDisplayMode(DisplayMode& mode) noexcept
		{
			if (HasCommandLineOption(L"--display=windowed")) {
				mode = DisplayMode::Windowed;
				return true;
			}
			if (HasCommandLineOption(L"--display=borderless")) {
				mode = DisplayMode::Borderless;
				return true;
			}
			if (HasCommandLineOption(L"--display=fullscreen")) {
				mode = DisplayMode::Fullscreen;
				return true;
			}
			return false;
		}

		// 画面への出し方を、描画設定の値に合わせる（毎フレーム、BackBufferの作り直しより前に呼ぶ）。
		// 変わった時：画面を独占していればやめてから、窓の形を変える。大きさの変更はWM_SIZEで届き、同じフレームで作り直される。
		// フルスクリーンの時：独占していなければ（切り替えた直後・ほかのアプリから戻った時）、窓が前にある間に独占し直す。
		// 独占できなかった時は、枠の無い窓のまま描き、1秒ほど置いてもう一度試す。
		void ApplyDisplayMode()
		{
			static int s_fullscreenRetryCountdown = 0;
			constexpr int FullscreenRetryFrames = 60;
			const GraphicsSettings& settings = GraphicsSettings::Instance();
			// 窓の大きさ（窓の時はすぐ置き直す。窓でない時は、次に窓へ戻した時に使う）。出し方を変えるより先に合わせる。
			Application::SetWindowedClientSize(settings.GetWindowWidth(), settings.GetWindowHeight());
			const DisplayMode wanted = settings.GetDisplayMode();
			if (wanted != Application::GetDisplayMode()) {
				if (Renderer::IsExclusiveFullscreen()) {
					Renderer::SetExclusiveFullscreen(false);
				}
				Application::SetDisplayMode(wanted);
				s_fullscreenRetryCountdown = 0;
			}
			if (wanted != DisplayMode::Fullscreen || Application::IsMinimized() ||
				GetForegroundWindow() != Application::GetWindowHandle() || Renderer::IsExclusiveFullscreen()) {
				return;
			}
			if (--s_fullscreenRetryCountdown <= 0 && !Renderer::SetExclusiveFullscreen(true)) {
				s_fullscreenRetryCountdown = FullscreenRetryFrames;
			}
		}

		// このコマを始めた時刻と、このコマで画面へ出す前までに働いた時間（秒）。出す間隔を決めるのに使う（Engine::DisplayPacer）。
		std::chrono::steady_clock::time_point s_frameBegin{};
		double s_frameWorkSeconds = 0.0;
	}

	void Game::Init()
	{
		// GPU、入力、UI、Sceneの順に、後段が必要とする基盤から初期化する。
		// 起動に掛かった時間の内訳を覚える（最初のフレームを描き終えた時に、ログへ出す）。
		s_startupBegin = std::chrono::steady_clock::now();
		// 描画設定。実行フォルダの設定ファイルを読む（無ければ「標準」）。自己検証とステージの検査は、設定ファイルに左右されないよう読まない。
		// 起動引数 --quality=high / standard / low があれば、その段階にする（設定ファイルより優先。性能を段階ごとに測る時にも使う）。
		if (!HasCommandLineOption(L"--selftest") && !HasCommandLineOption(L"--stagecheck")) {
			GraphicsSettings::Instance().Load();
		}
		// --perf --uncapped：垂直同期と60FPSの待ちを切って、1フレームに掛かる本当の時間を測る。
		// --gpudebug：Direct3Dのデバッグ層を付ける（使い方の間違いをログへ出す。重くなるので、調べる時だけ）。
		if (HasCommandLineOption(L"--gpudebug")) {
			Renderer::SetDebugLayerEnabled(true);
		}
		// 描くGPUは、高性能な方（外付けのNVIDIA）。--igpu の時だけ、消費電力の低い方（内蔵GPU）にする（前と比べる時に使う）。
		if (HasCommandLineOption(L"--igpu")) {
			Renderer::SetHighPerformanceGpuPreferred(false);
		}
		// コマを進める速さの決め方（→ FrameRateLimit.h）。垂直同期を待つかは、RunFrame が毎コマこの決め方に合わせ直す。
		// ここでも合わせておくのは、最初の RunFrame より前（Sceneを作る時）に、性能の計測が垂直同期の有無を読むため。
		if (HasCommandLineOption(L"--perf") && HasCommandLineOption(L"--uncapped")) {
			FrameRateLimit::SetUnlimited();
		}
		if (const int requestedFps = ReadRequestedFps(); requestedFps > 0) {
			FrameRateLimit::SetFixed(requestedFps);
		}
		Renderer::SetVSyncEnabled(FrameRateLimit::GetMode() != FrameRateLimit::Mode::Unlimited);
		if (HasCommandLineOption(L"--quality=high")) {
			GraphicsSettings::Instance().SetQuality(GraphicsQuality::High);
		}
		else if (HasCommandLineOption(L"--quality=standard")) {
			GraphicsSettings::Instance().SetQuality(GraphicsQuality::Standard);
		}
		else if (HasCommandLineOption(L"--quality=low")) {
			GraphicsSettings::Instance().SetQuality(GraphicsQuality::Low);
		}
		// --aoview：環境光の遮蔽（SSAO）の値だけを描く（調整用。白：遮られていない）。
		if (HasCommandLineOption(L"--aoview")) {
			AmbientOcclusionRenderer::SetDebugView(true);
		}
		// 画面への出し方。初期値は仮想フルスクリーン（設定ファイルに書いてあればその値）。
		// 自己検証・ステージの検査・性能の計測は、前の結果と比べられるよう、表示倍率に関係なく 1280×720 の窓で描く。
		// 起動引数 --display=windowed / borderless / fullscreen があれば、その出し方にする（診断でも優先）。
		{
			DisplayMode displayMode = GraphicsSettings::Instance().GetDisplayMode();
			if (HasCommandLineOption(L"--selftest") || HasCommandLineOption(L"--stagecheck") || HasCommandLineOption(L"--perf")) {
				Application::SetWindowedSizeScaledByDpi(false);
				displayMode = DisplayMode::Windowed;
				GraphicsSettings::Instance().SetWindowSize(0, 0);
			}
			ReadRequestedDisplayMode(displayMode);
			GraphicsSettings::Instance().SetDisplayMode(displayMode);
			Application::SetWindowedClientSize(GraphicsSettings::Instance().GetWindowWidth(), GraphicsSettings::Instance().GetWindowHeight());
			// 窓の形は、Rendererを作る前に変える（BackBufferを初めから画面の大きさで作るため）。画面の独占は、作った後で行う。
			Application::SetDisplayMode(displayMode);
			uint32_t width = 0;
			uint32_t height = 0;
			Application::ConsumeResize(width, height);
		}
		// レンダラーの初期化。作れなければ描けないので、知らせて閉じる（理由はコンソールへ出ている）。
		const bool isRendererReady = [] {
			ScopedStartupTimer startupTimer("Rendererの初期化");
			return Renderer::Init();
		}();
		if (!isRendererReady) {
			MessageBoxW(Application::GetWindowHandle(),
				L"Direct3D 11 の初期化に失敗したので、終了します。", L"初期化の失敗", MB_OK | MB_ICONERROR);
			PostMessage(Application::GetWindowHandle(), WM_CLOSE, 0, 0);
			return;
		}
		ApplyDisplayMode();

		// DirectInputの初期化。作れなかった入力は、押されていない扱いで続ける。
		if (!DirectInput::Instance().Init(Application::GetInstanceHandle(),
			Application::GetWindowHandle(),
			Application::GetScreenWidth(),
			Application::GetScreenHeight())) {
			LogError("DirectInputを初期化できませんでした。キーボード・マウスの入力が効かないことがあります。");
		}

		// ImGuiの初期化（ゲームUIとデバッグ表示の土台と、文字の画像の準備）
		{
			ScopedStartupTimer startupTimer("文字の画像の準備（ImGuiの初期化）");
			// 大見出し（64px）のFontには、結果の表示に出す字だけを持たせる。倒れた時の見出しはホラー調の字体で、その字だけを作る。
			ImGuiSystem::Init(Renderer::GetDevice(), Renderer::GetDeviceContext(), ::Game::Component::StageResultOverlay::GetTitleText(),
				::Game::Component::StageResultOverlay::GetDownTitleText());
		}

		// 音の再生。--mute・--selftest・--stagecheck・--perf を付けて起動したら、初期化より前に消音して一度も鳴らさない。
		AudioManager::Instance().SetMuted(
			HasCommandLineOption(L"--mute") || HasCommandLineOption(L"--selftest") ||
			HasCommandLineOption(L"--stagecheck") || HasCommandLineOption(L"--perf"));
		AudioManager::Instance().Init();

		// 診断を頼まれていれば、前回の結果ファイルを消してから始める（始められなかった時に、前回の合格を読み違えないように）。
		Utility::DiagnosticRun::ClearPreviousResult();
#ifndef _DEBUG
		// 自己検証とステージの検査はDebugビルドにしか無い。Releaseで頼まれたら、無音のゲームを動かし続けずに閉じる。
		if (HasCommandLineOption(L"--selftest") || HasCommandLineOption(L"--stagecheck")) {
			Utility::DiagnosticRun::Abort("自己検証とステージの検査はDebugビルドでしか行えません。");
		}
#endif

		// シーンマネージャー初期化
		{
			ScopedStartupTimer startupTimer("Sceneの組み立て（下の読み込みを含む）");
			SceneManager::Instance().Init();
		}
		m_isInitialized = true;
	}

	void Game::Update(float deltaTime)
	{
		// 各処理の時間は、--perf の計測中だけFrameProfilerが測る（それ以外は何もしない）。
		using Section = FrameProfiler::Section;
		// 入力状態は全シーン・コンポーネントが参照する前に、1フレームで一度だけ更新する。
		{
			ScopedProfileSection section(Section::Input);
			InputManager::Instance().Update();
		}

#ifdef _DEBUG
		// エディタを出して止めている間は、ゲームの進行（Sceneの更新・衝突・LateUpdate）を止める。Sceneは作り直さないので、
		// 物は止めた時の状態のまま残る。エディタが予約したSceneの作り直し（最初の配置へ戻す）だけは、ここで行う。
		// コマ送りを頼まれたフレームは、1/60秒だけ普通に進める。
		if (Editor::SceneEditor::Instance().IsGameStopped()) {
			SceneManager::Instance().ApplyPendingSceneChange();
			if (!Editor::SceneEditor::Instance().ConsumeStep()) {
				AudioManager::Instance().Update();
				return;
			}
			deltaTime = 1.0f / 60.0f;
		}
#endif

		// シーンマネージャー更新
		{
			ScopedProfileSection section(Section::SceneUpdate);
			SceneManager::Instance().Update(deltaTime);
		}

		// Scene内のTransform更新が終わってからEmitter全体の粒子を一括更新する。
		{
			ScopedProfileSection section(Section::Effect);
			EffectManager::Instance().Update(deltaTime);
		}

		// 全GameObjectのTransform更新が終わってから衝突判定とめり込み解消を行う。
		{
			ScopedProfileSection section(Section::Collision);
			ColliderManager::Instance().Update();
		}

		// 衝突解決後の最終Transformを、追従カメラなどへ反映する。
		{
			ScopedProfileSection section(Section::LateUpdate);
			GameObjectManager::Instance().LateUpdate(deltaTime);
		}

		// 鳴り終わった音のボイスを片付ける。
		{
			ScopedProfileSection section(Section::Audio);
			AudioManager::Instance().Update();
		}
	}

	void Game::Draw()
	{
		// 3Dシーンの後へImGui（ゲームUIとデバッグ表示）を重ね、最後にバックバッファを画面へ表示する。
		using Section = FrameProfiler::Section;
		// GPUが描くのに掛かった時間は、--perf の計測中だけRendererが測る（それ以外は何もしない）。
		Renderer::BeginGpuTiming();
		{
			ScopedProfileSection section(Section::SceneDraw);
			{
				ScopedProfileSection prepareSection(Section::DrawPrepare);
				// 描画設定が変わっていれば、影の地図を作り直す。
				Renderer::ApplyGraphicsSettings();
				// 影：ふつうの描画の前に、光から見た距離だけを影の地図へ描く（描き直すのは、変わった所だけ）。
				GatherRenderLists();
				UpdateDirectionalShadow();
				// 場所ごとの明かり：必要な影を描いてから、まとめてシェーダーへ渡す。
				UpdateLocalLights();
				// 反射のプローブ：古くなった物を撮り直してから、まとめてシェーダーへ渡す。
				UpdateReflectionProbes();
			}
			Renderer::MarkGpuTiming(Renderer::GpuTimingMark::Shadow);
			// レンダリング前処理
			Renderer::Begin();

#ifdef _DEBUG
			// エディタを出している間は、3Dをシーン窓の画像へ描き、
			// BackBufferはエディタの窓だけにする。
			if (Editor::SceneEditor::Instance().IsEditorOpen()) {
				Editor::SceneEditor::Instance().RenderViews([]() {
					SceneManager::Instance().Draw();
				});
			}
			else
#endif
			{
				// シーンマネージャー描画（HDRの画像へ描き、明るさを画面に収めてBackBufferへ写す）
				SceneManager::Instance().Draw();
				Renderer::ResolveScene();
			}
			Renderer::MarkGpuTiming(Renderer::GpuTimingMark::Scene);
		}

		// ImGuiの描画（ゲームUIと、Debugのシーンエディタ）
		{
			ScopedProfileSection section(Section::UI);
			ImGuiSystem::Render();
			Renderer::MarkGpuTiming(Renderer::GpuTimingMark::UI);
		}
		Renderer::EndGpuTiming();

		// レンダリング後処理（垂直同期を待つ）
		{
			ScopedProfileSection section(Section::Present);
			s_frameWorkSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - s_frameBegin).count();
			Renderer::End();
		}
	}

	void Game::Uninit()
	{
		// 初期化の途中で止めた時は、作れた物（Renderer）だけを片付ける。
		if (!m_isInitialized) {
			Renderer::Dispose();
			return;
		}
		// 登録元とGPUリソースをRendererより先に破棄し、残存参照を防ぐ。
#ifdef _DEBUG
		// シーンエディタはシングルトンで最後まで残るので、持っている描画先（GPUの物）をここで手放す。
		Editor::SceneEditor::Instance().ReleaseResources();
#endif
		// ImGuiの終了処理
		ImGuiSystem::Uninit();

		// シーンマネージャーの終了処理
		SceneManager::Instance().Uninit();

		// Sceneが持っていた音を参照するボイスを止め、XAudio2と読み込んだ音を解放する。
		AudioManager::Instance().Uninit();

		// シーン破棄後に残ったCollider参照と接触履歴を確実に消す。
		ColliderManager::Instance().Clear();

		// EffectResourceが共有するGPU Textureを、TextureManagerより先に解放する。
		EffectManager::Instance().Clear();

		// スキンモデルが共有するGPU BufferとTextureを、TextureManagerより先に解放する。
		AnimationManager::Instance().Clear();

		// Rendererを破棄する前に、共有しているモデルのGPUリソースを解放する
		ModelManager::Instance().Clear();

		// Rendererを破棄する前に、共有しているシェーダーのGPUリソースを解放する
		ShaderManager::Instance().Clear();

		// Rendererを破棄する前に、共有しているテクスチャのGPUリソースを解放する
		TextureManager::Instance().Clear();

		// DirectInputのデバイスを解放する（静的オブジェクトの破棄に任せず、窓を壊す前に手放す）。
		DirectInput::Instance().Uninit();

		// レンダラーの終了処理
		Renderer::Dispose();
	}

	bool Game::CanClose()
	{
#ifdef _DEBUG
		return Editor::SceneEditor::Instance().ConfirmClose();
#else
		return true;
#endif
	}

	void Game::RunFrame()
	{
		// コマを進める速さは、画面のリフレッシュレートに合わせる（垂直同期の Present が、絵の替わる時まで待つ）。
		// 以前は、これに加えて60FPSになるよう待っていた。144Hzの画面では、60コマが「2回ぶん・3回ぶん」と不ぞろいに映って、動きがカクついていた。
		// 決め方を変えた時（起動引数 --fps=N・--perf --uncapped、シーンエディタのツールバー。→ FrameRateLimit.h）だけ、
		// 毎秒 N コマになるよう待つ・どれも待たない（試験用）。決め方は途中で変わるので、毎コマ読む。
		static FpsController fpsrate(60);
		const FrameRateLimit::Mode limitMode = FrameRateLimit::GetMode();
		const int requestedFps = limitMode == FrameRateLimit::Mode::Fixed ? FrameRateLimit::GetFixedFps() : 0;
		Renderer::SetVSyncEnabled(limitMode != FrameRateLimit::Mode::Unlimited);
		// 画面のリフレッシュレート。ウィンドウを別の画面へ動かす事があるので、時々聞き直す（OSへ問い合わせるので、毎フレームは聞かない）。
		// 待つ長さは、コマの数を変えた時にも合わせ直す。
		static double s_refreshRate = 60.0;
		static int s_refreshCheckCountdown = 0;
		static int s_appliedFps = -1;
		constexpr int RefreshCheckFrames = 240;
		if (--s_refreshCheckCountdown <= 0 || requestedFps != s_appliedFps) {
			s_refreshCheckCountdown = RefreshCheckFrames;
			s_appliedFps = requestedFps;
			s_refreshRate = Renderer::GetDisplayRefreshRate();
			fpsrate.SetFrameMicroseconds(static_cast<uint64_t>(
				1'000'000.0 / (requestedFps > 0 ? static_cast<double>(requestedFps) : s_refreshRate)));
		}
		// 絵の替わる時まで待つのは、Present の中ではなく、コマの終わりで自分で行う（Renderer::WaitForDisplayRefresh）。
		// Present に待たせると、戻って来る時刻が絵の替わる時からずれて、コマの始まりがそろわなかった。待てなかったら、Present に待たせる方式へ戻す。
		// 毎秒 N コマで待つ時も、Present には待たせない（待たせると、画面のリフレッシュレートより多いコマの数にできない）。
		// フルスクリーンで画面を独占している間は、窓の合成（DWM）を通らないので、合成を待つ方法は使えない。Present に待たせる。
		static bool s_canWaitForRefresh = true;
		const bool isPacedByDisplay = Renderer::IsVSyncEnabled() && requestedFps <= 0;
		const bool waitsForComposition = s_canWaitForRefresh && !Renderer::IsExclusiveFullscreen();
		Renderer::SetWaitInPresent(isPacedByDisplay && !waitsForComposition);

		// FpsControllerのマイクロ秒を、ゲーム内で扱いやすい秒へ一度だけ変換する。
		// 画面に合わせて進めている時は、絵が替わる間隔の整数倍へそろえる。
		// 長く止まった分はゲーム内では遅れとして捨て、全システムへ上限内の時間だけを渡す。
		// 1コマの処理が間に合わない時は、出す間隔を延ばして、全部のコマが同じ長さだけ映るようにする（144Hzなら72コマ）。
		static DisplayPacer s_pacer;
		double measuredSeconds = static_cast<double>(fpsrate.StartFrame()) / 1'000'000.0;
		s_frameBegin = std::chrono::steady_clock::now();
		if (isPacedByDisplay) {
			const double period = 1.0 / s_refreshRate;
			s_pacer.ReportFrame(s_frameWorkSeconds, measuredSeconds, period);
			measuredSeconds = s_pacer.AlignDeltaTime(measuredSeconds, period);
		}
		s_frameWorkSeconds = 0.0;
		// 長く掛かったフレームは、上限までしか進めない（1歩で壁を抜けないため。→ FrameTime.h）。
		float deltaTime = (std::min)(static_cast<float>(measuredSeconds), MaxFrameDeltaTime);
		// 起動直後の1フレーム目は、前回の時刻が無いのでほぼ0になる。0で割る処理へ渡さないよう、1フレーム分とする。
		if (!(deltaTime > 0.0f)) {
			deltaTime = 1.0f / 60.0f;
		}
#ifdef _DEBUG
		// --fixedstep（Debugの診断用）：かかった時間に関係なく、毎コマ1/60秒ずつ進める。乱数を使わない作りなので、
		// 同じ版を2回走らせると、自己検証・ステージの検査の結果が完全に同じになる（挙動を変えない作り直しの前後を比べる時に使う）。
		static const bool s_isFixedStep = HasCommandLineOption(L"--fixedstep");
		if (s_isFixedStep) {
			deltaTime = 1.0f / 60.0f;
		}
#endif
		if (!m_isInitialized) {
			fpsrate.EndFrame();
			return;
		}

		FrameProfiler::Instance().BeginFrame();
		// 画面への出し方（エディタの描画設定で変えた時・フルスクリーンでほかのアプリから戻った時）を合わせる。
		ApplyDisplayMode();
		// ウィンドウの大きさが変わっていれば、更新の前にBackBufferを同じ大きさへ作り直す
		// （カメラの投影がUpdateの中で新しい縦横比を使えるように）。作り直しに失敗したら、次のフレームで再試行する。
		static uint32_t s_pendingWidth = 0;
		static uint32_t s_pendingHeight = 0;
		uint32_t width = 0;
		uint32_t height = 0;
		if (Application::ConsumeResize(width, height)) {
			s_pendingWidth = width;
			s_pendingHeight = height;
		}
		if (s_pendingWidth > 0 && s_pendingHeight > 0) {
			if (Renderer::ResizeBackBuffer(s_pendingWidth, s_pendingHeight)) {
				s_pendingWidth = 0;
				s_pendingHeight = 0;
			}
			else {
				LogError("BackBufferを作り直せませんでした。次のフレームでもう一度作ります。");
			}
		}
		Update(deltaTime);	// ゲームの更新処理
		// 最小化中と、描画先を作り直せていない間は描かない（更新は続ける）。
		if (!Application::IsMinimized() && Renderer::IsBackBufferReady()) {
			Draw();			// ゲームの描画処理
		}
		FrameProfiler::Instance().EndFrame();

		// 最初のフレームを描き終えたら、起動に掛かった時間の内訳をログへ出す（1回だけ）。
		static bool s_hasReportedStartup = false;
		if (!s_hasReportedStartup) {
			s_hasReportedStartup = true;
			FrameProfiler::Instance().AddStartupTime("起動から最初のフレームを描き終えるまで",
				std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - s_startupBegin).count());
			std::string text = "起動の内訳（ms）:";
			for (const auto& entry : FrameProfiler::Instance().GetStartupTimes()) {
				char buffer[160];
				std::snprintf(buffer, sizeof(buffer), " %s %.0f /", entry.first.c_str(), entry.second);
				text += buffer;
			}
			LogInfo(text);
		}

		// 待つのは、次の時だけ。垂直同期を切っている時（--perf --uncapped・エディタの「上限なし」）は待たない。
		//  - 毎秒 N コマと決めた時（--fps=N・エディタ）：毎秒 N コマになるまで待つ。
		//  - 垂直同期が待ってくれなかった時（最小化して描いていない・ドライバーの設定で切られている）：
		//    絵が替わる間隔の半分も掛からずに1コマが終わったら、その間隔まで待つ（全力で回り続けないように）。
		if (requestedFps > 0) {
			fpsrate.EndFrame();
		}
		else if (isPacedByDisplay && waitsForComposition) {
			// 絵を出した後、絵が替わる時まで待ってから次のコマを始める（始まりがそろうので、どのコマも同じ回数ぶん映る）。
			// 1コマの処理が間に合わない時は、全部のコマを「絵が替わる間隔の n 回ぶん」にそろえる（n は s_pacer が決める）。
			const double wantedMicroseconds = (static_cast<double>(s_pacer.GetSyncInterval()) - 0.5) * 1'000'000.0 / s_refreshRate;
			do {
				if (!Renderer::WaitForDisplayRefresh()) {
					s_canWaitForRefresh = false;
					break;
				}
			} while (static_cast<double>(fpsrate.GetElapsedMicroseconds()) < wantedMicroseconds);
			// 待ったはずなのに、絵が替わる間隔よりずっと早く終わるコマが続いたら、実際には待てていない
			// （「成功」と返るが、すぐ戻って来る。画面の合成が止まっている時など）。そのままだと、上のループが待つ下限
			// （間隔の半分）でコマが回り続け、リフレッシュレートの倍の速さでCPUを使い続ける。
			// 続いた時は、Present に待たせる方式（と、下の保険の待ち）へ戻す。
			// ふつうに待てている時は、コマの始まりから待ち終わりまでが、ほぼ「間隔 × 出す回数」になる。
			static int s_shortFrameCount = 0;
			constexpr int ShortFrameLimit = 120;
			constexpr double ShortFrameRatio = 0.75;
			const double expectedMicroseconds = static_cast<double>(s_pacer.GetSyncInterval()) * 1'000'000.0 / s_refreshRate;
			if (s_canWaitForRefresh &&
				static_cast<double>(fpsrate.GetElapsedMicroseconds()) < ShortFrameRatio * expectedMicroseconds) {
				if (++s_shortFrameCount >= ShortFrameLimit) {
					s_canWaitForRefresh = false;
					LogWarning("画面の絵が替わる時まで待てていません（待ちがすぐ戻ります）。Present に待たせる方式へ切り替えます。");
				}
			}
			else {
				s_shortFrameCount = 0;
			}
		}
		else if (Renderer::IsVSyncEnabled() &&
			static_cast<double>(fpsrate.GetElapsedMicroseconds()) < 0.5 * 1'000'000.0 / s_refreshRate) {
			fpsrate.EndFrame();
		}
	}
} // namespace Game
