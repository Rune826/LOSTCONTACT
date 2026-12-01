#include "PlayerCover.h"

#include <algorithm>
#include <cmath>

#include "../CharacterFigure/CharacterFigure.h"
#include "../PlayerCamera/PlayerCamera.h"
#include "../PlayerController/PlayerController.h"
#include "../../../Engine/Collision/CollisionTypes.h"
#include "../../../Engine/Component/Collider/LayerMask.h"
#include "../../../Engine/Component/Transform/Transform.h"
#include "../../../Engine/Reflection/PropertyVisitor.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../Prefab/PrefabSettings.h"
#include "../../../Engine/Manager/ColliderManager/ColliderManager.h"
#include "../../../Engine/Utility/Debug/Debug.h"

namespace Game {
	namespace Component {
		namespace {
			// 肩を付けられる相手。壁・柱・箱・ロッカー（すべてWallレイヤー）。
			constexpr Engine::LayerMask CoverMask =
				Engine::LayerMask::FromLayer(Engine::CollisionLayer::Wall);
			// 壁を探すレイの高さ（足元から）。胴の高さで探し、低い物陰は腰の高さで追い、目の少し下で低いかを確かめる。
			constexpr float ChestRayHeight = Prefab::PlayerChestHeight;
			constexpr float LowRayHeight = 30.0f;
			constexpr float LowCoverCheckHeight = 75.0f;
			// 壁の面とみなす法線の傾き（上下成分の大きさ）の上限。
			constexpr float WallNormalMaxY = 0.3f;
			// カバー中に体と壁の間に残す隙間と、壁を追うレイの余裕。
			constexpr float CoverGap = 0.5f;
			constexpr float FollowRayMargin = 20.0f;
			// 体の両端のレイは、体の端から少し内側で飛ばす（壁の端ちょうどで当たり外れが揺れないように）。
			constexpr float SideRayInset = 1.0f;
			// 端の余裕を足した後の、体の前後の広がりの下限。端のレイ（体の端からSideRayInsetだけ内側）が、中心より外にあるようにする。
			constexpr float MinBodyExtent = 2.0f;
			// 進む向きの、体の先からこの距離の所に壁が無ければ「壁の端」とみなす。
			constexpr float EdgeProbeDistance = 6.0f;
			// 背中側の壁がこれより大きく向きを変えたら、別の面（角の向こう）とみなす。
			constexpr float SameWallCosine = 0.8f;
			// 壁から離れる方への入力がこれ以上なら抜ける。
			constexpr float ExitInputCosine = 0.5f;
			// 向きを変えた・姿勢の値を変えたなどで体の広がりが増えた時に、陰に入る位置を探す範囲（体の半径の倍）と、
			// そこへ戻す速さ（units/s。一瞬で飛ばないように）。
			constexpr float CoverSearchRadiusScale = 2.0f;
			constexpr float CoverRecoverSpeed = 80.0f;
			// 角の回り込み。進む向きへの入力（向きとの内積）がこれ以上で押し続けたら回り込む。
			constexpr float CornerInputCosine = 0.5f;
			// 外側の角の側面を探すレイは、もとの面からこの距離だけ奥（壁の中）の高さを、端の向こうから戻る向きへ飛ばす。
			constexpr float CornerProbeDepth = 3.0f;
			// 回り込んだ時の入力とこれ以上近い向きの入力が続く間は、離れる方への入力として抜けない（約25度）。
			constexpr float CornerHeldInputCosine = 0.9f;
			// 入る前の向きの横成分がこれより小さければ、入る前の体の向きで向く側を決める。
			constexpr float FacingInputThreshold = 0.05f;
			// 壁の途中で構えて抜けた所から、水平にこの距離までで同じ壁へ入り直したら、構えていた向きから向く側を決める。
			constexpr float AimExitReenterDistance = 40.0f;
			// 銃を向けていた向きの、壁に沿った成分がこれ以上なら、その側を向く（約15度）。それより壁の方を向いていたら、構える前の側のまま。
			constexpr float AimFacingMinLateral = 0.26f;
			// カバー中の、肩越しに寄せる側の決め方。向いている側（体を出した向き）と壁の外向きを足した向きが、画面の右・左のどちらへ
			// これ以上寄っていれば、その側にする（どちらとも言えない向きでは、今の側のまま。境目で行き来しないように）。
			constexpr float ShoulderSideMinLateral = 0.2f;
			// 面の幅を測る時に、壁に沿ってレイを飛ばす間隔。測った幅は、本当の幅よりこの2倍まで短くなる。
			constexpr float CoverWidthStep = 1.0f;

			Engine::Vector3 TangentOf(const Engine::Vector3& normal) noexcept
			{
				return Engine::Vector3(normal.z, 0.0f, -normal.x);
			}
		}

		PlayerCover::PlayerCover(PlayerController* controller, float playerRadius) noexcept
			: m_controller(controller),
			m_playerRadius(playerRadius)
		{
		}

		void PlayerCover::Init()
		{
			Engine::GameObject* owner = GetOwner();
			m_transform = owner ? owner->GetComponent<Engine::Component::Transform>() : nullptr;
			if (!m_controller || !m_transform) {
				Engine::LogError("PlayerCoverにはPlayerControllerとTransformが必要です。");
				SetActive(false);
				return;
			}
		}

