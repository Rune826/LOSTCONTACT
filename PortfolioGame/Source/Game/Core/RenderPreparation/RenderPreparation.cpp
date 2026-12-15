//! @file RenderPreparation.cpp
//! @brief RenderPreparationの実装

#include "RenderPreparation.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

#include "../../../Engine/Component/Collider/Collider.h"
#include "../../../Engine/Component/LocalLight/LocalLight.h"
#include "../../../Engine/Component/ModelRenderer/ModelRenderer.h"
#include "../../../Engine/Component/ReflectionProbe/ReflectionProbe.h"
#include "../../../Engine/Component/SkinnedModelRenderer/SkinnedModelRenderer.h"
#include "../../../Engine/Component/Transform/Transform.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Manager/GameObjectManager/GameObjectManager.h"
#include "../../../Engine/Renderer/GraphicsSettings/GraphicsSettings.h"
#include "../../../Engine/Renderer/ShadowMapRenderer/ShadowMapRenderer.h"
#include "../../../Engine/Resource/Model/ModelResource.h"
#include "../../Manager/FlashLightManager/FlashLightManager.h"

using namespace Engine;
using namespace Engine::Manager;
using namespace Game::Manager;

namespace Game {
	namespace {
		//! 動く物の、影を落とす範囲の球の中心を、足元から上へ上げる高さ。
		constexpr float MovingCasterCenterHeight = 45.0f;
		//! 動く物の、影を落とす範囲の球の半径（伸ばした腕や持ち物まで入る）。
		constexpr float MovingCasterRadius = 90.0f;

		//----------------------------------------------------------------------------
		//! 影を落とす範囲（シャドウマップで覆う球）を、動かない当たり判定（床・壁・柱・箱など）の広がりから決める。
		//! @detail 動く物（Player・Enemy）は使わない。使うと、歩くたびに範囲が変わって影の縁がちらつく。
		//! 範囲が少し変わっただけで影が揺れないよう、中心と半径は切りのよい値へ丸める。
		//! @param [out] outCenter 範囲の球の中心
		//! @param [out] outRadius 範囲の球の半径
		//! @retval true  決めた
		//! @retval false 動かない当たり判定が無く、決められなかった（outCenterとoutRadiusは書き換えない）
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 動かない物の配置の「しるし」を作る。
		//! @detail 位置・向き・大きさを全部まぜた値で、前のフレームと違えば、どれかが動いた・増えた・減った。
		//! 明かりが焼いておいた影を描き直すきっかけに使う（エディタで壁を動かした時など）。
		//! @param [in] staticObjects 動かない物
		//! @return 配置のしるし
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 物が一覧に入っているかを調べる。
		//! @param [in] list   一覧
		//! @param [in] object 探す物
		//! @retval true  入っている
		//! @retval false 入っていない
		//----------------------------------------------------------------------------
		bool IsInList(const std::vector<GameObject*>& list, const GameObject& object)
		{
			return std::find(list.begin(), list.end(), &object) != list.end();
		}

		//----------------------------------------------------------------------------
		//! 値の並びをまぜる（FNV-1a 64ビット）。
		//! @param [in] hash 今までの値
		//! @param [in] data まぜる値の並びの先頭
		//! @param [in] size まぜる値の並びのバイト数
		//! @return まぜた後の値
		//----------------------------------------------------------------------------
		std::uint64_t MixHash(std::uint64_t hash, const void* data, std::size_t size) noexcept
		{
			const auto* bytes = static_cast<const unsigned char*>(data);
			for (std::size_t index = 0; index < size; ++index) {
				hash ^= bytes[index];
				hash *= 1099511628211ull;
			}
			return hash;
		}
	}

	//----------------------------------------------------------------------------
	//! 描画設定の反映 → 物の仕分け → 平行光源の影 → 場所ごとの明かりの影と値 → 反射のプローブ の順に行う。
	//! @detail 動かない物の配置が変わった事は、呼ぶ側（Game）が経路探索のメッシュを合わせるのに使う。
	//----------------------------------------------------------------------------
	bool RenderPreparation::Prepare()
	{
		// 描画設定が変わっていれば、影の地図を作り直す。
		Renderer::ApplyGraphicsSettings();
		// 影：ふつうの描画の前に、光から見た距離だけを影の地図へ描く（描き直すのは、変わった所だけ）。
		const bool isStaticLayoutChanged = GatherRenderLists();
		UpdateDirectionalShadow();
		// 場所ごとの明かり：必要な影を描いてから、まとめてシェーダーへ渡す。
		UpdateLocalLights();
		// 反射のプローブ：古くなった物を撮り直してから、まとめてシェーダーへ渡す。
		UpdateReflectionProbes();
		return isStaticLayoutChanged;
	}

