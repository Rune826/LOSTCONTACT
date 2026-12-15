//! @file EnemyVision.cpp
//! @brief EnemyVisionコンポーネントの実装

#include "EnemyVision.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

#include "../PlayerController/PlayerController.h"
#include "../PlayerHiding/PlayerHiding.h"
#include "../../../Engine/Collision/CollisionTypes.h"
#include "../../../Engine/Component/Collider/LayerMask.h"
#include "../../../Engine/Component/Transform/Transform.h"
#include "../../../Engine/Editor/Gizmos/Gizmos.h"
#include "../../../Engine/Reflection/PropertyVisitor.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Manager/ColliderManager/ColliderManager.h"
#include "../../../Engine/Utility/Debug/Debug.h"

namespace Game {
	namespace Component {
		namespace {
			//! 長さ・距離をほぼ0とみなす値（正規化の失敗を避ける）。
			constexpr float DirectionEpsilon = 1.0e-6f;

			//! 視線を遮るレイヤー。
			//! @detail カメラの壁回避と同じく、壁・柱と床を遮蔽物にする。
			constexpr Engine::LayerMask SightBlockMask =
				Engine::LayerMask::FromLayers({
					Engine::CollisionLayer::Wall,
					Engine::CollisionLayer::Ground });

			//! デバッグ表示の扇形を床から浮かせる高さ。
			//! @detail 床面と重なって見えなくならないようにする。
			constexpr float FanHeight = 2.0f;
			constexpr int FanSegments = 16;	//!< デバッグ表示の扇形の弧の分け数
			constexpr ImU32 FanIdleColor = IM_COL32(80, 220, 120, 200);	//!< 視認係数0の時の扇形の色（緑）
			constexpr ImU32 FanNoticeColor = IM_COL32(255, 210, 60, 230);	//!< 視認係数が上がっている途中の扇形の色（黄）
			constexpr ImU32 FanFoundColor = IM_COL32(235, 60, 50, 255);	//!< 視認係数100の時の扇形の色（赤）

			//----------------------------------------------------------------------------
			//! 値が有限で、0より大きいかを調べる。
			//! @param [in] value 調べる値
			//! @retval true  有限で0より大きい
			//! @retval false 0以下か、有限でない
			//----------------------------------------------------------------------------
			bool IsFinitePositive(float value) noexcept
			{
				return std::isfinite(value) && value > 0.0f;
			}
		}

		//----------------------------------------------------------------------------
		//! 見る相手を受け取って作る。
		//----------------------------------------------------------------------------
		EnemyVision::EnemyVision(Engine::Component::Transform* target) noexcept
			: m_target(target)
		{
		}

		//----------------------------------------------------------------------------
		//! 同じGameObjectのTransformを探す。
		//! @detail 無ければ、エラーを出してこのコンポーネントを止める。
		//----------------------------------------------------------------------------
		void EnemyVision::Init()
		{
			ResolveTransform();
			if (!m_transform) {
				Engine::LogError("EnemyVisionには、先に追加したTransformが必要です。");
				SetActive(false);
			}
		}

		//----------------------------------------------------------------------------
		//! Playerが見えているかを調べ、見えている間は視認係数を上げ、見えていない間は下げる。
		//! @detail 押し戻し後の位置で判定するため、LateUpdateで行う。結果は次フレームのEnemyController::Updateが使う。
		//! 決着して止めている間と、眠っている間は見ない。
		//----------------------------------------------------------------------------
		void EnemyVision::LateUpdate(float deltaTime)
		{
			if (!m_transform) {
				ResolveTransform();
			}
			if (!m_transform || !std::isfinite(deltaTime) || deltaTime <= 0.0f) {
				return;
			}

			// 決着して止めている間は、見ずに視認係数もそのままにする。
			if (m_isPaused) {
				m_canSeeTarget = false;
				return;
			}
			// 眠っている間は何も見ず、視認係数は0のまま。
			if (m_isBlinded) {
				m_canSeeTarget = false;
				m_visibility = 0.0f;
				return;
			}

			float distance = 0.0f;
			m_canSeeTarget = CheckSight(distance);
			if (m_canSeeTarget) {
				m_lastSeenPosition = m_target->GetPosition();
				m_hasLastSeenPosition = true;
				// 近いほど短い秒数で100になり、しゃがむと遅く、走ると速く上がる。
				m_visibility += MaxVisibility * deltaTime / GetFillSeconds(distance) * GetPostureFillMultiplier() * m_riseMultiplier;
			}
			else {
				m_visibility -= m_decayPerSecond * deltaTime;
			}
			m_visibility = std::clamp(m_visibility, 0.0f, MaxVisibility);
		}