		void PlayerCover::Update(float deltaTime)
		{
			if (!std::isfinite(deltaTime) || deltaTime <= 0.0f) {
				return;
			}
			// 外からカバーを解かれた（自己検証の置き直しなど）時は、構えの様子と角の回り込みも戻しておく。
			if (!IsInCover() && m_aimState != AimState::None) {
				m_aimState = AimState::None;
				m_leanBlend = 0.0f;
			}
			if (!IsInCover()) {
				CancelCornerTurn();
			}
			UpdateShoulderSide();
			// 操作が止まっている（隠れた・決着した）時は、カバーに入らず、入っていれば抜ける。
			if (!m_controller->IsControlEnabled()) {
				m_pushTimer = 0.0f;
				if (IsInCover()) {
					Exit();
				}
				return;
			}

			// 構えている間、銃を向けている向き（カメラの水平の向き。カメラが無ければ体の向き）を覚える。
			// 構えを離した時（カバーの中でも、壁の途中で抜けた後でも）、最後に向けていた側を向くために使う。
			if (m_controller->IsAiming()) {
				Engine::Vector3 aimForward = m_camera
					? m_camera->GetForward()
					: Engine::Vector3::Transform(Engine::Vector3::UnitZ, m_transform->GetRotation());
				aimForward.y = 0.0f;
				if (aimForward.LengthSquared() > 1.0e-6f) {
					aimForward.Normalize();
					m_aimForward = aimForward;
					m_hasAimForward = true;
				}
			}

			const Engine::Vector3 input = m_controller->GetMoveInputDirection();
			if (IsInCover()) {
				// 角を回り込んでいる間は、構え・抜ける・押し続ける判定をせず、道に沿って動かすだけにする。
				if (m_isTurningCorner) {
					UpdateCornerTurn(deltaTime);
					return;
				}
				UpdateAim(deltaTime);
				if (!IsInCover() || m_aimState != AimState::None) {
					m_cornerPushTimer = 0.0f;
					return;
				}
				// 回り込んだ時と同じ向きの入力が続いている間は、新しい面から離れる方への入力でも抜けない。
				if (m_hasCornerHeldInput) {
					if (input.LengthSquared() > 0.0f && input.Dot(m_cornerHeldInput) >= CornerHeldInputCosine) {
						if (m_isLowCover && !m_controller->IsCrouching()) {
							m_controller->SetCrouching(true);
						}
						return;
					}
					m_hasCornerHeldInput = false;
				}
				// 壁から離れる方へ入力したら抜ける。
				if (input.Dot(m_controller->GetCoverNormal()) > ExitInputCosine) {
					Exit();
					return;
				}
				// 角：進む向きへ押し続けて0.2秒たったら（入るのと同じ秒数）、隣の面へ回り込めるか確かめる。
				// 回り込めなければ（細い壁の端など）、端で止まったまま、また0.2秒ごとに確かめる。
				if (input.Dot(m_controller->GetCoverFacing()) >= CornerInputCosine) {
					m_cornerPushTimer += deltaTime;
					if (m_cornerPushTimer >= m_pushSeconds) {
						m_cornerPushTimer = 0.0f;
						if (TryTurnCorner(input)) {
							return;
						}
					}
				}
				else {
					m_cornerPushTimer = 0.0f;
				}
				// 低い物陰ではしゃがんだままにする（Ctrlで立っても戻す）。
				if (m_isLowCover && !m_controller->IsCrouching()) {
					m_controller->SetCrouching(true);
				}
				return;
			}

			// 入力の向きに、届く距離の壁があり、壁へ向かう向きに近ければ、押し続けた時間を数える。
			// 走っている間・構えている間・伏せている間（伏せる・起きる途中も）は入らない（企画書「匍匐（初版の値）」）。
			Engine::Vector3 normal;
			float distance = 0.0f;
			if (input.LengthSquared() > 0.0f && !m_controller->IsRunning() && !m_controller->IsAiming() &&
				!m_controller->IsProne() && !m_controller->IsChangingPosture() &&
				FindWall(m_transform->GetPosition(), input, ChestRayHeight, m_playerRadius + m_reach, normal, distance) &&
				input.Dot(-normal) >= std::cos(m_maxAngle)) {
				m_pushTimer += deltaTime;
				if (m_pushTimer >= m_pushSeconds) {
					Enter(normal, input);
				}
			}
			else {
				m_pushTimer = 0.0f;
			}
		}