	//----------------------------------------------------------------------------
	//! 今のフレームの物を、明かり・プローブ・動かない物・動く物に仕分ける。
	//! @detail 動く当たり判定か骨で動かすモデルを持つ物は動く物、それ以外で見た目のモデルを持つ物は動かない物にする。
	//----------------------------------------------------------------------------
	bool RenderPreparation::GatherRenderLists()
	{
		m_lists.Lights.clear();
		m_lists.Probes.clear();
		m_lists.StaticObjects.clear();
		m_lists.MovingObjects.clear();
		for (GameObject* object : GameObjectManager::Instance().GetGameObjects()) {
			if (!object) {
				continue;
			}
			if (auto* light = object->GetComponent<Engine::Component::LocalLight>()) {
				m_lists.Lights.push_back(light);
			}
			if (auto* probe = object->GetComponent<Engine::Component::ReflectionProbe>()) {
				m_lists.Probes.push_back(probe);
			}
			const auto* collider = object->GetComponent<Engine::Component::Collider>();
			if ((collider && collider->IsActive() && !collider->IsStatic()) ||
				object->GetComponent<Engine::Component::SkinnedModelRenderer>()) {
				m_lists.MovingObjects.push_back(object);
			}
			else if (object->GetComponent<Engine::Component::ModelRenderer>()) {
				m_lists.StaticObjects.push_back(object);
			}
		}
		// 動かない物の配置が前のフレームと違えば、焼いた影（平行光源・明かりごと）を全部描き直させる。
		const std::uint64_t staticHash = HashStaticScene(m_lists.StaticObjects);
		if (staticHash == m_lastStaticHash) {
			return false;
		}
		m_lastStaticHash = staticHash;
		Renderer::InvalidateLocalShadows();
		return true;
	}

