#include "EnemyCover.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "../../../../Engine/Navigation/NavMesh/NavMesh.h"

namespace Game {
	namespace Component {
		namespace EnemyCover {
			namespace {
				using Kind = Engine::Navigation::NavMeshCoverPoints::Kind;
				constexpr float Infinite = (std::numeric_limits<float>::max)();
				constexpr float DirectionEpsilon = 1.0e-4f;

				float HorizontalDistance(const Engine::Vector3& a, const Engine::Vector3& b) noexcept
				{
					const float dx = a.x - b.x;
					const float dz = a.z - b.z;
					return std::sqrt(dx * dx + dz * dz);
				}

				// 点から線分（水平）までの距離。
				float DistanceToSegment(const Engine::Vector3& point, const Engine::Vector3& a, const Engine::Vector3& b) noexcept
				{
					const float abx = b.x - a.x;
					const float abz = b.z - a.z;
					const float lengthSquared = abx * abx + abz * abz;
					float ratio = 0.0f;
					if (lengthSquared > DirectionEpsilon) {
						ratio = std::clamp(((point.x - a.x) * abx + (point.z - a.z) * abz) / lengthSquared, 0.0f, 1.0f);
					}
					const float dx = point.x - (a.x + abx * ratio);
					const float dz = point.z - (a.z + abz * ratio);
					return std::sqrt(dx * dx + dz * dz);
				}

				Engine::Vector3 Lift(const Engine::Vector3& point, float height) noexcept
				{
					return Engine::Vector3(point.x, point.y + height, point.z);
				}

				// 隠れられて、身を出せば撃てるか。撃てる身を出す所を返す（低い物陰はその場）。
				bool CheckRays(const Engine::Navigation::NavMeshCoverPoints::Point& point, const Engine::Vector3& target,
					const Settings& settings, const LineCheck& isLineClear, Engine::Vector3& outExpose)
				{
					const bool isLow = point.CoverKind == Kind::Low;
					const Engine::Vector3 targetEye = Lift(target, settings.TargetEye);
					const float hideHead = isLow ? settings.LowHideHead : settings.HighHideHead;
					const float hideChest = isLow ? settings.LowHideChest : settings.HighHideChest;
					// 隠れた姿勢の頭と胴が、主人公の目から見えない。
					if (isLineClear(targetEye, Lift(point.Position, hideHead)) || isLineClear(targetEye, Lift(point.Position, hideChest))) {
						return false;
					}
					const Engine::Vector3 targetChest = Lift(target, settings.TargetChest);
					if (isLow) {
						// 立ち上がれば、主人公の胴へ撃てる。
						outExpose = point.Position;
						return isLineClear(Lift(point.Position, settings.ExposeEye), targetChest);
					}
					// 高い物陰：端の外の、撃てる身を出す点（並びの順）。
					for (const Engine::Vector3& peek : point.PeekPoints) {
						if (isLineClear(Lift(peek, settings.ExposeEye), targetChest)) {
							outExpose = peek;
							return true;
						}
					}
					return false;
				}
			}

