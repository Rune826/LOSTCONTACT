//! @file EnemyTactics.cpp
//! @brief EnemyTactics（見えていないEnemyの役と行き先の計算）の実装

#include "EnemyTactics.h"

#include <cmath>
#include <limits>

#include "../../../../Engine/Navigation/NavMesh/NavMesh.h"
#include "../../../../Engine/Navigation/NavMeshRegions/NavMeshRegions.h"

namespace Game {
	namespace Component {
		namespace EnemyTactics {
			namespace {
				//! 届かない（距離を求められなかった）印の値。
				constexpr float Infinite = (std::numeric_limits<float>::max)();
				//! これより短い向き・速さは0とみなす。
				constexpr float DirectionEpsilon = 1.0e-4f;
				//! 開けた所で回り込む点を探す向きの数（45度ごと）。
				constexpr int FlankDirectionCount = 8;
				//! 出口の中で、部屋の奥を向く点の距離。
				constexpr float FaceDistance = 100.0f;

				//----------------------------------------------------------------------------
				//! 2点の水平（XZ）の距離を返す。
				//! @param [in] a 1つ目の点
				//! @param [in] b 2つ目の点
				//! @return 高さ（Y）を無視した距離
				//----------------------------------------------------------------------------
				float HorizontalDistance(const Engine::Vector3& a, const Engine::Vector3& b) noexcept
				{
					const float dx = a.x - b.x;
					const float dz = a.z - b.z;
					return std::sqrt(dx * dx + dz * dz);
				}

				//----------------------------------------------------------------------------
				//! fromからtoへの水平の向きを返す。
				//! @param [in] from 始まりの点
				//! @param [in] to   終わりの点
				//! @return 長さ1の水平の向き。2点がほぼ重なる時は0
				//----------------------------------------------------------------------------
				Engine::Vector3 HorizontalDirection(const Engine::Vector3& from, const Engine::Vector3& to) noexcept
				{
					Engine::Vector3 direction(to.x - from.x, 0.0f, to.z - from.z);
					const float length = direction.Length();
					return length > DirectionEpsilon ? direction / length : Engine::Vector3::Zero;
				}

				//----------------------------------------------------------------------------
				//! 自分から推定の中心へ向かう時に、中心のある長方形へ入る向きを返す（経路が曲がっても、最後に進む向き）。
				//! @detail 中心が長方形の外・自分と同じ長方形・届かない所なら、自分から中心へのまっすぐの向きを返す。
				//! @param [in] mesh   ナビゲーションメッシュ
				//! @param [in] field  自分の位置から求めた距離の場
				//! @param [in] self   自分の位置
				//! @param [in] center 推定の中心
				//! @return 長さ1の水平の向き（求められなければ0）
				//----------------------------------------------------------------------------
				Engine::Vector3 ApproachDirection(const Engine::Navigation::NavMesh& mesh,
					const Engine::Navigation::NavMesh::DistanceField& field, const Engine::Vector3& self, const Engine::Vector3& center)
				{
					const int polygon = mesh.FindPolygon(center);
					if (polygon < 0 || polygon == field.StartPolygon ||
						field.Cost[static_cast<std::size_t>(polygon)] == Infinite) {
						return HorizontalDirection(self, center);
					}
					const Engine::Vector2 entry = field.Entry[static_cast<std::size_t>(polygon)];
					const Engine::Vector3 direction = HorizontalDirection(Engine::Vector3(entry.x, center.y, entry.y), center);
					return direction.LengthSquared() > 0.0f ? direction : HorizontalDirection(self, center);
				}

				//----------------------------------------------------------------------------
				//! 仲間の宣言が、自分より先に決めた物かを調べる（同じ時刻なら番号の小さい方が先）。
				//! @param [in] ally   仲間の宣言
				//! @param [in] myTime 自分がその候補を決めた時刻
				//! @param [in] selfId 自分の、声で名乗る番号
				//! @retval true  仲間の方が先（自分が譲る）
				//! @retval false 自分の方が先
				//----------------------------------------------------------------------------
				bool HasPriority(const AllyIntent& ally, float myTime, std::uint32_t selfId) noexcept
				{
					return ally.DecidedTime < myTime || (ally.DecidedTime == myTime && ally.SpeakerId < selfId);
				}