	//----------------------------------------------------------------------------
	//! 影を落とさせる動かない物かを調べる。
	//! @detail 描画設定で「薄い物は影を落とさない」にしている時は、床に張り付いた薄い物
	//! （ケーブル・通気口・床の板。床の近くに置かれていて、高さがこれより低い物）を外す。
	//! 影がほとんど見えないのに、焼く時に描く数が増えるため。
	//! 宙に浮いた薄い物（照明器具）は、影が床や壁へ離れて落ちて目に付くので、外さない。
	//----------------------------------------------------------------------------
	bool RenderPreparation::IsStaticShadowCaster(GameObject& object) const
	{
		constexpr float ThinObjectHeight = 12.0f;
		constexpr float ThinObjectMaxBaseHeight = 20.0f;
		if (!IsInList(m_lists.StaticObjects, object)) {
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

	//----------------------------------------------------------------------------
	//! 平行光源の影を描く。
	//! @detail 動かない物は、配置・光の向き・範囲が変わった時だけ焼く。動く物は毎フレーム、焼いた地図の上へ描き足す
	//! （前のフレームで描いた所だけを焼いた地図から戻してから描くので、地図全体を描き直さない）。
	//----------------------------------------------------------------------------
	void RenderPreparation::UpdateDirectionalShadow()
	{
		Vector3 shadowCenter;
		float shadowRadius = 0.0f;
		// 始められない時（影が無効・光が無効・動かない物が無い）は、影なしで描かれる（前のフレームの地図も使わせない）。
		if (!ComputeShadowRange(shadowCenter, shadowRadius)) {
			ShadowMapRenderer::PrepareShadowPass(Vector3::Zero, 0.0f);
			return;
		}
		if (!ShadowMapRenderer::PrepareShadowPass(shadowCenter, shadowRadius)) {
			return;
		}
		if (ShadowMapRenderer::NeedsStaticShadowBake() && ShadowMapRenderer::BeginStaticShadowPass()) {
			GameObjectManager::Instance().DrawShadowCasters([this](GameObject& object) {
				return IsStaticShadowCaster(object);
			});
			ShadowMapRenderer::EndShadowPass();
		}
		m_movingCasters.clear();
		for (GameObject* object : m_lists.MovingObjects) {
			if (const auto* transform = object->GetComponent<Engine::Component::Transform>()) {
				m_movingCasters.push_back({ transform->GetPosition() + Vector3(0.0f, MovingCasterCenterHeight, 0.0f), MovingCasterRadius });
			}
		}
		if (ShadowMapRenderer::BeginMovingShadowPass(m_movingCasters.empty() ? nullptr : m_movingCasters.data(), static_cast<uint32_t>(m_movingCasters.size()))) {
			GameObjectManager::Instance().DrawShadowCasters([this](GameObject& object) {
				return IsInList(m_lists.MovingObjects, object);
			});
			ShadowMapRenderer::EndShadowPass();
		}
		ShadowMapRenderer::FinishShadowPass();
	}

	//----------------------------------------------------------------------------
	//! 明かりの値を集めて、Rendererへ渡す。
	//! @detail 一度に計算する数（描画設定の上限）より多い時は、originに近い順に選ぶ（originが変わると、渡す明かりも変わる）。
	//! includeFlashesなら、一瞬だけ光る明かり（銃口の閃光。FlashLightManager）を先に入れる（上限で切られない）。
	//! 反射のプローブを撮る時は入れない（一瞬の光を写し込まない）。
	//----------------------------------------------------------------------------
	bool RenderPreparation::SendLocalLights(const Vector3& origin, bool includeFlashes)
	{
		using Engine::Component::LocalLight;
		const std::size_t maximumLights = static_cast<std::size_t>((std::min)(
			static_cast<int>(Renderer::MaxLocalLights), GraphicsSettings::Instance().Get().MaxLocalLights));
		m_lightEntries.clear();
		for (const LocalLight* light : m_lists.Lights) {
			LocalLightData data;
			if (light->BuildLightData(data)) {
				m_lightEntries.emplace_back(Vector3::DistanceSquared(origin, light->GetPosition()), data);
			}
		}
		const bool isReduced = m_lightEntries.size() > maximumLights;
		if (isReduced) {
			std::sort(m_lightEntries.begin(), m_lightEntries.end(), [](const auto& left, const auto& right) { return left.first < right.first; });
			m_lightEntries.resize(maximumLights);
		}
		m_selectedLights.clear();
		if (includeFlashes) {
			FlashLightManager::Instance().AppendLightData(m_selectedLights);
		}
		// 一瞬の明かりの分だけ、場所ごとの明かりの枠を減らす（減らした分は、originから遠い物から外れる）。
		const std::size_t flashCount = (std::min)(m_selectedLights.size(), maximumLights);
		m_selectedLights.resize(flashCount);
		const std::size_t room = maximumLights - flashCount;
		if (m_lightEntries.size() > room) {
			if (!isReduced) {
				std::sort(m_lightEntries.begin(), m_lightEntries.end(), [](const auto& left, const auto& right) { return left.first < right.first; });
			}
			m_lightEntries.resize(room);
		}
		for (const auto& entry : m_lightEntries) {
			m_selectedLights.push_back(entry.second);
		}
		Renderer::SetLocalLights(m_selectedLights.empty() ? nullptr : m_selectedLights.data(), static_cast<uint32_t>(m_selectedLights.size()));
		return isReduced;
	}

	//----------------------------------------------------------------------------
	//! 全ての場所ごとの明かり（LocalLight）について、必要な影を描いてから、まとめてRendererへ渡す。
	//! @detail 影：スポットライトごとに、明かりから見た距離を1枚の地図へ描く。壁や物の向こうへ光を届かせないため。
	//! - 動かない物の影は、一度焼いたらそのまま使う。動かない物の配置が変わった時と、明かりを動かした時だけ焼き直す。
	//! - 動く物が、明かりの照らす範囲へ入っている間は、毎フレーム、焼いた地図を写した上へ、その動く物だけを描き足す（人物の影）。
	//!   出て行ったら、焼いた地図へ戻す。
	//! - 焼く時は、その明かりの照らす範囲の近くにある物だけを描く。
	//!
	//! 一度に計算する数（描画設定の上限）より明かりが多い時は、カメラに近い順に選ぶ（カメラの位置は、直前に描いた時の物）。
	//----------------------------------------------------------------------------
	void RenderPreparation::UpdateLocalLights()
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

		for (LocalLight* light : m_lists.Lights) {
			Matrix4x4 view;
			Matrix4x4 projection;
			if (!light->BuildShadowView(view, projection)) {
				continue;
			}
			// 動かない物を焼く（古くなった時だけ）。
			if (light->NeedsShadowUpdate(sceneVersion) &&
				ShadowMapRenderer::BeginLocalShadowPass(light->GetShadowSlot(), ShadowMapRenderer::LocalShadowPass::Static, view, projection)) {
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
				ShadowMapRenderer::EndLocalShadowPass();
				light->MarkShadowDrawn(sceneVersion);
			}
			// 照らす範囲へ入っている動く物。描画設定で絞っている時は、カメラから遠い明かりと、照らす範囲が画面に映っていない
			// 明かりには描き足さない（人物の影が見えない・ほとんど見えない所）。
			m_nearMovers.clear();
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
			for (GameObject* object : m_lists.MovingObjects) {
				const auto* transform = object->GetComponent<Transform>();
				if (drawsMovers && transform && light->IsNearCone(transform->GetPosition(), MovingCasterMargin)) {
					m_nearMovers.push_back(object);
				}
			}
			// 動く物を描き足す（照らす範囲に居る間は毎フレーム）。居なくなったら、焼いた地図へ戻す。
			if (!m_nearMovers.empty()) {
				if (ShadowMapRenderer::BeginLocalShadowPass(light->GetShadowSlot(), ShadowMapRenderer::LocalShadowPass::Moving, view, projection)) {
					GameObjectManager::Instance().DrawShadowCasters([this](GameObject& object) {
						return IsInList(m_nearMovers, object);
					});
					ShadowMapRenderer::EndLocalShadowPass();
					light->SetHasMovingShadow(true);
				}
			}
			else if (light->HasMovingShadow()) {
				ShadowMapRenderer::RestoreLocalShadow(light->GetShadowSlot());
				light->SetHasMovingShadow(false);
			}
		}

		// 明かりの値を集めて渡す（影を描いた後なので、影の地図の番号と行列も入る）。
		m_isLocalLightsReduced = SendLocalLights(eye);
	}

	//----------------------------------------------------------------------------
	//! 反射のプローブ（IBL）の古くなった物を撮り直してから、まとめてシェーダーへ渡す。
	//! @detail 周りの景色（動かない物）を撮る。
	//! 撮るのは、動かない物の配置と見た目・明かり（平行光源と照明の値）が変わった時、プローブを動かした時、画像を作り直した時だけ。
	//! - 使える画像がまだ無いプローブ（ステージを読み込んだ直後・リトライの直後・描画設定で画像を作り直した後）は、
	//!   そのフレームに全部撮る。1つずつ撮ると、揃うまでの数フレーム、撮れた部屋と撮れていない部屋（上下2色の環境光）が混ざり、
	//!   部屋ごとに明るさが切り替わって見える。
	//! - 前の画像が残っていて、古くなっただけのプローブ（エディタで照明や物を動かした時）は、1フレームに1つずつ撮り直す
	//!   （撮り直すまでは、前の画像を使う。動かしている間、毎フレーム全部を撮り直さないため）。
	//!
	//! 撮る時は、照明の影と平行光源の影がもう描いてあるので、ふつうの光の計算で描ける（UpdateLocalLightsの後に呼ぶ）。
	//! ただし、影は「焼いた地図」（動かない物だけ）を読ませる。人物は撮らないので、人物の影だけが写るのを避ける。
	//! 明かりは、プローブに近い順に選び直して渡す（明かりが上限より多い時、カメラに近い明かりだけで撮ると、
	//! 遠い部屋のプローブに、その部屋の照明が写らない）。
	//----------------------------------------------------------------------------
	void RenderPreparation::UpdateReflectionProbes()
	{
		using Engine::Component::ReflectionProbe;
		ReflectionProbeRenderer::ApplyGraphicsSettings();
		if (!ReflectionProbeRenderer::IsAvailable() || m_lists.Probes.empty()) {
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
		for (GameObject* object : m_lists.StaticObjects) {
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
		for (const Engine::Component::LocalLight* localLight : m_lists.Lights) {
			LocalLightData data;
			if (localLight->BuildLightData(data)) {
				// 色・位置・向き・範囲だけ（影の地図の番号や行列は、撮った景色に関係しない）。
				environmentKey = MixHash(environmentKey, &data.PositionRange, sizeof(Vector4) * 4);
			}
		}

		bool hasRefreshed = false;		// 古くなっただけのプローブを、このフレームにもう撮り直したか
		bool hasCaptured = false;
		bool hasReselectedLights = false;
		for (ReflectionProbe* probe : m_lists.Probes) {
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
				ShadowMapRenderer::SetStaticShadowMapsOnly(true);
			}
			// 明かりが上限より多い時は、このプローブに近い順に選び直す（SetLocalLightsがt2を付け直すので、焼いた地図へ替え直す）。
			// 一瞬の明かり（銃口の閃光）が出ている時も、それを抜いて渡し直す（映り込みと環境光に、一瞬の光を残さない）。
			if (hasReselectedLights || m_isLocalLightsReduced || FlashLightManager::Instance().GetCount() > 0) {
				hasReselectedLights = true;
				SendLocalLights(position, false);
				ShadowMapRenderer::SetStaticShadowMapsOnly(true);
			}
			for (uint32_t face = 0; face < 6; ++face) {
				if (ReflectionProbeRenderer::BeginCaptureFace(face, position)) {
					GameObjectManager::Instance().Draw([this](GameObject& object) {
						return IsInList(m_lists.StaticObjects, object);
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
			ShadowMapRenderer::SetStaticShadowMapsOnly(false);
		}

		m_probeData.clear();
		for (const ReflectionProbe* probe : m_lists.Probes) {
			ReflectionProbeRenderer::ProbeData data;
			if (probe->BuildProbeData(data)) {
				m_probeData.push_back(data);
			}
		}
		ReflectionProbeRenderer::SetProbes(m_probeData.empty() ? nullptr : m_probeData.data(), static_cast<uint32_t>(m_probeData.size()));
	}
} // namespace Game
