//! @file EnemyMover.cpp
//! @brief EnemyMover（Enemyの体を動かす部品）の実装

#include "EnemyMover.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "../EnemyController.h"
#include "../../../Manager/NavigationManager/NavigationManager.h"
#include "../../../Prefab/PrefabSettings.h"
#include "../../../../Engine/Component/Transform/Transform.h"
#include "../../../../Engine/Editor/Gizmos/Gizmos.h"

namespace Game {
	namespace Component {
		namespace {
			//! これより短い向きは0とみなす。
			constexpr float DirectionEpsilon = 1.0e-6f;
			//! この角度以内まで向き直ったら歩き出す（ラジアン。残りは歩きながら向く）。
			//! @detail 進む向きは行き先へまっすぐなので、巡回路からは外れない。
			//! 狭すぎると、止まって回り切ってから歩き出す「間」が目立つ。
			constexpr float FacingTolerance = 0.35f;	// 約20度
			//! 向きを変える時、頭を体より先に行き先の方へ向ける、体から見た角度の上限。
			constexpr float HeadLeadMaxAngle = Engine::PI * 50.0f / 180.0f;
			//! 向きを変える時、頭を先に向ける先へ寄せる秒数（体より速く着く）。
			constexpr float HeadLeadSmoothSeconds = 0.12f;
			//! 向きがこれより行き先に近ければ、向き終えたとして回る速さを0にする（ラジアン）。
			constexpr float TurnSettleAngle = 1.0e-4f;
			//! その場で向きを変えている途中とみなす、1フレームに回した角度・行き先までの残りの下限（ラジアン。約0.06°）。
			constexpr float InPlaceTurnEpsilon = 1.0e-3f;
			//! 経路の残りの長さがこの秒数のあいだ一定量（StuckMinProgress）も縮まなければ、阻まれたとみなす。
			constexpr float StuckSeconds = 1.5f;
			//! 阻まれていないとみなす、経路の残りの長さの縮み。
			constexpr float StuckMinProgress = 5.0f;
			//! 行き先がこれより動いたら、経路を引き直す。
			constexpr float RepathTargetDistance = 30.0f;
			//! 一定の間隔で引き直す時の間隔（秒）。行き先が動かなくてもこの間隔で引き直す。
			//! @detail 逃げるPlayerが角を曲がっても、回り込む経路へ乗り換える。
			constexpr float CombatRepathSeconds = 0.4f;
			//! 経路の曲がる角へ、これより近ければ着いたとみなして次へ進む（向きが決まらないほど近い点を向かない）。
			constexpr float PathCornerReachDistance = 1.0f;
			//! 歩いている途中の曲がり角で、これより大きく曲がる時は（向き直ってから歩く呼び方なら）止まって向き直る。
			//! @detail それより小さければ、歩きながら向きを変える。
			constexpr float PathCornerStopAngle = Engine::PI * 100.0f / 180.0f;
			//! 経路の曲がり角を、曲がる外側へずらす量（先を見る距離に対する割合）。
			//! @detail ファンネルの角は壁際ぎりぎりなので、そのままでは角の手前から先の点へ向かうと内側の壁へ入る。
			//! 90°の角を先を見る距離で丸めた時に内側へ入る深さ（約0.35倍）だけ外へずらしておく。
			constexpr float CornerClearanceRatio = 0.36f;
			//! 先の点までまっすぐ通れない時に、先を見る距離を縮めて探し直す割合（大きい順）。
			constexpr std::array<float, 4> LookAheadRatios = { 1.0f, 0.7f, 0.45f, 0.25f };
			//! 曲がり角を過ぎたとみなす、角から入って来た向きへ越えた距離。
			constexpr float PathCornerPassDistance = 0.5f;
			//! 仲間の体に触れる距離（体の半径の2倍）。これより近づく一歩は、近づく向きの成分を消す。
			constexpr float AllyContactDistance = Prefab::PlayerRadius * 2.0f;
			//! 経路の終点が行き先から寄せられていた時（行き先が壁際・物の中）に、行き先を最後の点として足すかの境目。
			constexpr float PathGoalSnapEpsilon = 0.5f;

			//! デバッグ表示の目印の半径。
			constexpr float MarkerRadius = 6.0f;
			//! 向かっている目標の色（白）。
			constexpr ImU32 MoveTargetColor = IM_COL32(255, 255, 255, 230);
			//! 今の経路の残りと、このフレームに向かった点の色（橙）。
			constexpr ImU32 PathColor = IM_COL32(255, 170, 60, 230);
			//! 仲間から離れる半径の円の色。
			constexpr ImU32 SeparationColor = IM_COL32(200, 160, 255, 90);