				//----------------------------------------------------------------------------
				//! 候補を自分が決めた時刻を返す。
				//! @detail 今の自分の宣言と同じ候補なら、その決めた時刻（揺れ止め：一度決めた物は後から来た仲間に譲らない）。
				//! @param [in] input    材料
				//! @param [in] settings 調整値（同じ候補とみなす距離を使う）
				//! @param [in] role     候補の役
				//! @param [in] point    候補の行き先
				//! @return 今の宣言と同じ候補なら、その決めた時刻。違えば今の時刻
				//----------------------------------------------------------------------------
				float DecidedTimeFor(const Input& input, const Settings& settings, Role role, const Engine::Vector3& point) noexcept
				{
					if (input.Current.HasValue && input.Current.IntentRole == role &&
						HorizontalDistance(input.Current.Destination, point) <= settings.ClaimRadius) {
						return input.Current.DecidedTime;
					}
					return input.Now;
				}
			}

			//----------------------------------------------------------------------------
			//! 役と行き先を決める。
			//! @detail 上から順に、出口を押さえる → 回り込む → 推定の中心へまっすぐ向かう（Chase）、の最初に当てはまる物にする。
			//! メッシュが無い・空の時と、自分の位置から距離を求められない時は、推定の中心へ向かう。
			//----------------------------------------------------------------------------
			Decision Decide(const Input& input, const Settings& settings,
				const Engine::Navigation::NavMesh* mesh, const Engine::Navigation::NavMeshRegions* regions)
			{
				Decision chase;
				chase.DecidedRole = Role::Chase;
				chase.Destination = input.TargetCenter;
				chase.FacePoint = input.TargetCenter;
				chase.EntryDirection = HorizontalDirection(input.SelfPosition, input.TargetCenter);
				if (!mesh || mesh->IsEmpty()) {
					return chase;
				}
				Engine::Navigation::NavMesh::DistanceField selfField;
				if (!mesh->ComputeDistanceField(input.SelfPosition, settings.SearchMaxDistance, selfField)) {
					return chase;
				}
				chase.EntryDirection = ApproachDirection(*mesh, selfField, input.SelfPosition, input.TargetCenter);
				const float selfSpeed = settings.SelfSpeed > DirectionEpsilon ? settings.SelfSpeed : DirectionEpsilon;
				const float targetSpeed = settings.AssumedTargetSpeed > DirectionEpsilon ? settings.AssumedTargetSpeed : DirectionEpsilon;
				const int targetRoom = regions ? regions->FindRoom(input.TargetCenter) : -1;

				// 1. 出口を押さえる：Playerの居そうな部屋の出入口のうち、Playerより決めた秒数以上先に着ける物。
				//    いちばん余裕のある物（同じなら番号の小さい物）。自分より先に決めた仲間が押さえている出口は譲る。
				if (settings.UseHoldExit && targetRoom >= 0) {
					Engine::Navigation::NavMesh::DistanceField targetField;
					if (mesh->ComputeDistanceField(input.TargetCenter, settings.SearchMaxDistance, targetField)) {
						const auto& room = regions->GetRooms()[static_cast<std::size_t>(targetRoom)];
						float bestSlack = -Infinite;
						Decision best;
						for (const int doorwayIndex : room.Doorways) {
							const auto& doorway = regions->GetDoorways()[static_cast<std::size_t>(doorwayIndex)];
							// 部屋から出る向き。
							const Engine::Vector3 outward = doorway.RoomNegative == targetRoom ? doorway.Normal : -doorway.Normal;
							Engine::Vector3 holdPoint = doorway.Center + outward * settings.HoldOffset;
							if (!mesh->IsWalkable(holdPoint)) {
								holdPoint = doorway.Center;
							}
							const float selfDistance = mesh->GetFieldDistance(selfField, holdPoint);
							const float targetDistance = mesh->GetFieldDistance(targetField, doorway.Center);
							if (selfDistance == Infinite || targetDistance == Infinite) {
								continue;
							}
							// Playerは、知ってからの時間だけもう動いているかもしれない。
							const float targetTime = (std::max)(targetDistance - input.TargetAge * targetSpeed, 0.0f) / targetSpeed;
							float slack = targetTime - (selfDistance / selfSpeed + settings.ExitMarginSeconds);
							const float myTime = DecidedTimeFor(input, settings, Role::HoldExit, holdPoint);
							// もう押さえている出口は、推定が古くなり過ぎるまで押さえ続ける（Playerがまだ部屋にいるかもしれない）。
							constexpr float KeepSlack = 1.0e6f;
							if (myTime != input.Now && input.TargetAge <= settings.HoldMaxAge) {
								slack = KeepSlack;
							}
							if (slack <= 0.0f || slack <= bestSlack) {
								continue;
							}
							bool isClaimed = false;
							for (const AllyIntent& ally : input.Allies) {
								if (ally.IntentRole == Role::HoldExit &&
									HorizontalDistance(ally.Destination, holdPoint) <= settings.ClaimRadius &&
									HasPriority(ally, myTime, input.SelfId)) {
									isClaimed = true;
									break;
								}
							}
							if (isClaimed) {
								continue;
							}
							bestSlack = slack;
							best.DecidedRole = Role::HoldExit;
							best.Destination = holdPoint;
							best.FacePoint = doorway.Center - outward * FaceDistance;
							best.EntryDirection = -outward;
							best.Doorway = doorwayIndex;
						}
						if (bestSlack > 0.0f) {
							return best;
						}
					}
				}

				// 2. 回り込む：自分より先に決めた仲間が推定の中心へ向かっている時だけ、その仲間の入る向きと大きく違う向きから入る。
				if (settings.UseFlank && input.TargetAge <= settings.FlankMaxAge) {
					std::vector<Engine::Vector3> takenDirections;
					// 自分が推定の中心へ向かう（追う・回り込む）と決めた時刻。どちらもまだ宣言していなければ、今。
					// 先に「追う」と決めたEnemyは、後から決めた仲間の宣言には譲らない（今の時刻で比べると、どの仲間の宣言も
					// 「先に決めた物」になり、2体が「追う」と「回り込む」を交互に替え続ける）。
					const bool isHeading = input.Current.HasValue &&
						(input.Current.IntentRole == Role::Chase || input.Current.IntentRole == Role::Flank);
					const float myTime = isHeading ? input.Current.DecidedTime : input.Now;
					for (const AllyIntent& ally : input.Allies) {
						if ((ally.IntentRole != Role::Chase && ally.IntentRole != Role::Flank) ||
							ally.EntryDirection.LengthSquared() <= DirectionEpsilon) {
							continue;
						}
						if (HasPriority(ally, myTime, input.SelfId)) {
							takenDirections.push_back(ally.EntryDirection);
						}
					}
					if (!takenDirections.empty()) {
						const auto isFree = [&](const Engine::Vector3& direction) {
							for (const Engine::Vector3& taken : takenDirections) {
								if (direction.Dot(taken) > settings.FlankMinAngleCos) {
									return false;
								}
							}
							return true;
						};
						// 仲間の道筋の帯に掛かる長方形を高くつけて、自分からの長さを測り直す。
						const auto& polygons = mesh->GetPolygons();
						std::vector<float> scale(polygons.size(), 1.0f);
						for (const Engine::Vector3& taken : takenDirections) {
							const Engine::Vector3 routeNear = input.TargetCenter - taken * settings.AllyRouteNear;
							const Engine::Vector3 routeFar = input.TargetCenter - taken * settings.AllyRouteFar;
							const Engine::Vector2 a(routeNear.x, routeNear.z);
							const Engine::Vector2 b(routeFar.x, routeFar.z);
							for (std::size_t index = 0; index < polygons.size(); ++index) {
								Engine::Vector2 minimum;
								Engine::Vector2 maximum;
								mesh->GetPolygonRect(polygons[index], minimum, maximum);
								// 帯の線分の上の点を細かく取り、長方形までの距離が幅以内なら掛かるとみなす。
								constexpr int Samples = 16;
								for (int sample = 0; sample <= Samples; ++sample) {
									const Engine::Vector2 point = a + (b - a) * (static_cast<float>(sample) / static_cast<float>(Samples));
									const float dx = (std::max)((std::max)(minimum.x - point.x, 0.0f), point.x - maximum.x);
									const float dz = (std::max)((std::max)(minimum.y - point.y, 0.0f), point.y - maximum.y);
									if (dx * dx + dz * dz <= settings.AllyRouteWidth * settings.AllyRouteWidth) {
										scale[index] = (std::max)(scale[index], settings.AllyRouteScale);
										break;
									}
								}
							}
						}
						Engine::Navigation::NavMesh::DistanceField routeField;
						if (!mesh->ComputeDistanceField(input.SelfPosition, settings.SearchMaxDistance, routeField, &scale)) {
							routeField = selfField;
						}
						float bestCost = Infinite;
						Decision best;
						const auto consider = [&](const Engine::Vector3& point, const Engine::Vector3& entryDirection, int doorwayIndex) {
							if (entryDirection.LengthSquared() <= DirectionEpsilon || !isFree(entryDirection)) {
								return;
							}
							const float cost = mesh->GetFieldDistance(routeField, point);
							if (cost == Infinite) {
								return;
							}
							const float total = cost + HorizontalDistance(point, input.TargetCenter);
							if (total < bestCost) {
								bestCost = total;
								best.DecidedRole = Role::Flank;
								best.Destination = point;
								best.FacePoint = input.TargetCenter;
								best.EntryDirection = entryDirection;
								best.Doorway = doorwayIndex;
							}
						};
						const auto* room = targetRoom >= 0 ? &regions->GetRooms()[static_cast<std::size_t>(targetRoom)] : nullptr;
						if (room && room->Doorways.size() >= 2) {
							// 区切られた部屋：仲間と違う出入口から入る（出入口の内側の点へ向かう）。
							for (const int doorwayIndex : room->Doorways) {
								const auto& doorway = regions->GetDoorways()[static_cast<std::size_t>(doorwayIndex)];
								const Engine::Vector3 inward = doorway.RoomNegative == targetRoom ? -doorway.Normal : doorway.Normal;
								Engine::Vector3 entryPoint = doorway.Center + inward * settings.HoldOffset;
								if (!mesh->IsWalkable(entryPoint)) {
									entryPoint = doorway.Center;
								}
								consider(entryPoint, inward, doorwayIndex);
							}
						}
						else {
							// 開けた所：推定の中心の周りの点のうち、中心までまっすぐ見通せる所から入る。
							const float radius = (std::max)(settings.FlankRadius, input.TargetRadius);
							for (int index = 0; index < FlankDirectionCount; ++index) {
								const float angle = Engine::PI * 2.0f * static_cast<float>(index) / static_cast<float>(FlankDirectionCount);
								const Engine::Vector3 point = input.TargetCenter +
									Engine::Vector3(std::cos(angle), 0.0f, std::sin(angle)) * radius;
								if (!mesh->IsWalkable(point) || !mesh->IsStraightWalkable(point, input.TargetCenter)) {
									continue;
								}
								consider(point, HorizontalDirection(point, input.TargetCenter), -1);
							}
						}
						if (bestCost < Infinite) {
							return best;
						}
					}
				}

				// 3. どれでもなければ、推定の中心へまっすぐ向かう。
				return chase;
			}