		//----------------------------------------------------------------------------
		//! ほかのComponentへの参照を手放し、視認係数・見えていた記録・頭の向きを戻す。
		//----------------------------------------------------------------------------
		void EnemyVision::Uninit()
		{
			m_transform = nullptr;
			m_target = nullptr;
			m_targetPosture = nullptr;
			m_targetHiding = nullptr;
			m_visibility = 0.0f;
			m_canSeeTarget = false;
			m_hasLastSeenPosition = false;
			m_lookYaw = 0.0f;
		}

		//----------------------------------------------------------------------------
		//! 頭の向きを設定する。扇形はこの向きを正面にする。
		//! @detail EnemyControllerが毎フレーム渡す（見回しは体を止めて頭だけで見るので、見える範囲も頭に付いて動く）。
		//! 有限でない値は受け付けない。
		//----------------------------------------------------------------------------
		void EnemyVision::SetLookYaw(float radians) noexcept
		{
			if (std::isfinite(radians)) {
				m_lookYaw = radians;
			}
		}

		//----------------------------------------------------------------------------
		//! 今のEnemyとPlayerの位置・向き・姿勢で、Playerが見えるかを返す。
		//! @detail 扇形と視線だけを見て、視認係数や見えていた記録は変えない。
		//! 隠れる瞬間を見られたかを、その場で確かめる時に使う。眠っている間・隠れた後は見えない。
		//----------------------------------------------------------------------------
		bool EnemyVision::CanSeeTargetNow()
		{
			if (!m_transform) {
				ResolveTransform();
			}
			if (m_isBlinded) {
				return false;
			}
			float distance = 0.0f;
			return CheckSight(distance);
		}

		//----------------------------------------------------------------------------
		//! 視認係数を0にし、見えていた記録も消す。
		//! @detail 自己検証で条件をそろえる時などに使う。
		//----------------------------------------------------------------------------
		void EnemyVision::ResetVisibility() noexcept
		{
			m_visibility = 0.0f;
			m_canSeeTarget = false;
			m_hasLastSeenPosition = false;
		}

		//----------------------------------------------------------------------------
		//! 視認係数を100にし、lastSeenPositionで見つけたことにする。
		//! @detail 隠れる瞬間を見られた時に使う。
		//----------------------------------------------------------------------------
		void EnemyVision::ForceFullVisibility(const Engine::Vector3& lastSeenPosition) noexcept
		{
			m_visibility = MaxVisibility;
			m_lastSeenPosition = lastSeenPosition;
			m_hasLastSeenPosition = true;
		}

		//----------------------------------------------------------------------------
		//! 視認係数を少なくともlevelまで上げ、lookPositionを最後に見た位置にする。
		//! @detail 眠りから覚めた時に使う。
		//----------------------------------------------------------------------------
		void EnemyVision::RaiseVisibility(float level, const Engine::Vector3& lookPosition) noexcept
		{
			if (!std::isfinite(level)) {
				return;
			}
			m_visibility = std::clamp((std::max)(m_visibility, level), 0.0f, MaxVisibility);
			m_lastSeenPosition = lookPosition;
			m_hasLastSeenPosition = true;
		}

		//----------------------------------------------------------------------------
		//! 視認係数を少なくともlevelまで上げる（最後に見た位置は変えない）。
		//! @detail 捜索に入った時に使う。
		//----------------------------------------------------------------------------
		void EnemyVision::RaiseVisibility(float level) noexcept
		{
			if (std::isfinite(level)) {
				m_visibility = std::clamp((std::max)(m_visibility, level), 0.0f, MaxVisibility);
			}
		}