			//----------------------------------------------------------------------------
			//! 水平の向きのヨーを返す。
			//! @param [in] direction 向き
			//! @return ヨー（ラジアン。+Zを0、+Xの側へ正）
			//----------------------------------------------------------------------------
			float YawOf(const Engine::Vector3& direction) noexcept
			{
				return std::atan2(direction.x, direction.z);
			}

			//----------------------------------------------------------------------------
			//! ヨーから、長さ1の水平の向きを返す。
			//! @param [in] yaw ヨー（ラジアン。+Zを0、+Xの側へ正）
			//! @return 長さ1の水平の向き
			//----------------------------------------------------------------------------
			Engine::Vector3 DirectionOf(float yaw) noexcept
			{
				return Engine::Vector3(std::sin(yaw), 0.0f, std::cos(yaw));
			}

			//----------------------------------------------------------------------------
			//! 2点の水平（XZ）の距離を返す。
			//! @param [in] a 1つ目の点
			//! @param [in] b 2つ目の点
			//! @return 高さ（Y）を無視した距離
			//----------------------------------------------------------------------------
			float HorizontalDistance(const Engine::Vector3& a, const Engine::Vector3& b) noexcept
			{
				return Engine::Vector3(a.x - b.x, 0.0f, a.z - b.z).Length();
			}
		}

		//----------------------------------------------------------------------------
		//! 動かす体と、持ち主の値を受け取る。
		//! @detail 受け取ったポインターは持ち主の物で、ここでは所有しない。持ち主はResolveComponentsのたびに渡し直す。
		//----------------------------------------------------------------------------
		void EnemyMover::Bind(
			Engine::Component::Transform* transform,
			const std::vector<EnemyController*>* allies,
			float* headTarget,
			float* headSmoothSeconds) noexcept
		{
			m_transform = transform;
			m_allies = allies;
			m_headTarget = headTarget;
			m_headSmoothSeconds = headSmoothSeconds;
		}

		//----------------------------------------------------------------------------
		//! Updateの始めに呼び、このフレームに回した角度・動いたかを数え直す。
		//----------------------------------------------------------------------------
		void EnemyMover::BeginFrame() noexcept
		{
			m_turnStepThisFrame = 0.0f;
			m_turnRemainingThisFrame = 0.0f;
			m_hasMovedThisFrame = false;
			m_hasTurnedThisFrame = false;
		}

		//----------------------------------------------------------------------------
		//! Updateの終わりに呼び、止まっていたフレームの速さを0に戻して、その場の向き替えの様子を進める。
		//! @detail 向きを変えなかった・歩かなかったフレームは、回る速さ・歩く速さを0に戻す。
		//----------------------------------------------------------------------------
		void EnemyMover::EndFrame() noexcept
		{
			// 向きを変えなかったフレームは、体は止まっている。次に回り始める時は、止まった所から加速する。
			if (!m_hasTurnedThisFrame) {
				m_turnVelocity = 0.0f;
			}
			// 歩かなかったフレーム（立ち止まる・見回す・向き直るのを待つ）は、足も止まっている。次に歩き出す時は、止まった所から加速する。
			if (!m_hasMovedThisFrame) {
				m_moveSpeed = 0.0f;
			}
			UpdateInPlaceTurn();
		}

		//----------------------------------------------------------------------------
		//! 回る速さ・歩く速さ・その場の向き替えを止める。
		//! @detail 止めた時・眠った時・状態をやり直した時に使う。
		//----------------------------------------------------------------------------
		void EnemyMover::Stop() noexcept
		{
			m_turnVelocity = 0.0f;
			m_moveSpeed = 0.0f;
			m_inPlaceTurn = InPlaceTurn{};
		}