			//----------------------------------------------------------------------------
			//! 見失った後に探す地点を、部屋ごとの探す地点から1つ選ぶ。
			//! @detail 推定の中心から決めた道のり以内で、自分がまだ見ておらず、先に決めた仲間が探すと宣言していない物から、
			//! 自分から近く中心にも近い物（道のり＋中心からの道のり が最小。同じなら並びの先）を選ぶ。
			//! メッシュ・部屋が無い時と、距離を求められない時は選ばない。
			//----------------------------------------------------------------------------
			bool ChooseSearchPoint(const SearchInput& input, const Settings& settings,
				const Engine::Navigation::NavMesh* mesh, const Engine::Navigation::NavMeshRegions* regions, Engine::Vector3& outPoint)
			{
				if (!mesh || mesh->IsEmpty() || !regions) {
					return false;
				}
				Engine::Navigation::NavMesh::DistanceField selfField;
				Engine::Navigation::NavMesh::DistanceField centerField;
				const float range = (std::max)(settings.SearchMinRadius, input.TargetRadius);
				if (!mesh->ComputeDistanceField(input.SelfPosition, settings.SearchMaxDistance, selfField) ||
					!mesh->ComputeDistanceField(input.TargetCenter, range, centerField)) {
					return false;
				}
				float bestScore = Infinite;
				for (const auto& room : regions->GetRooms()) {
					for (const Engine::Vector3& point : room.SearchPoints) {
						const float fromCenter = mesh->GetFieldDistance(centerField, point);
						if (fromCenter == Infinite || fromCenter > range) {
							continue;
						}
						bool isVisited = false;
						for (const Engine::Vector3& visited : input.Visited) {
							if (HorizontalDistance(visited, point) <= settings.ClaimRadius) {
								isVisited = true;
								break;
							}
						}
						if (isVisited) {
							continue;
						}
						// 今の自分の宣言と同じ地点なら、その決めた時刻で比べる（後から来た仲間に譲らない）。
						float myTime = input.Now;
						if (input.Current.HasValue && input.Current.IntentRole == Role::Search &&
							HorizontalDistance(input.Current.Destination, point) <= settings.ClaimRadius) {
							myTime = input.Current.DecidedTime;
						}
						bool isClaimed = false;
						for (const AllyIntent& ally : input.Allies) {
							if (ally.IntentRole == Role::Search && HorizontalDistance(ally.Destination, point) <= settings.ClaimRadius &&
								HasPriority(ally, myTime, input.SelfId)) {
								isClaimed = true;
								break;
							}
						}
						if (isClaimed) {
							continue;
						}
						const float fromSelf = mesh->GetFieldDistance(selfField, point);
						if (fromSelf == Infinite) {
							continue;
						}
						const float score = fromSelf + fromCenter;
						if (score < bestScore) {
							bestScore = score;
							outPoint = point;
						}
					}
				}
				return bestScore < Infinite;
			}