		//----------------------------------------------------------------------------
		//! 視認係数をlevelにする。
		//! @detail 発見・戦闘態勢で100に保つ時に使う。
		//----------------------------------------------------------------------------
		void EnemyVision::SetVisibility(float level) noexcept
		{
			if (std::isfinite(level)) {
				m_visibility = std::clamp(level, 0.0f, MaxVisibility);
			}
		}

		//----------------------------------------------------------------------------
		//! 視認係数の上がる倍率と、見えていない間に1秒で下がる量を設定する。
		//! @detail EnemyControllerが状態に合わせて毎フレーム渡す。どちらかが負か有限でなければ、どちらも変えない。
		//----------------------------------------------------------------------------
		void EnemyVision::SetVisibilityRates(float riseMultiplier, float decayPerSecond) noexcept
		{
			if (std::isfinite(riseMultiplier) && riseMultiplier >= 0.0f &&
				std::isfinite(decayPerSecond) && decayPerSecond >= 0.0f) {
				m_riseMultiplier = riseMultiplier;
				m_decayPerSecond = decayPerSecond;
			}
		}

		//----------------------------------------------------------------------------
		//! 何も見ない状態にするかを設定する。
		//! @detail Enemyが麻酔銃で眠っている間に使う。trueにした時は、視認係数を0にし、見えていない事にする。
		//----------------------------------------------------------------------------
		void EnemyVision::SetBlinded(bool blinded) noexcept
		{
			m_isBlinded = blinded;
			if (blinded) {
				m_visibility = 0.0f;
				m_canSeeTarget = false;
			}
		}

		//----------------------------------------------------------------------------
		//! Player以外の点が、扇形の範囲内で視線も通るかを返す。
		//! @detail 眠っているEnemyなどを見つけるのに使う。眠っている間は見えない。
		//! 視線は目の高さからpointへそのまま通す。
		//----------------------------------------------------------------------------
		bool EnemyVision::CanSeePoint(const Engine::Vector3& point)
		{
			if (!m_transform) {
				ResolveTransform();
			}
			float distance = 0.0f;
			if (!m_transform || m_isBlinded || !IsInViewFan(point, distance)) {
				return false;
			}
			const Engine::Vector3 eye = m_transform->GetPosition() + Engine::Vector3(0.0f, m_eyeHeight, 0.0f);
			return IsLineClear(eye, point);
		}

		//----------------------------------------------------------------------------
		//! 見る相手を差し替える。
		//! @detail nullptrにした時は、すぐに見えていない事にする。
		//----------------------------------------------------------------------------
		void EnemyVision::SetTarget(Engine::Component::Transform* target) noexcept
		{
			m_target = target;
			if (!m_target) {
				m_canSeeTarget = false;
			}
		}

		//----------------------------------------------------------------------------
		//! 見える水平距離を設定する。
		//! @detail 0以下か有限でない値は受け付けない。
		//----------------------------------------------------------------------------
		void EnemyVision::SetViewDistance(float distance) noexcept
		{
			if (IsFinitePositive(distance)) {
				m_viewDistance = distance;
			}
		}

		//----------------------------------------------------------------------------
		//! 正面から左右それぞれの角度を設定する。
		//----------------------------------------------------------------------------
		void EnemyVision::SetHalfAngle(float radians) noexcept
		{
			// 真後ろまで含めると扇形の判定にならないため、180度未満に限る。
			if (IsFinitePositive(radians) && radians < Engine::PI) {
				m_halfAngle = radians;
			}
		}

		//----------------------------------------------------------------------------
		//! 目の高さを設定する。
		//! @detail 有限でない値は受け付けない。
		//----------------------------------------------------------------------------
		void EnemyVision::SetEyeHeight(float height) noexcept
		{
			if (std::isfinite(height)) {
				m_eyeHeight = height;
			}
		}

		//----------------------------------------------------------------------------
		//! Playerが立っている時に視線を通す高さを設定する。
		//! @detail どちらかが有限でなければ、どちらも変えない。
		//----------------------------------------------------------------------------
		void EnemyVision::SetTargetSightHeights(float headHeight, float chestHeight) noexcept
		{
			if (std::isfinite(headHeight) && std::isfinite(chestHeight)) {
				m_targetHeadHeight = headHeight;
				m_targetChestHeight = chestHeight;
			}
		}