		//----------------------------------------------------------------------------
		//! targetへ、経路を引いてその上を水平に進む。
		//! @detail 経路が引けなければ、その場でBlockedを返す。
		//! 経路は、行き先が大きく動いた時に引き直す。一定の間隔で引き直す呼び方なら、行き先が動かなくても引き直す
		//! （逃げる相手が角を曲がっても、回り込む経路へ乗り換える）。着いた・阻まれた時は経路を捨てる。
		//----------------------------------------------------------------------------
		EnemyMover::MoveResult EnemyMover::MoveTowards(
			const Engine::Vector3& target,
			float speed,
			float arriveDistance,
			bool requireFacing,
			bool checkProgress,
			bool repathPeriodically,
			float deltaTime)
		{
			m_moveTarget = target;
			const Engine::Vector3 position = m_transform->GetPosition();
			const float distance = HorizontalDistance(position, target);
			if (!std::isfinite(distance) || distance <= (std::max)(arriveDistance, DirectionEpsilon)) {
				ClearPath();
				return MoveResult::Arrived;
			}

			// 経路を引く。初めて向かう時・行き先が大きく動いた時・一定の間隔で引き直す時（戦闘態勢で追う時）に一定時間たった時。
			bool needsPlan = !m_hasPathPlan || HorizontalDistance(target, m_pathGoal) > RepathTargetDistance;
			if (repathPeriodically) {
				m_repathTimer -= deltaTime;
				needsPlan = needsPlan || m_repathTimer <= 0.0f;
			}
			if (needsPlan) {
				// 行き先が変わったなら、阻まれたかの判定も数え直す（同じ行き先へ引き直しただけなら続ける）。
				if (!m_hasPathPlan || HorizontalDistance(target, m_pathGoal) > RepathTargetDistance) {
					ResetProgress();
				}
				PlanPath(target);
			}
			if (!m_isPathFound) {
				// 行けない所（床の無い所・囲まれた所）。その場で阻まれたことにして、次の行動へ移らせる。
				ClearPath();
				return MoveResult::Blocked;
			}

			// 経路の最後の点は、今の行き先に置き換えてたどる（経路を引いた後に行き先が少し動いても、最後の区間は今の行き先へ向かう）。
			const auto pointAt = [&](std::size_t index) {
				return index + 1 >= m_path.size() ? target : m_path[index];
			};
			const Game::Manager::NavigationManager& navigation = Game::Manager::NavigationManager::Instance();
			const bool hasMesh = navigation.HasMesh();
			// 着いた・過ぎた曲がり角と、先を見る距離の内側まで来ていて次の点までまっすぐ通れる曲がり角は飛ばす（角を丸く回る）。
			// 過ぎたかは、角へ入って来た向きに角を越えたかで見る（体の向きに沿って歩くので、角の点そのものは通らない事がある）。
			while (m_pathIndex + 1 < m_path.size()) {
				const Engine::Vector3& corner = m_path[m_pathIndex];
				const float cornerDistance = HorizontalDistance(position, corner);
				const bool isReached = cornerDistance <= PathCornerReachDistance;
				Engine::Vector3 incoming = corner - (m_pathIndex == 0 ? m_pathStart : m_path[m_pathIndex - 1]);
				incoming.y = 0.0f;
				const float incomingLength = incoming.Length();
				Engine::Vector3 fromCorner = position - corner;
				fromCorner.y = 0.0f;
				const bool isPassed = incomingLength > DirectionEpsilon &&
					fromCorner.Dot(incoming / incomingLength) > PathCornerPassDistance;
				const bool canCut = hasMesh && cornerDistance <= m_tuning.PathLookAhead &&
					navigation.GetMesh().IsStraightWalkable(position, pointAt(m_pathIndex + 1));
				if (!isReached && !isPassed && !canCut) {
					break;
				}
				++m_pathIndex;
			}

			// 向かう点：経路を先を見る距離だけたどった点。そこまでまっすぐ通れなければ（丸めると壁際の通れない所へ入る）、曲がり角そのもの。
			bool isAimingCorner = false;
			const Engine::Vector3 aim = ComputeSteeringPoint(position, target, isAimingCorner);
			m_steerPoint = aim;
			Engine::Vector3 toAim = aim - position;
			toAim.y = 0.0f;
			const float aimDistance = toAim.Length();
			const Engine::Vector3 direction = aimDistance > DirectionEpsilon ? toAim / aimDistance : Engine::Vector3::Zero;

			const bool isFacing = TurnTowards(toAim, deltaTime);
			// 歩き出す前は向き直るのを待つ。歩いている途中は、大きく曲がる角でだけ止まって向き直る。
			const bool mustFace = requireFacing &&
				(!m_isWalkingPath || std::abs(m_turnRemainingThisFrame) > PathCornerStopAngle);
			if (mustFace && !isFacing) {
				m_moveSpeed = 0.0f;
				return MoveResult::Moving;
			}

			// 体の向き（このフレームに回した後）。歩く向きは体の向きにする（体の回る速さの上限で、曲がり角は丸くなる。体の向きと進む向きもずれない）。
			const Engine::Vector3 forward = DirectionOf(GetYaw());
			// 速さ：行き先（着いたとみなす所）までの経路の残りが、減速を始める距離より短ければ、ちょうど止まれる速さまで落とす
			// （残りに対して一定の減速。行き過ぎない）。体が向かう点からそれている間は、それている分だけ遅くする（急な角では減速して回る）。
			// 動き出しと速さが変わる時は、加速度の上限で近づける。
			const float remaining = (std::max)(0.0f, GetRemainingPathLength(position, target) - arriveDistance);
			float wantedSpeed = speed;
			if (m_tuning.ArriveSlowDistance > 0.0f && remaining < m_tuning.ArriveSlowDistance) {
				wantedSpeed = speed * std::sqrt(remaining / m_tuning.ArriveSlowDistance);
			}
			wantedSpeed *= (std::max)(0.0f, forward.Dot(direction));
			if (m_tuning.MoveAcceleration > 0.0f) {
				const float maxChange = m_tuning.MoveAcceleration * deltaTime;
				m_moveSpeed += std::clamp(wantedSpeed - m_moveSpeed, -maxChange, maxChange);
			}
			else {
				m_moveSpeed = wantedSpeed;
			}
			m_moveSpeed = std::clamp(m_moveSpeed, 0.0f, (std::max)(speed, 0.0f));
			float step = m_moveSpeed * deltaTime;
			m_isWalkingPath = true;

			const bool isLastLeg = m_pathIndex + 1 >= m_path.size();
			if (isLastLeg && remaining <= step) {
				// 行き過ぎないよう、着いたとみなす距離までぴったり進める。
				Engine::Vector3 toTarget = target - position;
				toTarget.y = 0.0f;
				const float length = toTarget.Length();
				Engine::Vector3 arrived = position;
				if (length > DirectionEpsilon) {
					arrived += toTarget / length * (length - arriveDistance);
				}
				// 着く所に仲間が立っていれば、体が触れる手前で止まる（そこで着いたことにする）。
				arrived = KeepAllyGap(position, arrived);
				m_transform->SetPosition(arrived);
				m_hasMovedThisFrame = true;
				m_moveSpeed = 0.0f;
				ClearPath();
				return MoveResult::Arrived;
			}
			// 体の向きへ進む。その一歩が通れない所へ入る時だけ（丸く回ると内側の壁際へ寄る時）、向かう点の方へまっすぐ進む。
			Engine::Vector3 moveDirection = forward;
			if (hasMesh && step > 0.0f) {
				const Engine::Navigation::NavMesh& mesh = navigation.GetMesh();
				if (mesh.IsStraightWalkable(position, position) && !mesh.IsStraightWalkable(position, position + forward * step)) {
					moveDirection = direction;
				}
			}
			if (isAimingCorner && step >= aimDistance && moveDirection.Dot(direction) > 0.999f) {
				// 曲がり角そのものへまっすぐ向かっている時は、角を越えない（越えると、次のフレームに引き返してしまう）。
				step = aimDistance;
				++m_pathIndex;
			}
			Engine::Vector3 current = position + moveDirection * step;
			// 仲間との間隔：近くの仲間から離れる向きへ押す。押した先が通れない所なら、その分は捨てる。
			const Engine::Vector3 separation = ComputeSeparation(position) * deltaTime;
			if (separation.LengthSquared() > 0.0f) {
				const Engine::Vector3 separated = current + separation;
				if (!hasMesh || navigation.GetMesh().IsWalkable(separated) || !navigation.GetMesh().IsWalkable(current)) {
					current = separated;
				}
			}
			current = KeepAllyGap(position, current);
			m_hasMovedThisFrame = HorizontalDistance(current, position) > 0.0f;
			m_transform->SetPosition(current);

			if (!checkProgress) {
				return MoveResult::Moving;
			}
			// 経路の残りの長さが、しばらく縮まらなければ阻まれている（押し戻されて進めない・押し合っている）。
			// 押し戻しは次のColliderManagerで起きるので、前のフレームまでの押し戻しの結果がここで効く。
			const float remainingAfter = GetRemainingPathLength(current, target);
			if (!m_hasBestDistance || remainingAfter < m_bestDistance - StuckMinProgress) {
				m_bestDistance = remainingAfter;
				m_stuckTimer = 0.0f;
				m_hasBestDistance = true;
				return MoveResult::Moving;
			}
			m_stuckTimer += deltaTime;
			if (m_stuckTimer >= StuckSeconds) {
				ClearPath();
				return MoveResult::Blocked;
			}
			return MoveResult::Moving;
		}