		void PlayerCover::LateUpdate(float deltaTime)
		{
			// 操作が止まった（隠れた・決着した）フレームは、そのままカバーを解く。
			// Updateの後でPlayerHidingが隠れ場所の正面へ置いた位置を、カバーの位置へ戻さないため。
			if (IsInCover() && !m_controller->IsControlEnabled()) {
				Exit();
				return;
			}
			// 端から体を出している間・立ち上がっている間・角を回り込んでいる間は、位置を戻さない。
			if (!IsInCover() || m_aimState != AimState::None || m_isTurningCorner) {
				return;
			}
			// 押し戻し後の位置で、体が全部壁の陰か確かめる。外れていれば（端を越えた）、陰に入っていた最後の位置へ戻して止める。
			const Engine::Vector3 coverNormal = m_controller->GetCoverNormal();
			const Engine::Vector3 facing = m_controller->GetCoverFacing();
			Engine::Vector3 position = m_transform->GetPosition();
			if (IsBodyCovered(position, coverNormal, facing)) {
				// 少し離れてしまったら、体を壁へ戻す。
				Engine::Vector3 normal;
				float distance = 0.0f;
				if (FindWall(position, -coverNormal, GetFollowHeight(), m_playerRadius + FollowRayMargin, normal, distance)) {
					const float gap = distance - m_playerRadius;
					if (gap > CoverGap * 4.0f) {
						position -= coverNormal * (gap - CoverGap);
						SetPositionAndRefollow(position);
					}
				}
				m_lastValidPosition = position;
				return;
			}
			// 端を越えた。陰に入っていた最後の位置へ戻して止める。
			// その位置でも陰から出ている（向きを変えて体の前が端の側になった時など）なら、陰に入る一番近い位置へ少しずつ戻す。
			Engine::Vector3 last(m_lastValidPosition.x, position.y, m_lastValidPosition.z);
			Engine::Vector3 covered = last;
			if (!IsBodyCovered(last, coverNormal, facing) &&
				FindCoveredPosition(covered, coverNormal, facing, m_playerRadius * CoverSearchRadiusScale)) {
				const Engine::Vector3 toCovered = covered - last;
				const float length = toCovered.Length();
				const float maxStep = CoverRecoverSpeed * (std::isfinite(deltaTime) ? (std::max)(deltaTime, 0.0f) : 0.0f);
				m_lastValidPosition = length <= maxStep ? covered : last + toCovered * (maxStep / length);
			}
			position.x = m_lastValidPosition.x;
			position.z = m_lastValidPosition.z;
			SetPositionAndRefollow(position);
			Engine::Vector3 normal;
			float distance = 0.0f;
			if (!FindWall(position, -coverNormal, GetFollowHeight(), m_playerRadius + FollowRayMargin, normal, distance)) {
				Exit();
			}
		}

		void PlayerCover::Uninit()
		{
			CancelCornerTurn();
			m_controller = nullptr;
			m_figure = nullptr;
			m_camera = nullptr;
			m_transform = nullptr;
			m_pushTimer = 0.0f;
			m_isLowCover = false;
			m_aimState = AimState::None;
			m_leanBlend = 0.0f;
			m_hasAimExit = false;
			m_hasAimForward = false;
		}

		void PlayerCover::SetEnterParameters(float reach, float pushSeconds, float maxAngle) noexcept
		{
			if (std::isfinite(reach) && reach >= 0.0f && std::isfinite(pushSeconds) && pushSeconds >= 0.0f &&
				std::isfinite(maxAngle) && maxAngle > 0.0f && maxAngle < Engine::PI * 0.5f) {
				m_reach = reach;
				m_pushSeconds = pushSeconds;
				m_maxAngle = maxAngle;
			}
		}

		void PlayerCover::SetSideSpeed(float speed) noexcept
		{
			if (std::isfinite(speed) && speed >= 0.0f) {
				m_sideSpeed = speed;
				// カバー中なら、入る時に写した速さも変える（入り直すまで古い値のままにしない）。
				if (m_controller && IsInCover()) {
					m_controller->SetCoverSideSpeed(speed);
				}
			}
		}

		void PlayerCover::SetCornerSpeed(float speed) noexcept
		{
			if (std::isfinite(speed) && speed > 0.0f) {
				m_cornerSpeed = speed;
			}
		}

		void PlayerCover::SetEdgeMargin(float margin) noexcept
		{
			if (std::isfinite(margin)) {
				m_edgeMargin = margin;
			}
		}

		void PlayerCover::SetMinCoverWidth(float width) noexcept
		{
			if (std::isfinite(width)) {
				m_minCoverWidth = (std::max)(width, 0.0f);
			}
		}

		void PlayerCover::SetLeanParameters(float distance, float seconds) noexcept
		{
			if (std::isfinite(distance) && distance >= 0.0f && std::isfinite(seconds) && seconds > 0.0f) {
				m_leanDistance = distance;
				m_leanSeconds = seconds;
			}
		}

		bool PlayerCover::IsInCover() const noexcept
		{
			return m_controller && m_controller->IsInCover();
		}

		bool PlayerCover::IsAtEdge() const
		{
			if (!IsInCover() || !m_transform) {
				return false;
			}
			// 進む向きの、体の先（見た目の広がりを含む）の少し向こうで背中側に同じ壁が無ければ端。
			const Engine::Vector3 coverNormal = m_controller->GetCoverNormal();
			const Engine::Vector3 facing = m_controller->GetCoverFacing();
			float front = 0.0f;
			float back = 0.0f;
			GetBodyExtents(coverNormal, facing, front, back);
			const Engine::Vector3 probe = m_transform->GetPosition() + facing * (front + EdgeProbeDistance);
			Engine::Vector3 normal;
			float distance = 0.0f;
			return !FindWall(probe, -coverNormal, GetFollowHeight(), m_playerRadius + FollowRayMargin, normal, distance) ||
				normal.Dot(coverNormal) < SameWallCosine;
		}