		//----------------------------------------------------------------------------
		//! Playerがしゃがんでいる時に視線を通す高さを設定する。
		//! @detail どちらかが有限でなければ、どちらも変えない。
		//----------------------------------------------------------------------------
		void EnemyVision::SetTargetCrouchSightHeights(float headHeight, float chestHeight) noexcept
		{
			if (std::isfinite(headHeight) && std::isfinite(chestHeight)) {
				m_targetCrouchHeadHeight = headHeight;
				m_targetCrouchChestHeight = chestHeight;
			}
		}

		//----------------------------------------------------------------------------
		//! Playerが伏せている時に視線を通す高さを設定する。
		//! @detail どちらかが有限でなければ、どちらも変えない。
		//----------------------------------------------------------------------------
		void EnemyVision::SetTargetProneSightHeights(float headHeight, float chestHeight) noexcept
		{
			if (std::isfinite(headHeight) && std::isfinite(chestHeight)) {
				m_targetProneHeadHeight = headHeight;
				m_targetProneChestHeight = chestHeight;
			}
		}

		//----------------------------------------------------------------------------
		//! しゃがみ・走りの時の、視認係数の上がる速さの倍率を設定する。
		//! @detail どちらかが負か有限でなければ、どちらも変えない。
		//----------------------------------------------------------------------------
		void EnemyVision::SetPostureFillMultipliers(float crouching, float running) noexcept
		{
			if (std::isfinite(crouching) && crouching >= 0.0f &&
				std::isfinite(running) && running >= 0.0f) {
				m_crouchingFillMultiplier = crouching;
				m_runningFillMultiplier = running;
			}
		}

		//----------------------------------------------------------------------------
		//! 伏せている時（匍匐）の、視認係数の上がる速さの倍率を設定する。
		//! @detail 負か有限でない値は受け付けない。
		//----------------------------------------------------------------------------
		void EnemyVision::SetProneFillMultiplier(float prone) noexcept
		{
			if (std::isfinite(prone) && prone >= 0.0f) {
				m_proneFillMultiplier = prone;
			}
		}

		//----------------------------------------------------------------------------
		//! 視認係数が0から100になる秒数を、距離ごとに設定する。
		//! @detail nearDistanceが負・秒数が0以下・どれかが有限でなければ、どれも変えない。
		//----------------------------------------------------------------------------
		void EnemyVision::SetFillSeconds(
			float nearDistance, float nearFillSeconds, float farFillSeconds) noexcept
		{
			if (std::isfinite(nearDistance) && nearDistance >= 0.0f &&
				IsFinitePositive(nearFillSeconds) && IsFinitePositive(farFillSeconds)) {
				m_nearDistance = nearDistance;
				m_nearFillSeconds = nearFillSeconds;
				m_farFillSeconds = farFillSeconds;
			}
		}


		//----------------------------------------------------------------------------
		//! 同じGameObjectのTransformを探して覚える。
		//----------------------------------------------------------------------------
		void EnemyVision::ResolveTransform() noexcept
		{
			Engine::GameObject* owner = GetOwner();
			m_transform = owner
				? owner->GetComponent<Engine::Component::Transform>()
				: nullptr;
		}

		//----------------------------------------------------------------------------
		//! 扇形の範囲と視線の両方を満たすかを返す。
		//! @detail Playerの姿勢（立ち・しゃがみ・伏せ）に合わせた頭と胴の高さへ、目の高さから視線を通す。
		//----------------------------------------------------------------------------
		bool EnemyVision::CheckSight(float& outDistance)
		{
			if (!m_transform || !m_target) {
				return false;
			}
			// 隠れ場所に隠れているPlayerは見えない。隠れる瞬間を見られていた時は、どこに入ったかを知られているので、
			// 隠れ場所の中でも見えている扱いにする（企画書「隠れ場所」：入る瞬間を見られると、中でも撃たれる）。
			if (m_targetHiding && m_targetHiding->IsHidden() && !m_targetHiding->IsExposed()) {
				return false;
			}

			const Engine::Vector3 position = m_transform->GetPosition();
			const Engine::Vector3 targetPosition = m_target->GetPosition();
			float distance = 0.0f;
			if (!IsInViewFan(targetPosition, distance)) {
				return false;
			}

			// 頭と胴のどちらかへ視線が通れば見えている。物陰から頭だけ出ていても見つかる。
			const Engine::Vector3 eye = position + Engine::Vector3(0.0f, m_eyeHeight, 0.0f);
			// しゃがんでいれば低い位置へ視線を通すので、低い物陰に隠れられる。伏せていれば、さらに低い位置へ通す。
			const bool isProne = m_targetPosture && m_targetPosture->IsProne();
			const bool isCrouching = IsTargetCrouching();
			const std::array<float, 2> sightHeights = {
				isProne ? m_targetProneHeadHeight : (isCrouching ? m_targetCrouchHeadHeight : m_targetHeadHeight),
				isProne ? m_targetProneChestHeight : (isCrouching ? m_targetCrouchChestHeight : m_targetChestHeight) };
			for (const float height : sightHeights) {
				if (IsLineClear(eye, targetPosition + Engine::Vector3(0.0f, height, 0.0f))) {
					outDistance = distance;
					return true;
				}
			}
			return false;
		}