		//----------------------------------------------------------------------------
		//! 阻まれたかの判定（経路の残りの最短）を数え直す。
		//----------------------------------------------------------------------------
		void EnemyMover::ResetProgress() noexcept
		{
			m_hasBestDistance = false;
			m_bestDistance = 0.0f;
			m_stuckTimer = 0.0f;
		}

		//----------------------------------------------------------------------------
		//! 今の経路を捨てる（次のMoveTowardsで引き直す）。
		//! @detail 状態が変わった時・行き先へ向かい終えた時に呼ぶ。
		//----------------------------------------------------------------------------
		void EnemyMover::ClearPath() noexcept
		{
			m_path.clear();
			m_pathIndex = 0;
			m_hasPathPlan = false;
			m_isPathFound = false;
			m_isWalkingPath = false;
			m_repathTimer = 0.0f;
		}

		//----------------------------------------------------------------------------
		//! targetまでの経路を引く。
		//! @detail 引けたら曲がり角を外側へずらし、終点が行き先から寄せられていれば、行き先を最後の点として足す。
		//! 引けなかった時も「引いた」と覚え、行き先が動くまで引き直さない。
		//----------------------------------------------------------------------------
		bool EnemyMover::PlanPath(const Engine::Vector3& target)
		{
			m_hasPathPlan = true;
			m_pathGoal = target;
			m_pathStart = m_transform->GetPosition();
			m_pathIndex = 0;
			m_repathTimer = CombatRepathSeconds;
			++m_pathPlanCount;
			const Game::Manager::NavigationManager& navigation = Game::Manager::NavigationManager::Instance();
			if (!navigation.HasMesh()) {
				// メッシュが無い（組み立てていないSceneなど）時は、まっすぐ向かって押し戻しに任せる。
				m_path.assign(1, target);
				m_isPathFound = true;
				return true;
			}
			m_isPathFound = navigation.FindPath(m_transform->GetPosition(), target, m_path);
			if (m_isPathFound) {
				WidenPathCorners(m_transform->GetPosition());
			}
			if (m_isPathFound && HorizontalDistance(m_path.back(), target) > PathGoalSnapEpsilon) {
				// 行き先が通れない所（壁際・物の中）にあり、終点が手前へ寄せられた。寄せた点まで経路で行き、
				// 最後は行き先へまっすぐ向かう（着けなければ、押し戻されて阻まれる）。
				m_path.push_back(target);
			}
			return m_isPathFound;
		}