		bool PlayerCover::FindWall(
			const Engine::Vector3& position, const Engine::Vector3& direction, float height, float length,
			Engine::Vector3& outNormal, float& outDistance) const
		{
			Engine::Vector3 flat(direction.x, 0.0f, direction.z);
			if (flat.LengthSquared() <= 1.0e-8f) {
				return false;
			}
			flat.Normalize();
			Engine::Collision::RaycastHit hit;
			if (!Engine::Manager::ColliderManager::Instance().Raycast(
				position + Engine::Vector3(0.0f, height, 0.0f), flat, length, CoverMask, hit)) {
				return false;
			}
			// 床や箱の上面のような水平な面には肩を付けない。
			if (std::abs(hit.Normal.y) > WallNormalMaxY) {
				return false;
			}
			outNormal = Engine::Vector3(hit.Normal.x, 0.0f, hit.Normal.z);
			outNormal.Normalize();
			outDistance = hit.Distance;
			return true;
		}

		bool PlayerCover::IsBodyCovered(
			const Engine::Vector3& position, const Engine::Vector3& coverNormal, const Engine::Vector3& facing) const
		{
			// 体の中心と、壁に沿った前後の端（見た目の広がりを含む体の端の少し内側）の3か所で、背中側に同じ向きの壁があれば、体は全部壁の陰。
			float front = 0.0f;
			float back = 0.0f;
			GetBodyExtents(coverNormal, facing, front, back);
			for (const float offset : { 0.0f, front - SideRayInset, -(back - SideRayInset) }) {
				Engine::Vector3 normal;
				float distance = 0.0f;
				if (!FindWall(position + facing * offset, -coverNormal, GetFollowHeight(),
					m_playerRadius + FollowRayMargin, normal, distance) ||
					normal.Dot(coverNormal) < SameWallCosine) {
					return false;
				}
			}
			return true;
		}

		float PlayerCover::MeasureCoverWidth(
			const Engine::Vector3& position, const Engine::Vector3& coverNormal, float limit) const
		{
			// 背中側に同じ向きの壁があるかを、壁に沿って少しずつずらして確かめる。外れた所（面の端・隙間・別の向きの面）で止める。
			const Engine::Vector3 tangent = TangentOf(coverNormal);
			const auto hasWallAt = [&](float offset) {
				Engine::Vector3 normal;
				float distance = 0.0f;
				return FindWall(position + tangent * offset, -coverNormal, GetFollowHeight(),
					m_playerRadius + FollowRayMargin, normal, distance) &&
					normal.Dot(coverNormal) >= SameWallCosine;
			};
			if (!hasWallAt(0.0f)) {
				return 0.0f;
			}
			float width = 0.0f;
			for (const float side : { 1.0f, -1.0f }) {
				for (float offset = CoverWidthStep; width < limit && hasWallAt(side * offset); offset += CoverWidthStep) {
					width += CoverWidthStep;
				}
			}
			return width;
		}

		bool PlayerCover::IsCoverWideEnough(const Engine::Vector3& position, const Engine::Vector3& coverNormal) const
		{
			// 測った幅は本当の幅より少し短い（両端でレイの間隔の分）ので、その分を見込んで比べる。
			return m_minCoverWidth <= 0.0f ||
				MeasureCoverWidth(position, coverNormal, m_minCoverWidth) >= m_minCoverWidth - CoverWidthStep * 2.0f;
		}

		bool PlayerCover::FindCoveredPosition(
			Engine::Vector3& position, const Engine::Vector3& coverNormal, const Engine::Vector3& facing, float maxOffset) const
		{
			const int steps = static_cast<int>(maxOffset) * 2;
			for (int step = 0; step <= steps; ++step) {
				const float offset = (step % 2 == 0 ? 1.0f : -1.0f) * static_cast<float>((step + 1) / 2);
				if (IsBodyCovered(position + facing * offset, coverNormal, facing)) {
					position += facing * offset;
					return true;
				}
			}
			return false;
		}

		Engine::Vector3 PlayerCover::GetFacingAfterAim(
			const Engine::Vector3& coverNormal, const Engine::Vector3& previousFacing) const noexcept
		{
			if (!m_hasAimForward) {
				return previousFacing;
			}
			const Engine::Vector3 tangent = TangentOf(coverNormal);
			const float lateral = m_aimForward.Dot(tangent);
			if (std::abs(lateral) < AimFacingMinLateral) {
				return previousFacing;
			}
			return lateral > 0.0f ? tangent : -tangent;
		}