		//----------------------------------------------------------------------------
		//! 今の位置関係で、Playerのどこを狙えるかを返す。
		//! @detail Enemyの銃が、撃つ瞬間に呼ぶ。扇形の範囲と視線は、見えているかの判定と同じ。
		//! 胴へ視線が通れば胴、胴が物陰で頭だけ見えていれば頭（outHeadOnlyがtrue）。
		//! 眠っている間と、隠れている（隠れる瞬間を見られていない）間は狙えない。
		//----------------------------------------------------------------------------
		bool EnemyVision::FindAimPoint(Engine::Vector3& outPoint, bool& outHeadOnly)
		{
			outHeadOnly = false;
			if (!m_transform) {
				ResolveTransform();
			}
			if (!m_transform || !m_target || m_isBlinded) {
				return false;
			}
			if (m_targetHiding && m_targetHiding->IsHidden() && !m_targetHiding->IsExposed()) {
				return false;
			}
			const Engine::Vector3 targetPosition = m_target->GetPosition();
			float distance = 0.0f;
			if (!IsInViewFan(targetPosition, distance)) {
				return false;
			}
			const Engine::Vector3 eye = m_transform->GetPosition() + Engine::Vector3(0.0f, m_eyeHeight, 0.0f);
			const bool isProne = m_targetPosture && m_targetPosture->IsProne();
			const bool isCrouching = IsTargetCrouching();
			const float headHeight = isProne ? m_targetProneHeadHeight : (isCrouching ? m_targetCrouchHeadHeight : m_targetHeadHeight);
			const float chestHeight = isProne ? m_targetProneChestHeight : (isCrouching ? m_targetCrouchChestHeight : m_targetChestHeight);
			// 大きい的（胴）を先に狙う。
			const Engine::Vector3 chest = targetPosition + Engine::Vector3(0.0f, chestHeight, 0.0f);
			if (IsLineClear(eye, chest)) {
				outPoint = chest;
				return true;
			}
			const Engine::Vector3 head = targetPosition + Engine::Vector3(0.0f, headHeight, 0.0f);
			if (IsLineClear(eye, head)) {
				outPoint = head;
				outHeadOnly = true;
				return true;
			}
			return false;
		}

		//----------------------------------------------------------------------------
		//! pointが扇形の範囲（水平の距離と角度）に入っているかを返す。
		//----------------------------------------------------------------------------
		bool EnemyVision::IsInViewFan(const Engine::Vector3& point, float& outDistance) const noexcept
		{
			if (!m_transform) {
				return false;
			}
			// 扇形は水平面で判定し、高さの差は視線のレイだけで扱う。
			Engine::Vector3 toPoint = point - m_transform->GetPosition();
			toPoint.y = 0.0f;
			const float distance = toPoint.Length();
			if (!std::isfinite(distance) || distance > m_viewDistance) {
				return false;
			}
			// 重なるほど近ければ向きに関係なく見えているものとし、正規化の失敗も避ける。
			if (distance > DirectionEpsilon) {
				const Engine::Vector3 forward = GetForward();
				const float cosine = forward.Dot(toPoint / distance);
				if (cosine < std::cos(m_halfAngle)) {
					return false;
				}
			}
			outDistance = distance;
			return true;
		}