		//----------------------------------------------------------------------------
		//! 経路の曲がり角を、曲がる外側へ少しずらす。
		//! @detail 角を丸く回る余地を作る。ずらした所と前後の区間が通れる時だけずらす。
		//! メッシュが無い・経路が2点より短い・先を見る距離が0の時は何もしない。
		//----------------------------------------------------------------------------
		void EnemyMover::WidenPathCorners(const Engine::Vector3& start)
		{
			const Game::Manager::NavigationManager& navigation = Game::Manager::NavigationManager::Instance();
			if (!navigation.HasMesh() || m_path.size() < 2 || !(m_tuning.PathLookAhead > 0.0f)) {
				return;
			}
			const Engine::Navigation::NavMesh& mesh = navigation.GetMesh();
			const float clearance = m_tuning.PathLookAhead * CornerClearanceRatio;
			const auto flatDirection = [](const Engine::Vector3& from, const Engine::Vector3& to) {
				Engine::Vector3 direction = to - from;
				direction.y = 0.0f;
				const float length = direction.Length();
				return length > DirectionEpsilon ? direction / length : Engine::Vector3::Zero;
			};
			// 最後の点（行き先）は動かさない。曲がり角ごとに、入る向きと出る向きの差（曲がる外側）へずらし、
			// ずらした点と前後の区間が通れる時だけ採る（通れなければ半分だけずらす。それも駄目ならそのまま）。
			Engine::Vector3 previous = start;
			for (std::size_t index = 0; index + 1 < m_path.size(); ++index) {
				const Engine::Vector3 corner = m_path[index];
				const Engine::Vector3& next = m_path[index + 1];
				Engine::Vector3 outward = flatDirection(previous, corner) - flatDirection(corner, next);
				const float length = outward.Length();
				if (length > 1.0e-3f) {
					outward /= length;
					for (const float scale : { 1.0f, 0.5f }) {
						const Engine::Vector3 moved = corner + outward * (clearance * scale);
						if (mesh.IsWalkable(moved) && mesh.IsStraightWalkable(previous, moved) && mesh.IsStraightWalkable(moved, next)) {
							m_path[index] = moved;
							break;
						}
					}
				}
				previous = m_path[index];
			}
		}