			//----------------------------------------------------------------------------
			//! 見失った後に、自分が最後に知った所を確かめる役か（名乗りがいちばん小さいか）を調べる。
			//! @detail 仲間の宣言のうち、名乗っていて、知っている位置が自分の知っている位置からsameSpotRadius以内の物だけを比べる。
			//! （名乗った道のり, 番号）が自分より小さい仲間が1人もいなければ、自分が確かめる役。全員が同じ決め方をするので、
			//! 同じ所を知る仲間の中で確かめる役は必ず1人になる。宣言の並びに左右されない。
			//----------------------------------------------------------------------------
			bool IsNearestClaimant(std::uint32_t selfId, float selfDistance, const Engine::Vector3& selfCenter,
				const std::vector<AllyIntent>& allies, float sameSpotRadius) noexcept
			{
				if (!(selfDistance >= 0.0f)) {
					return false;
				}
				for (const AllyIntent& ally : allies) {
					if (ally.SpeakerId == selfId || !(ally.ClaimDistance >= 0.0f) ||
						HorizontalDistance(ally.Subject, selfCenter) > sameSpotRadius) {
						continue;
					}
					if (ally.ClaimDistance < selfDistance || (ally.ClaimDistance == selfDistance && ally.SpeakerId < selfId)) {
						return false;
					}
				}
				return true;
			}

			//----------------------------------------------------------------------------
			//! 役の名前を返す（ギズモ・インスペクター用）。
			//----------------------------------------------------------------------------
			const char* GetRoleName(Role role) noexcept
			{
				switch (role) {
				case Role::Watch: return "見張る";
				case Role::Search: return "探す";
				case Role::Cover: return "物陰";
				case Role::HoldExit: return "出口を押さえる";
				case Role::Flank: return "回り込む";
				case Role::Chase:
				default: return "追う";
				}
			}
		}
	} // namespace Component
} // namespace Game