		//----------------------------------------------------------------------------
		//! fromからtoまでの間に、壁・床が無いかを返す。
		//! @detail 長さが有限でない時は遮られている扱い、ほぼ0の時は通っている扱いにする。
		//----------------------------------------------------------------------------
		bool EnemyVision::IsLineClear(const Engine::Vector3& from, const Engine::Vector3& to)
		{
			Engine::Vector3 direction = to - from;
			const float length = direction.Length();
			if (!std::isfinite(length)) {
				return false;
			}
			if (length <= DirectionEpsilon) {
				return true;
			}
			direction /= length;

			// PlayerとEnemyは遮蔽レイヤーに含まれないので、自身や相手のColliderを除外する指定は不要。
			Engine::Collision::RaycastHit hit;
			const bool blocked = Engine::Manager::ColliderManager::Instance().Raycast(
				from,
				direction,
				length,
				SightBlockMask,
				hit);
			return !blocked;
		}

		//----------------------------------------------------------------------------
		//! 距離distanceで、視認係数が0から100になる秒数を返す。
		//! @detail 近いとみなす距離以内は近い時の秒数、見える距離いっぱいは遠い時の秒数で、間は直線補間する。
		//----------------------------------------------------------------------------
		float EnemyVision::GetFillSeconds(float distance) const noexcept
		{
			const float range = m_viewDistance - m_nearDistance;
			if (range <= DirectionEpsilon) {
				return m_nearFillSeconds;
			}
			const float ratio = std::clamp((distance - m_nearDistance) / range, 0.0f, 1.0f);
			return m_nearFillSeconds + (m_farFillSeconds - m_nearFillSeconds) * ratio;
		}

		//----------------------------------------------------------------------------
		//! Playerの姿勢による、視認係数の上がる速さの倍率を返す。
		//! @detail 走り・匍匐・しゃがみの順に見る。姿勢が分からない時と、立って歩いている時は1倍。
		//----------------------------------------------------------------------------
		float EnemyVision::GetPostureFillMultiplier() const noexcept
		{
			if (!m_targetPosture) {
				return 1.0f;
			}
			if (m_targetPosture->IsRunning()) {
				return m_runningFillMultiplier;
			}
			if (m_targetPosture->IsProne()) {
				return m_proneFillMultiplier;
			}
			return m_targetPosture->IsCrouching() ? m_crouchingFillMultiplier : 1.0f;
		}

		//----------------------------------------------------------------------------
		//! Playerがしゃがんでいるかを返す。
		//----------------------------------------------------------------------------
		bool EnemyVision::IsTargetCrouching() const noexcept
		{
			return m_targetPosture && m_targetPosture->IsCrouching();
		}

		//----------------------------------------------------------------------------
		//! 扇形の正面の向きを返す。
		//----------------------------------------------------------------------------
		Engine::Vector3 EnemyVision::GetForward() const noexcept
		{
			// 体（Transform）の向きへ、頭の向きのずれを足した向き。
			float yaw = m_lookYaw;
			if (m_transform) {
				const Engine::Vector3 forward = Engine::Vector3::Transform(
					Engine::Vector3::UnitZ, m_transform->GetRotation());
				if (forward.x * forward.x + forward.z * forward.z > DirectionEpsilon) {
					yaw += std::atan2(forward.x, forward.z);
				}
			}
			return Engine::Vector3(std::sin(yaw), 0.0f, std::cos(yaw));
		}

		//----------------------------------------------------------------------------
		//! 視界の扇形を、エディタのギズモとして床の上に描く。
		//----------------------------------------------------------------------------
		void EnemyVision::OnDrawGizmos()
		{
			// 視界の扇形を床の少し上に描く。色は視認係数0で緑、上がっている途中で黄、100で赤。
			if (!m_transform) {
				return;
			}
			const ImU32 color = m_visibility >= MaxVisibility
				? FanFoundColor
				: (m_visibility > 0.0f ? FanNoticeColor : FanIdleColor);
			const Engine::Vector3 forward = GetForward();
			Engine::Editor::Gizmos::FanXZ(
				m_transform->GetPosition() + Engine::Vector3(0.0f, FanHeight, 0.0f),
				m_viewDistance, std::atan2(forward.x, forward.z), m_halfAngle, color, FanSegments);
		}