		//----------------------------------------------------------------------------
		//! 向かう点（経路を先を見る距離だけたどった点）を返す。
		//! @detail そこまでまっすぐ通れなければ、次の曲がり角そのものを返し、outIsCornerをtrueにする。
		//----------------------------------------------------------------------------
		Engine::Vector3 EnemyMover::ComputeSteeringPoint(
			const Engine::Vector3& position, const Engine::Vector3& target, bool& outIsCorner) const
		{
			outIsCorner = false;
			const auto pointAt = [&](std::size_t index) {
				return index + 1 >= m_path.size() ? target : m_path[index];
			};
			if (m_path.empty()) {
				return target;
			}
			if (!(m_tuning.PathLookAhead > 0.0f)) {
				// 先を見ない時は、曲がり角そのもの（最後の区間なら行き先）へ向かう。
				outIsCorner = m_pathIndex + 1 < m_path.size();
				return pointAt(m_pathIndex);
			}
			// 自分の位置から経路をdistanceだけたどった点。
			const auto pointAlong = [&](float distance) {
				float left = distance;
				Engine::Vector3 previous = position;
				Engine::Vector3 point = pointAt(m_pathIndex);
				for (std::size_t index = m_pathIndex; index < m_path.size(); ++index) {
					point = pointAt(index);
					const float length = HorizontalDistance(previous, point);
					if (length >= left) {
						Engine::Vector3 toPoint = point - previous;
						toPoint.y = 0.0f;
						return length > DirectionEpsilon ? previous + toPoint / length * left : point;
					}
					left -= length;
					previous = point;
				}
				return point;
			};
			// 次の曲がり角より手前の点（1本目の区間の上）なら、そのまま向かう。曲がり角の先の点なら、そこまでまっすぐ通れる時だけ向かう。
			// 通れなければ、先を見る距離を段階的に縮めて探し（角に近づくほど、狙う点が角へ寄って来る）、どれも駄目なら曲がり角そのもの。
			const Engine::Vector3 corner = pointAt(m_pathIndex);
			const bool isLastLeg = m_pathIndex + 1 >= m_path.size();
			const float cornerDistance = HorizontalDistance(position, corner);
			const Game::Manager::NavigationManager& navigation = Game::Manager::NavigationManager::Instance();
			for (const float ratio : LookAheadRatios) {
				const float distance = m_tuning.PathLookAhead * ratio;
				const Engine::Vector3 point = pointAlong(distance);
				if (isLastLeg || cornerDistance >= distance || !navigation.HasMesh() ||
					navigation.GetMesh().IsStraightWalkable(position, point)) {
					return point;
				}
			}
			outIsCorner = true;
			return corner;
		}

		//----------------------------------------------------------------------------
		//! 近くの仲間から離れる向きの速さを返す。
		//! @detail 仲間から離れる半径・速さの上限のどちらかが0なら、離れない（0を返す）。
		//----------------------------------------------------------------------------
		Engine::Vector3 EnemyMover::ComputeSeparation(const Engine::Vector3& position) const noexcept
		{
			if (!m_allies || !(m_tuning.SeparationRadius > 0.0f) || !(m_tuning.SeparationStrength > 0.0f)) {
				return Engine::Vector3::Zero;
			}
			// 半径の内側の仲間から離れる向きを、近いほど強く足す（眠っている・止められている仲間も、体があるので避ける）。
			Engine::Vector3 push = Engine::Vector3::Zero;
			for (const EnemyController* ally : *m_allies) {
				if (!ally) {
					continue;
				}
				Engine::Vector3 away = position - ally->GetPosition();
				away.y = 0.0f;
				const float distance = away.Length();
				if (distance >= m_tuning.SeparationRadius) {
					continue;
				}
				// ちょうど同じ位置なら、自分の右へ離れる。
				away = distance > DirectionEpsilon ? away / distance : DirectionOf(GetYaw() + Engine::PI * 0.5f);
				push += away * (1.0f - distance / m_tuning.SeparationRadius);
			}
			const float length = push.Length();
			if (length > 1.0f) {
				push /= length;
			}
			return push * m_tuning.SeparationStrength;
		}

		//----------------------------------------------------------------------------
		//! positionからnextへの一歩のうち、体が触れる距離より近くなる仲間へ近づく向きの成分を消した、次の位置を返す。
		//! @detail 仲間から離れる半径・速さの上限のどちらかが0なら、何もせずnextを返す。
		//----------------------------------------------------------------------------
		Engine::Vector3 EnemyMover::KeepAllyGap(const Engine::Vector3& position, const Engine::Vector3& next) const noexcept
		{
			if (!m_allies || !(m_tuning.SeparationRadius > 0.0f) || !(m_tuning.SeparationStrength > 0.0f)) {
				return next;
			}
			// 体が触れる距離より近くなる仲間へは、近づく向きの成分を消す（横へは滑れるので、すれ違える）。
			// Enemyどうしには当たり判定が無いので、ここで重ならないようにする。
			Engine::Vector3 move = next - position;
			move.y = 0.0f;
			for (const EnemyController* ally : *m_allies) {
				if (!ally) {
					continue;
				}
				const Engine::Vector3 allyPosition = ally->GetPosition();
				if (HorizontalDistance(position + move, allyPosition) >= AllyContactDistance) {
					continue;
				}
				Engine::Vector3 away = position - allyPosition;
				away.y = 0.0f;
				const float distance = away.Length();
				if (distance <= DirectionEpsilon) {
					continue;
				}
				away /= distance;
				const float approach = -move.Dot(away);
				if (approach > 0.0f) {
					move += away * approach;
				}
			}
			return Engine::Vector3(position.x + move.x, next.y, position.z + move.z);
		}