		void PlayerCover::GetBodyExtents(
			const Engine::Vector3& coverNormal, const Engine::Vector3& facing, float& outFront, float& outBack) const noexcept
		{
			outFront = m_playerRadius;
			outBack = m_playerRadius;
			if (m_figure) {
				// 体の右は、正面(+Z)を回した向きから求める（CharacterFigureと同じ）。
				const Engine::Vector3 right(facing.z, 0.0f, -facing.x);
				const bool wallOnRight = (-coverNormal).Dot(right) >= 0.0f;
				const CharacterFigure::CoverExtent extent = m_figure->GetCoverExtent(wallOnRight, m_controller->IsCrouching());
				outFront = (std::max)(outFront, extent.Front);
				outBack = (std::max)(outBack, extent.Back);
			}
			// 端で止まる位置の余裕（調整値）。広がりを使う全ての判定（陰に入っているか・端か・端から出す距離・角の探し方）に同じ値が効く。
			outFront = (std::max)(outFront + m_edgeMargin, MinBodyExtent);
			outBack = (std::max)(outBack + m_edgeMargin, MinBodyExtent);
		}

		void PlayerCover::SetPositionAndRefollow(const Engine::Vector3& position)
		{
			m_transform->SetPosition(position);
			// カメラは主人公より先にLateUpdateで追従を済ませているので、直した位置へ同じフレームのうちに追従し直させる。
			// そうしないと、カメラが直す前の位置を見たまま描かれ、壁の端で押し続けると画面が揺れる。
			if (m_camera) {
				m_camera->RefollowTarget();
			}
		}

		float PlayerCover::GetFollowHeight() const noexcept
		{
			return m_isLowCover ? LowRayHeight : ChestRayHeight;
		}

		void PlayerCover::Enter(const Engine::Vector3& wallNormal, const Engine::Vector3& input)
		{
			Engine::Vector3 position = m_transform->GetPosition();
			// 目の少し下の高さで壁が無ければ、腰の高さの低い物陰とみなす。
			Engine::Vector3 normal;
			float distance = 0.0f;
			m_isLowCover = !FindWall(position, -wallNormal, LowCoverCheckHeight, m_playerRadius + m_reach + 5.0f, normal, distance);

			// 体を壁へ付ける（体の表面と壁の間をCoverGapにする）。
			if (FindWall(position, -wallNormal, GetFollowHeight(), m_playerRadius + m_reach + FollowRayMargin, normal, distance)) {
				position -= wallNormal * (distance - m_playerRadius - CoverGap);
			}
			// 入る前の入力に横の成分があればその向き、無ければ入る前の体の向きに近い側を向く（PlayerController::EnterCoverと同じ決め方）。
			const Engine::Vector3 tangent = TangentOf(wallNormal);
			const float lateral = input.Dot(tangent);
			Engine::Vector3 facingHint = Engine::Vector3::Transform(Engine::Vector3::UnitZ, m_transform->GetRotation());
			if (std::abs(lateral) > FacingInputThreshold) {
				facingHint = tangent * lateral;
			}
			else if (m_hasAimExit && m_aimExitNormal.Dot(wallNormal) >= SameWallCosine) {
				// 壁の途中で構えて抜けた後、その場で同じ壁へ入り直す時は、銃を向けていた側を向く。壁の方を向けていた
				// （どちらの側とも言えない）なら、構える前に向いていた側を向く。入る直前の体の向きは、壁へ押す入力で壁の方へ
				// 向き直っているので使わない（使うと、向いていた側と関係なく片側へ倒れる）。
				const Engine::Vector3 moved(position.x - m_aimExitPosition.x, 0.0f, position.z - m_aimExitPosition.z);
				if (moved.Length() <= AimExitReenterDistance) {
					facingHint = GetFacingAfterAim(wallNormal, m_aimExitFacing);
				}
			}
			// 覚えた向きは、次に入る時の1回だけ使う（入れなかった時も、押し直して入る時に使えるよう、入れた時に消す）。
			const Engine::Vector3 facing = tangent.Dot(facingHint) >= 0.0f ? tangent : -tangent;
			// 低い物陰ではしゃがむので、体の広がりもしゃがんだ姿勢で測る。
			m_wasCrouching = m_controller->IsCrouching();
			if (m_isLowCover) {
				m_controller->SetCrouching(true);
			}
			// 体が全部壁の陰に入る位置を、壁に沿って体の広がり（前後の大きい方）の範囲で探す。見つからない（体より細い柱など）なら入らない。
			// 見つかっても、面の幅が足りない（樽1本など、体の幅と変わらない物）なら入らない。
			float front = 0.0f;
			float back = 0.0f;
			GetBodyExtents(wallNormal, facing, front, back);
			if (!FindCoveredPosition(position, wallNormal, facing, (std::max)(front, back)) ||
				!IsCoverWideEnough(position, wallNormal)) {
				if (m_isLowCover && !m_wasCrouching) {
					m_controller->SetCrouching(false);
				}
				m_isLowCover = false;
				m_pushTimer = 0.0f;
				return;
			}
			m_transform->SetPosition(position);
			m_lastValidPosition = position;

			m_controller->EnterCover(wallNormal, facingHint, m_sideSpeed);
			m_hasAimExit = false;
			CancelCornerTurn();
			m_aimState = AimState::None;
			m_leanBlend = 0.0f;
			m_pushTimer = 0.0f;
		}