		//----------------------------------------------------------------------------
		//! 視界の広さ・視線の高さ・視認係数の上がる速さを、Enemyの調整値としてvisitorへ渡す。
		//! @detail 値はPropertyScope::Kind（種類ごとの値）で渡す。受け取った値はSetterを通して確かめる。
		//----------------------------------------------------------------------------
		void EnemyVision::Reflect(Engine::Reflection::PropertyVisitor& visitor)
		{
			visitor.SetScope(Engine::Reflection::PropertyScope::Kind);
			using Engine::Reflection::ReflectFloat;
			ReflectFloat(visitor, "viewDistance", "見える距離", m_viewDistance, { 10.0f, 1500.0f, "%.0f" }, [this](float value) { SetViewDistance(value); });
			Engine::Reflection::ReflectAngle(visitor, "halfAngle", "正面から左右の角度", m_halfAngle, 1.0f, 179.0f, [this](float value) { SetHalfAngle(value); });
			ReflectFloat(visitor, "eyeHeight", "目の高さ", m_eyeHeight, { 0.0f, 200.0f, "%.1f" }, [this](float value) { SetEyeHeight(value); });
			float head = m_targetHeadHeight;
			float chest = m_targetChestHeight;
			bool changed = visitor.Float("targetHeadHeight", "視線を通す頭の高さ（立ち）", head, { 0.0f, 200.0f, "%.1f" });
			changed |= visitor.Float("targetChestHeight", "視線を通す胴の高さ（立ち）", chest, { 0.0f, 200.0f, "%.1f" });
			if (changed) {
				SetTargetSightHeights(head, chest);
			}
			head = m_targetCrouchHeadHeight;
			chest = m_targetCrouchChestHeight;
			changed = visitor.Float("targetCrouchHeadHeight", "視線を通す頭の高さ（しゃがみ）", head, { 0.0f, 200.0f, "%.1f" });
			changed |= visitor.Float("targetCrouchChestHeight", "視線を通す胴の高さ（しゃがみ）", chest, { 0.0f, 200.0f, "%.1f" });
			if (changed) {
				SetTargetCrouchSightHeights(head, chest);
			}
			float crouching = m_crouchingFillMultiplier;
			float running = m_runningFillMultiplier;
			changed = visitor.Float("crouchingFillMultiplier", "視認係数の上がる倍率（しゃがみ）", crouching, { 0.0f, 3.0f, "%.2f" });
			changed |= visitor.Float("runningFillMultiplier", "視認係数の上がる倍率（走り）", running, { 0.0f, 3.0f, "%.2f" });
			if (changed) {
				SetPostureFillMultipliers(crouching, running);
			}
			head = m_targetProneHeadHeight;
			chest = m_targetProneChestHeight;
			changed = visitor.Float("targetProneHeadHeight", "視線を通す頭の高さ（匍匐）", head, { 0.0f, 200.0f, "%.1f" });
			changed |= visitor.Float("targetProneChestHeight", "視線を通す胴の高さ（匍匐）", chest, { 0.0f, 200.0f, "%.1f" });
			if (changed) {
				SetTargetProneSightHeights(head, chest);
			}
			float prone = m_proneFillMultiplier;
			if (visitor.Float("proneFillMultiplier", "視認係数の上がる倍率（匍匐）", prone, { 0.0f, 3.0f, "%.2f" })) {
				SetProneFillMultiplier(prone);
			}
			float nearDistance = m_nearDistance;
			float nearFillSeconds = m_nearFillSeconds;
			float farFillSeconds = m_farFillSeconds;
			changed = visitor.Float("nearDistance", "近いとみなす距離", nearDistance, { 0.0f, 1500.0f, "%.0f" });
			changed |= visitor.Float("nearFillSeconds", "近い時に0から100になる秒数", nearFillSeconds, { 0.05f, 10.0f, "%.2f" });
			changed |= visitor.Float("farFillSeconds", "遠い時に0から100になる秒数", farFillSeconds, { 0.05f, 10.0f, "%.2f" });
			if (changed) {
				SetFillSeconds(nearDistance, nearFillSeconds, farFillSeconds);
			}
		}
	} // namespace Component
} // namespace Game