		//----------------------------------------------------------------------------
		//! positionから、今の経路の残りをたどった長さを返す（最後の点はtargetに置き換える）。
		//----------------------------------------------------------------------------
		float EnemyMover::GetRemainingPathLength(const Engine::Vector3& position, const Engine::Vector3& target) const noexcept
		{
			if (m_path.empty()) {
				return HorizontalDistance(position, target);
			}
			float length = 0.0f;
			Engine::Vector3 previous = position;
			for (std::size_t index = m_pathIndex; index < m_path.size(); ++index) {
				const Engine::Vector3& point = index + 1 >= m_path.size() ? target : m_path[index];
				length += HorizontalDistance(previous, point);
				previous = point;
			}
			return length;
		}

		//----------------------------------------------------------------------------
		//! 水平方向directionへ、加速・減速しながら向きを変える（行き過ぎない）。
		//! @detail 頭は体より先に行き先の方を向く（持ち主の、頭を向ける先と寄せる秒数を書く）。
		//----------------------------------------------------------------------------
		bool EnemyMover::TurnTowards(const Engine::Vector3& direction, float deltaTime) noexcept
		{
			Engine::Vector3 flat(direction.x, 0.0f, direction.z);
			if (flat.LengthSquared() <= DirectionEpsilon) {
				return true;
			}

			const float targetYaw = YawOf(flat);
			const float currentYaw = GetYaw();
			const float yawDelta = DirectX::XMScalarModAngle(targetYaw - currentYaw);
			m_hasTurnedThisFrame = true;

			float turnStep = 0.0f;
			if (!(m_tuning.TurnSmoothSeconds > 0.0f)) {
				// 緩急なし。上限の速さのまま回る。
				const float maxStep = m_tuning.TurnSpeed * deltaTime;
				turnStep = std::clamp(yawDelta, -maxStep, maxStep);
				m_turnVelocity = turnStep / deltaTime;
			}
			else {
				// 止まった所から加速し、上限の速さで回り、行き先の手前で減速して止まる（台形の速さ）。
				// 減速は、今の残りからちょうど止まれる速さ sqrt(2 × 加速度 × 残り) を超えないようにする。
				const float acceleration = m_tuning.TurnSpeed / m_tuning.TurnSmoothSeconds;
				const float remaining = std::abs(yawDelta);
				const float direction = yawDelta < 0.0f ? -1.0f : 1.0f;
				const float wantedSpeed = (std::min)(m_tuning.TurnSpeed, std::sqrt(2.0f * acceleration * remaining));
				const float wantedVelocity = direction * wantedSpeed;
				const bool isSameDirection = m_turnVelocity * direction > 0.0f;
				if (isSameDirection && std::abs(m_turnVelocity) > wantedSpeed) {
					// 速すぎる。止まれる速さまで落とす。
					m_turnVelocity = wantedVelocity;
				}
				else {
					const float maxChange = acceleration * deltaTime;
					m_turnVelocity += std::clamp(wantedVelocity - m_turnVelocity, -maxChange, maxChange);
				}
				turnStep = m_turnVelocity * deltaTime;
				// 行き過ぎない。着いたら止める。
				if (turnStep * direction >= remaining) {
					turnStep = yawDelta;
					m_turnVelocity = 0.0f;
				}
			}
			const float remainingAfter = yawDelta - turnStep;
			if (std::abs(remainingAfter) <= TurnSettleAngle) {
				m_turnVelocity = 0.0f;
			}
			m_turnStepThisFrame += turnStep;
			m_turnRemainingThisFrame = remainingAfter;
			if (turnStep != 0.0f) {
				m_transform->SetRotation(Engine::Quaternion::CreateFromYawPitchRoll(
					DirectX::XMScalarModAngle(currentYaw + turnStep), 0.0f, 0.0f));
			}

			// 頭は体より先に、行き先の方を向く（体が追い付くと残りが0になり、頭も正面へ戻る）。
			if (m_headTarget && m_headSmoothSeconds) {
				*m_headTarget = std::clamp(remainingAfter, -HeadLeadMaxAngle, HeadLeadMaxAngle);
				*m_headSmoothSeconds = HeadLeadSmoothSeconds;
			}
			return std::abs(remainingAfter) <= FacingTolerance;
		}