		void PlayerCover::Exit()
		{
			m_controller->ExitCover();
			// 低い物陰では、自動でしゃがんだ・構えて立ち上がった姿勢を、入る前の姿勢へ戻す。
			if (m_isLowCover) {
				m_controller->SetCrouching(m_wasCrouching);
			}
			m_isLowCover = false;
			m_aimState = AimState::None;
			m_leanBlend = 0.0f;
			m_pushTimer = 0.0f;
			CancelCornerTurn();
		}

		void PlayerCover::UpdateAim(float deltaTime)
		{
			const bool aiming = m_controller->IsAiming();
			switch (m_aimState) {
			case AimState::None:
				if (!aiming) {
					return;
				}
				if (m_isLowCover) {
					// 低い物陰では立ち上がって、物陰越しに狙う。
					m_aimState = AimState::PopUp;
					m_controller->SetCrouching(false);
					m_controller->SetCoverMovementLocked(true);
				}
				else if (IsAtEdge()) {
					// 壁の端では、進む向きへ体を出して狙う。出る前の位置へ戻れるよう覚えておく。
					// 端で止まる位置は見た目の体の前の広がりの分だけ手前になるので、その分も多く出す。
					m_aimState = AimState::LeanOut;
					m_coverPosition = m_transform->GetPosition();
					m_leanDirection = m_controller->GetCoverFacing();
					float front = 0.0f;
					float back = 0.0f;
					GetBodyExtents(m_controller->GetCoverNormal(), m_controller->GetCoverFacing(), front, back);
					m_leanOutDistance = m_leanDistance + front - m_playerRadius;
					m_leanBlend = 0.0f;
					m_controller->SetCoverMovementLocked(true);
				}
				else {
					// 壁の途中で構えたら、カバーを抜けて構える。構えを離して入り直す時に同じ側を向けるよう、向いていた側を覚える。
					m_aimExitNormal = m_controller->GetCoverNormal();
					m_aimExitFacing = m_controller->GetCoverFacing();
					m_aimExitPosition = m_transform->GetPosition();
					m_hasAimExit = true;
					Exit();
				}
				return;
			case AimState::PopUp:
				if (!aiming) {
					// 銃を向けていた側を向いて、しゃがみへ戻る。
					m_controller->SetCoverFacing(GetFacingAfterAim(m_controller->GetCoverNormal(), m_controller->GetCoverFacing()));
					m_controller->SetCrouching(true);
					m_controller->SetCoverMovementLocked(false);
					m_aimState = AimState::None;
				}
				return;
			case AimState::LeanOut: {
				const float step = deltaTime / m_leanSeconds;
				m_leanBlend = std::clamp(m_leanBlend + (aiming ? step : -step), 0.0f, 1.0f);
				if (!aiming) {
					// 構えを離したら、戻りながら、銃を向けていた側を向く（向けていた向きは離した後は変わらないので、毎フレーム同じ結果になる）。
					m_controller->SetCoverFacing(GetFacingAfterAim(m_controller->GetCoverNormal(), m_controller->GetCoverFacing()));
				}
				// 出した向きのまま戻る（戻る途中でカバーの向きが変わっても、元の位置へ戻る）。
				Engine::Vector3 position = m_coverPosition + m_leanDirection * (m_leanOutDistance * m_leanBlend);
				position.y = m_transform->GetPosition().y;
				m_transform->SetPosition(position);
				if (!aiming && m_leanBlend <= 0.0f) {
					m_controller->SetCoverMovementLocked(false);
					m_lastValidPosition = position;
					m_aimState = AimState::None;
				}
				return;
			}
			}
		}

		void PlayerCover::UpdateShoulderSide()
		{
			if (!m_camera) {
				return;
			}
			if (!IsInCover()) {
				// カバーを出たら、プレイヤーが選んでいる側へ戻す（カバー中にFで替えていれば、その側）。
				if (m_autoShoulderSide != 0.0f) {
					m_camera->SetShoulderSide(m_camera->GetPreferredShoulderSide());
					m_autoShoulderSide = 0.0f;
				}
				return;
			}
			Engine::Vector3 forward = m_camera->GetForward();
			forward.y = 0.0f;
			if (forward.LengthSquared() <= 1.0e-6f) {
				return;
			}
			forward.Normalize();
			// 画面の右（カメラの右方向）。体の右と同じ求め方。
			const Engine::Vector3 right(forward.z, 0.0f, -forward.x);
			// 壁へ向かって見ている時は向いている側（体を出した側）、壁に沿って見ている時は壁から離れる側が、開けている側。両方を足して決める。
			// 端から体を出している間は、出した向きを使う（戻る途中でカバーの向きが変わっても、戻り切るまで同じ側）。
			const Engine::Vector3 along = m_aimState == AimState::LeanOut ? m_leanDirection : m_controller->GetCoverFacing();
			const float lateral = (along + m_controller->GetCoverNormal()).Dot(right);
			const float side = lateral >= ShoulderSideMinLateral ? 1.0f : (lateral <= -ShoulderSideMinLateral ? -1.0f : 0.0f);
			// 決めた側が変わった時だけ渡す。毎フレーム渡すと、プレイヤーがFで替えた側をすぐ上書きしてしまう。
			if (side != 0.0f && side != m_autoShoulderSide) {
				m_camera->SetShoulderSide(side);
				m_autoShoulderSide = side;
			}
		}