			Choice Choose(const Input& input, const Settings& settings, const Engine::Navigation::NavMesh* mesh,
				const Engine::Navigation::NavMeshCoverPoints* cover, const LineCheck& isLineClear)
			{
				Choice result;
				if (!mesh || mesh->IsEmpty() || !cover || cover->IsEmpty() || !isLineClear) {
					return result;
				}
				Engine::Navigation::NavMesh::DistanceField field;
				if (!mesh->ComputeDistanceField(input.SelfPosition, settings.MaxTravel, field)) {
					return result;
				}
				// 主人公から見た、先に決めた仲間の物陰の向き（散らすため）。
				struct Candidate {
					float Score = 0.0f;
					int Index = 0;
				};
				std::vector<Candidate> candidates;
				const auto& points = cover->GetPoints();
				for (std::size_t index = 0; index < points.size(); ++index) {
					const auto& point = points[index];
					if (std::find(input.Excluded.begin(), input.Excluded.end(), static_cast<int>(index)) != input.Excluded.end()) {
						continue;
					}
					// 主人公との距離と、障害物が主人公との間にあるか（守る向きの逆が主人公の方を向く）。
					const float range = HorizontalDistance(point.Position, input.TargetPosition);
					if (range < settings.MinRange || range > settings.MaxRange) {
						continue;
					}
					Engine::Vector3 toTarget(input.TargetPosition.x - point.Position.x, 0.0f, input.TargetPosition.z - point.Position.z);
					toTarget /= (std::max)(range, DirectionEpsilon);
					if (-point.Normal.Dot(toTarget) < settings.FacingCos) {
						continue;
					}
					const float travel = mesh->GetFieldDistance(field, point.Position);
					if (travel > settings.MaxTravel) {
						continue;
					}
					// 先に決めた仲間の物陰は譲る（今の自分の物陰と同じなら、その決めた時刻で比べる）。
					float myTime = input.Now;
					if (input.Current.HasValue && input.Current.IntentRole == EnemyTactics::Role::Cover &&
						HorizontalDistance(input.Current.Destination, point.Position) <= settings.ClaimRadius) {
						myTime = input.Current.DecidedTime;
					}
					bool isBlocked = false;
					float penalty = 0.0f;
					for (const EnemyTactics::AllyIntent& ally : input.Allies) {
						if (ally.IntentRole != EnemyTactics::Role::Cover) {
							continue;
						}
						const bool hasPriority = ally.DecidedTime < myTime || (ally.DecidedTime == myTime && ally.SpeakerId < input.SelfId);
						if (hasPriority && HorizontalDistance(ally.Destination, point.Position) <= settings.ClaimRadius) {
							isBlocked = true;
							break;
						}
						// 主人公から見て同じ向きに固まらない。
						Engine::Vector3 toAlly(ally.Destination.x - input.TargetPosition.x, 0.0f, ally.Destination.z - input.TargetPosition.z);
						Engine::Vector3 toPoint(point.Position.x - input.TargetPosition.x, 0.0f, point.Position.z - input.TargetPosition.z);
						const float allyLength = toAlly.Length();
						const float pointLength = toPoint.Length();
						if (allyLength > DirectionEpsilon && pointLength > DirectionEpsilon &&
							toAlly.Dot(toPoint) / (allyLength * pointLength) > settings.SpreadAngleCos) {
							penalty += settings.SpreadPenalty;
						}
					}
					// 仲間の射線（仲間→主人公）の上に立たない。自分の射線（物陰→主人公）の上に仲間がいない。
					for (const Engine::Vector3& ally : input.AllyPositions) {
						if (DistanceToSegment(point.Position, ally, input.TargetPosition) < settings.AllyLineClearance ||
							DistanceToSegment(ally, point.Position, input.TargetPosition) < settings.AllyLineClearance) {
							isBlocked = true;
							break;
						}
					}
					if (isBlocked) {
						continue;
					}
					const float score = travel + std::abs(range - settings.PreferredRange) * 0.5f + penalty;
					candidates.push_back({ score, static_cast<int>(index) });
				}
				// 点数の良い順（同じなら候補点の番号順）に、決めた数だけ光線で確かめる。
				std::stable_sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) {
					return a.Score < b.Score;
				});
				for (const Candidate& candidate : candidates) {
					if (result.RayChecks >= settings.MaxRayChecks) {
						break;
					}
					++result.RayChecks;
					const auto& point = points[static_cast<std::size_t>(candidate.Index)];
					Engine::Vector3 expose;
					if (!CheckRays(point, input.TargetPosition, settings, isLineClear, expose)) {
						continue;
					}
					result.Found = true;
					result.Point = candidate.Index;
					result.Position = point.Position;
					result.ExposePosition = expose;
					result.CoverKind = point.CoverKind;
					result.Score = candidate.Score;
					return result;
				}
				return result;
			}

			bool IsStillGood(const Choice& choice, const Engine::Vector3& targetPosition, const Settings& settings,
				const Engine::Navigation::NavMeshCoverPoints* cover, const LineCheck& isLineClear)
			{
				if (!choice.Found || !cover || choice.Point < 0 ||
					static_cast<std::size_t>(choice.Point) >= cover->GetPoints().size() || !isLineClear) {
					return false;
				}
				const auto& point = cover->GetPoints()[static_cast<std::size_t>(choice.Point)];
				const float range = HorizontalDistance(point.Position, targetPosition);
				if (range < settings.MinRange * 0.75f || range > settings.MaxRange * 1.15f) {
					return false;
				}
				Engine::Vector3 expose;
				return CheckRays(point, targetPosition, settings, isLineClear, expose);
			}
		}
	} // namespace Component
} // namespace Game