		//----------------------------------------------------------------------------
		//! すぐその向きにする（回る速さ・その場の向き替えも止める）。
		//----------------------------------------------------------------------------
		void EnemyMover::FaceImmediately(const Engine::Vector3& direction) noexcept
		{
			const Engine::Vector3 flat(direction.x, 0.0f, direction.z);
			if (flat.LengthSquared() <= DirectionEpsilon) {
				return;
			}
			m_transform->SetRotation(
				Engine::Quaternion::CreateFromYawPitchRoll(YawOf(flat), 0.0f, 0.0f));
			m_turnVelocity = 0.0f;
			m_inPlaceTurn = InPlaceTurn{};
		}

		//----------------------------------------------------------------------------
		//! このフレームに、歩かずに体を回したかから、その場の向き替えの様子（m_inPlaceTurn）を進める。
		//! @detail EndFrameが呼ぶ。
		//----------------------------------------------------------------------------
		void EnemyMover::UpdateInPlaceTurn() noexcept
		{
			// 歩かずに体を回したフレームだけが、その場の向き替え。行き先を向いていて回らなかった・歩いた（向きを変えながら歩き出した）フレームで終わる。
			// 向き終えた後も、向きの計算の誤差で、ごくわずかに回し続けるフレームがある。それは回っていない扱いにする
			// （そうしないと、向き終えた後も向き替えが続き、次の向き替えまで1回として数えてしまう）。
			const bool isTurningInPlace = m_hasTurnedThisFrame && !m_hasMovedThisFrame &&
				(std::abs(m_turnStepThisFrame) > InPlaceTurnEpsilon || std::abs(m_turnRemainingThisFrame) > InPlaceTurnEpsilon);
			if (!isTurningInPlace) {
				m_inPlaceTurn = InPlaceTurn{};
				return;
			}
			// 回り始めと、行き先が反対の側へ移って回る向きが変わった時は、そこから数え直す。
			const float total = m_inPlaceTurn.TurnedAngle + m_turnStepThisFrame + m_turnRemainingThisFrame;
			const bool isReversed = m_inPlaceTurn.IsTurning && total * m_inPlaceTurn.TotalAngle < 0.0f;
			if (!m_inPlaceTurn.IsTurning || isReversed) {
				m_inPlaceTurn.IsTurning = true;
				m_inPlaceTurn.TurnedAngle = 0.0f;
			}
			m_inPlaceTurn.TurnedAngle += m_turnStepThisFrame;
			m_inPlaceTurn.TotalAngle = m_inPlaceTurn.TurnedAngle + m_turnRemainingThisFrame;
		}

		//----------------------------------------------------------------------------
		//! 体の向き（ヨー）を返す。
		//! @detail Transformの回転で+Zを向けた向きを水平にして測る。
		//----------------------------------------------------------------------------
		float EnemyMover::GetYaw() const noexcept
		{
			if (!m_transform) {
				return 0.0f;
			}
			Engine::Vector3 forward = Engine::Vector3::Transform(
				Engine::Vector3::UnitZ, m_transform->GetRotation());
			forward.y = 0.0f;
			return forward.LengthSquared() > DirectionEpsilon ? YawOf(forward) : 0.0f;
		}

		//----------------------------------------------------------------------------
		//! 今の経路・このフレームに向かった点・仲間から離れる半径・向かっている目標を、ギズモとして床の上に描く。
		//! @detail 今の経路の残りとこのフレームに向かった点は橙、向かっている目標は白で描く。
		//----------------------------------------------------------------------------
		void EnemyMover::DrawGizmos() const
		{
			// 向かっている目標（白）を床の上に丸で示し、今の経路の残り（橙）を線で結ぶ。
			if (!m_transform) {
				return;
			}
			const Engine::Vector3 lift(0.0f, 2.0f, 0.0f);
			if (m_hasPathPlan && m_isPathFound) {
				Engine::Vector3 previous = m_transform->GetPosition();
				for (std::size_t index = m_pathIndex; index < m_path.size(); ++index) {
					const Engine::Vector3& point = index + 1 >= m_path.size() ? m_moveTarget : m_path[index];
					Engine::Editor::Gizmos::Line(previous + lift, point + lift, PathColor);
					previous = point;
				}
				// 経路の先の、このフレームに向かった点（角を丸く回る時は、角より先の点になる）。
				Engine::Editor::Gizmos::Marker(m_steerPoint + lift, PathColor, MarkerRadius * 0.6f);
			}
			// 仲間から離れる半径（仲間が入ると押し合う）。
			if (m_tuning.SeparationRadius > 0.0f && m_tuning.SeparationStrength > 0.0f) {
				Engine::Editor::Gizmos::CircleXZ(m_transform->GetPosition() + lift, m_tuning.SeparationRadius, SeparationColor, 24);
			}
			Engine::Editor::Gizmos::Marker(m_moveTarget + lift, MoveTargetColor, MarkerRadius);
		}
	} // namespace Component
} // namespace Game