		bool PlayerCover::TryTurnCorner(const Engine::Vector3& input)
		{
			// 前に壁があれば内側の角、なければ壁の端の向こうの側面（外側の角）を探す。
			Engine::Vector3 newNormal;
			Engine::Vector3 end;
			const Engine::Vector3 position = m_transform->GetPosition();
			const Engine::Vector3 facing = m_controller->GetCoverFacing();
			const Engine::Vector3 oldNormal = m_controller->GetCoverNormal();
			Engine::Vector3 corner;
			if (FindInnerCorner(newNormal, end)) {
				// 内側の角は、前の壁へまっすぐ寄るだけ。
				corner = end;
			}
			else if (IsAtEdge() && FindOuterCorner(newNormal, end)) {
				// 外側の角は、進む向きへ角の外まで出てから、側面に沿って回る（角に体をこすらない）。
				corner = position + facing * (end - position).Dot(facing);
			}
			else {
				return false;
			}
			// 新しい面に沿った向きは、もとの面から離れる向き（もとの面の外向き、または内向き）。
			const Engine::Vector3 newFacing = newNormal.Dot(facing) < 0.0f ? oldNormal : -oldNormal;
			m_controller->EnterCover(newNormal, newFacing, m_sideSpeed);
			m_controller->SetCoverMovementLocked(true);
			m_isTurningCorner = true;
			m_cornerPath[0] = position;
			m_cornerPath[1] = corner;
			m_cornerPath[2] = end;
			m_cornerTravel = 0.0f;
			// 回り込んだ後に同じ入力を続けても抜けないよう、この時の入力を覚える。
			m_hasCornerHeldInput = input.LengthSquared() > 0.0f;
			m_cornerHeldInput = input;
			if (m_hasCornerHeldInput) {
				m_cornerHeldInput.Normalize();
			}
			return true;
		}

		bool PlayerCover::FindInnerCorner(Engine::Vector3& outNormal, Engine::Vector3& outEnd)
		{
			const Engine::Vector3 position = m_transform->GetPosition();
			const Engine::Vector3 oldNormal = m_controller->GetCoverNormal();
			const Engine::Vector3 facing = m_controller->GetCoverFacing();
			float front = 0.0f;
			float back = 0.0f;
			GetBodyExtents(oldNormal, facing, front, back);
			// 進む向きの、体の前の少し先までに、こちらを向いた壁があれば内側の角。
			Engine::Vector3 normal;
			float distance = 0.0f;
			if (!FindWall(position, facing, GetFollowHeight(), front + EdgeProbeDistance, normal, distance) ||
				normal.Dot(facing) > -SameWallCosine) {
				return false;
			}
			// 前の壁に体を付けた所で、新しい面に沿って体が全部隠れる位置を探す。
			Engine::Vector3 end = position + facing * (distance - m_playerRadius - CoverGap);
			if (!FindCoveredOnNewFace(end, normal, oldNormal)) {
				return false;
			}
			outNormal = normal;
			outEnd = end;
			return true;
		}

		bool PlayerCover::FindOuterCorner(Engine::Vector3& outNormal, Engine::Vector3& outEnd)
		{
			const Engine::Vector3 position = m_transform->GetPosition();
			const Engine::Vector3 oldNormal = m_controller->GetCoverNormal();
			const Engine::Vector3 facing = m_controller->GetCoverFacing();
			float front = 0.0f;
			float back = 0.0f;
			GetBodyExtents(oldNormal, facing, front, back);
			// 端の向こうの、もとの面より少し奥の所から、戻る向きへレイを飛ばして側面を探す。
			const float frontDistance = m_playerRadius + CoverGap;	// 体の中心からもとの面まで
			const float reach = front + m_playerRadius * 2.0f;
			const Engine::Vector3 origin = position - oldNormal * (frontDistance + CornerProbeDepth) + facing * reach;
			Engine::Vector3 normal;
			float distance = 0.0f;
			if (!FindWall(origin, -facing, GetFollowHeight(), reach, normal, distance) ||
				normal.Dot(facing) < SameWallCosine) {
				return false;
			}
			// 側面に体を付け、もとの面の並びの所から、側面に沿って体が全部隠れる位置を探す（角の向こうへ回った所が見つかる）。
			const float toSide = reach - distance;	// 体の中心から側面までの、進む向きの距離
			Engine::Vector3 end = position + facing * (toSide + m_playerRadius + CoverGap) - oldNormal * frontDistance;
			if (!FindCoveredOnNewFace(end, normal, -oldNormal)) {
				return false;
			}
			outNormal = normal;
			outEnd = end;
			return true;
		}

		bool PlayerCover::FindCoveredOnNewFace(
			Engine::Vector3& position, const Engine::Vector3& normal, const Engine::Vector3& facing)
		{
			// 新しい面が低い（目の少し下に壁が無い）かで、しゃがむかを合わせてから、体の広がりで探す。
			const bool wasLowCover = m_isLowCover;
			const bool wasCrouching = m_controller->IsCrouching();
			Engine::Vector3 hitNormal;
			float hitDistance = 0.0f;
			m_isLowCover = !FindWall(position, -normal, LowCoverCheckHeight, m_playerRadius + FollowRayMargin, hitNormal, hitDistance);
			if (m_isLowCover != wasLowCover) {
				m_controller->SetCrouching(m_isLowCover ? true : m_wasCrouching);
			}
			float front = 0.0f;
			float back = 0.0f;
			GetBodyExtents(normal, facing, front, back);
			// 回り込んだ先も、カバーできる幅のある面だけ（箱の狭い側面へは回らない）。
			if (FindCoveredPosition(position, normal, facing, (std::max)(front, back) * CoverSearchRadiusScale) &&
				IsCoverWideEnough(position, normal)) {
				return true;
			}
			m_isLowCover = wasLowCover;
			m_controller->SetCrouching(wasCrouching);
			return false;
		}

		void PlayerCover::UpdateCornerTurn(float deltaTime)
		{
			// 今の位置→角の外→回った先の道を、一定の速さで進む。
			const float firstLength = (m_cornerPath[1] - m_cornerPath[0]).Length();
			const float secondLength = (m_cornerPath[2] - m_cornerPath[1]).Length();
			m_cornerTravel = (std::min)(m_cornerTravel + m_cornerSpeed * deltaTime, firstLength + secondLength);
			Engine::Vector3 position;
			if (m_cornerTravel <= firstLength) {
				position = firstLength > 0.0f
					? m_cornerPath[0] + (m_cornerPath[1] - m_cornerPath[0]) * (m_cornerTravel / firstLength)
					: m_cornerPath[1];
			}
			else {
				position = secondLength > 0.0f
					? m_cornerPath[1] + (m_cornerPath[2] - m_cornerPath[1]) * ((m_cornerTravel - firstLength) / secondLength)
					: m_cornerPath[2];
			}
			position.y = m_transform->GetPosition().y;
			m_transform->SetPosition(position);
			if (m_cornerTravel >= firstLength + secondLength) {
				m_isTurningCorner = false;
				m_controller->SetCoverMovementLocked(false);
				m_lastValidPosition = position;
			}
		}

		void PlayerCover::CancelCornerTurn() noexcept
		{
			if (m_isTurningCorner && m_controller) {
				m_controller->SetCoverMovementLocked(false);
			}
			m_isTurningCorner = false;
			m_cornerTravel = 0.0f;
			m_cornerPushTimer = 0.0f;
			m_hasCornerHeldInput = false;
		}

		void PlayerCover::Reflect(Engine::Reflection::PropertyVisitor& visitor)
		{
			visitor.SetScope(Engine::Reflection::PropertyScope::Kind);
			float reach = m_reach;
			float pushSeconds = m_pushSeconds;
			float maxAngle = m_maxAngle;
			bool enterChanged = visitor.Float("reach", "壁へ届く距離", reach, { 0.0f, 60.0f, "%.1f" });
			enterChanged |= visitor.Float("pushSeconds", "押し続ける秒数", pushSeconds, { 0.0f, 1.0f, "%.2f" });
			enterChanged |= visitor.Angle("maxAngle", "壁へ向かう向きのずれ", maxAngle, 1.0f, 89.0f);
			if (enterChanged) {
				SetEnterParameters(reach, pushSeconds, maxAngle);
			}
			Engine::Reflection::ReflectFloat(visitor, "sideSpeed", "壁に沿う速さ", m_sideSpeed, { 0.0f, 200.0f, "%.1f" }, [this](float value) { SetSideSpeed(value); });
			// 正で端の手前に止まり、負で端へ寄る。0で、見た目の体が全部壁の陰に入るぎりぎり。
			Engine::Reflection::ReflectFloat(visitor, "edgeMargin", "端で止まる位置の余裕", m_edgeMargin, { -20.0f, 40.0f, "%.1f" }, [this](float value) { SetEdgeMargin(value); });
			// これより狭い面（樽1本など）にはカバーしない。0で幅を見ない。
			Engine::Reflection::ReflectFloat(visitor, "minCoverWidth", "カバーできる面の最小の幅", m_minCoverWidth, { 0.0f, 150.0f, "%.0f" }, [this](float value) { SetMinCoverWidth(value); });
			float leanDistance = m_leanDistance;
			float leanSeconds = m_leanSeconds;
			bool leanChanged = visitor.Float("leanDistance", "端から出す距離", leanDistance, { 0.0f, 80.0f, "%.1f" });
			leanChanged |= visitor.Float("leanSeconds", "出す・戻す秒数", leanSeconds, { 0.02f, 1.0f, "%.2f" });
			if (leanChanged) {
				SetLeanParameters(leanDistance, leanSeconds);
			}
			Engine::Reflection::ReflectFloat(visitor, "cornerSpeed", "角を回り込む速さ", m_cornerSpeed, { 20.0f, 600.0f, "%.0f" }, [this](float value) { SetCornerSpeed(value); });
		}
	} // namespace Component
} // namespace Game
