#include "CollisionDetector.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <vector>

#include "../../Component/Collider/BoxCollider/BoxCollider.h"
#include "../../Component/Collider/CapsuleCollider/CapsuleCollider.h"
#include "../../Component/Collider/SphereCollider/SphereCollider.h"

namespace Engine {
	namespace Collision {
		namespace {
			// 退化形状、接触境界、レイ距離に用途別の許容誤差を使う。
			constexpr float BoundsEpsilon = 1.0e-6f;
			constexpr float ContactTolerance = 1.0e-4f;
			constexpr float RayDistanceTolerance = 1.0e-5f;

			float GetComponent(const Vector3& value, std::size_t axis) noexcept
			{
				switch (axis) {
				case 0: return value.x;
				case 1: return value.y;
				default: return value.z;
				}
			}

			// 指定方向へ最も遠い箱の頂点を求め、代表接触点の計算に使う。
			Vector3 CalculateBoxSupportPoint(
				const Component::OrientedBoundingBox& box,
				const Vector3& direction) noexcept
			{
				Vector3 result = box.Center;
				for (std::size_t index = 0; index < 3; ++index) {
					const float extent =
						GetComponent(box.HalfExtents, index);
					const float sign =
						box.Axis[index].Dot(direction) >= 0.0f
						? 1.0f
						: -1.0f;
					result += box.Axis[index] * extent * sign;
				}
				return result;
			}

			// 回転箱を軸に沿う箱として計算できるよう、ワールド座標と箱ローカル座標を変換する。
			Vector3 ToBoxLocal(
				const Vector3& worldPoint,
				const Component::OrientedBoundingBox& box) noexcept
			{
				const Vector3 relative = worldPoint - box.Center;
				return Vector3(
					relative.Dot(box.Axis[0]),
					relative.Dot(box.Axis[1]),
					relative.Dot(box.Axis[2]));
			}

			Vector3 ToBoxWorld(
				const Vector3& localPoint,
				const Component::OrientedBoundingBox& box) noexcept
			{
				return box.Center +
					box.Axis[0] * localPoint.x +
					box.Axis[1] * localPoint.y +
					box.Axis[2] * localPoint.z;
			}

			Vector3 ClampToBox(
				const Vector3& point,
				const Vector3& extents) noexcept
			{
				return Vector3(
					(std::clamp)(point.x, -extents.x, extents.x),
					(std::clamp)(point.y, -extents.y, extents.y),
					(std::clamp)(point.z, -extents.z, extents.z));
			}

			// 点を線分へ投影し、端から外れた場合は0～1へ収めて最近点を返す。
			Vector3 ClosestPointOnSegment(
				const Vector3& pointA,
				const Vector3& pointB,
				const Vector3& point) noexcept
			{
				const Vector3 segment = pointB - pointA;
				const float lengthSquared = segment.LengthSquared();
				if (lengthSquared <= BoundsEpsilon) {
					return pointA;
				}

				const float parameter = (std::clamp)(
					(point - pointA).Dot(segment) / lengthSquared,
					0.0f,
					1.0f);
				return pointA + segment * parameter;
			}

			// 2本の有限線分上で距離が最小になる点を、平行・点形状も含めて求める。
			void ClosestPointsBetweenSegments(
				const Vector3& firstA,
				const Vector3& firstB,
				const Vector3& secondA,
				const Vector3& secondB,
				Vector3& firstPoint,
				Vector3& secondPoint) noexcept
			{
				const Vector3 firstDirection = firstB - firstA;
				const Vector3 secondDirection = secondB - secondA;
				const Vector3 startDelta = firstA - secondA;
				const float firstLengthSquared =
					firstDirection.Dot(firstDirection);
				const float secondLengthSquared =
					secondDirection.Dot(secondDirection);

				float firstParameter = 0.0f;
				float secondParameter = 0.0f;
				if (firstLengthSquared <= BoundsEpsilon &&
					secondLengthSquared <= BoundsEpsilon) {
					firstPoint = firstA;
					secondPoint = secondA;
					return;
				}

				if (firstLengthSquared <= BoundsEpsilon) {
					secondParameter = (std::clamp)(
						secondDirection.Dot(startDelta) /
							secondLengthSquared,
						0.0f,
						1.0f);
				}
				else {
					const float firstProjection =
						firstDirection.Dot(startDelta);
					if (secondLengthSquared <= BoundsEpsilon) {
						firstParameter = (std::clamp)(
							-firstProjection / firstLengthSquared,
							0.0f,
							1.0f);
					}
					else {
						const float directionsProjection =
							firstDirection.Dot(secondDirection);
						const float secondProjection =
							secondDirection.Dot(startDelta);
						const float denominator =
							firstLengthSquared * secondLengthSquared -
							directionsProjection * directionsProjection;

						if (denominator > BoundsEpsilon) {
							firstParameter = (std::clamp)(
								(directionsProjection * secondProjection -
									firstProjection * secondLengthSquared) /
									denominator,
								0.0f,
								1.0f);
						}

						secondParameter =
							(directionsProjection * firstParameter +
								secondProjection) /
							secondLengthSquared;
						if (secondParameter < 0.0f) {
							secondParameter = 0.0f;
							firstParameter = (std::clamp)(
								-firstProjection / firstLengthSquared,
								0.0f,
								1.0f);
						}
						else if (secondParameter > 1.0f) {
							secondParameter = 1.0f;
							firstParameter = (std::clamp)(
								(directionsProjection - firstProjection) /
									firstLengthSquared,
								0.0f,
								1.0f);
						}
					}
				}

				firstPoint =
					firstA + firstDirection * firstParameter;
				secondPoint =
					secondA + secondDirection * secondParameter;
			}

			// 箱ローカル空間で、カプセル中心線と箱の最近点をまとめる内部結果。
			struct SegmentBoxClosestPoints {
				Vector3 SegmentPoint = Vector3::Zero;
				Vector3 BoxPoint = Vector3::Zero;
				float DistanceSquared =
					(std::numeric_limits<float>::max)();
			};

			void EvaluateSegmentBoxDistance(
				const Vector3& start,
				const Vector3& direction,
				const Vector3& extents,
				float parameter,
				SegmentBoxClosestPoints& result) noexcept
			{
				const Vector3 segmentPoint =
					start + direction * parameter;
				const Vector3 boxPoint =
					ClampToBox(segmentPoint, extents);
				const float distanceSquared =
					(boxPoint - segmentPoint).LengthSquared();
				if (distanceSquared < result.DistanceSquared) {
					result.SegmentPoint = segmentPoint;
					result.BoxPoint = boxPoint;
					result.DistanceSquared = distanceSquared;
				}
			}

			// 線分をAABB各面の境界で区切り、各区間の二次関数から最近点を求める。
			SegmentBoxClosestPoints ClosestPointsSegmentBox(
				const Vector3& start,
				const Vector3& end,
				const Vector3& extents)
			{
				const Vector3 direction = end - start;
				std::vector<float> breakpoints = { 0.0f, 1.0f };
				breakpoints.reserve(8);

				for (std::size_t axis = 0; axis < 3; ++axis) {
					const float axisDirection =
						GetComponent(direction, axis);
					if (std::abs(axisDirection) <= BoundsEpsilon) {
						continue;
					}

					const float axisStart = GetComponent(start, axis);
					const float extent = GetComponent(extents, axis);
					for (const float boundary : { -extent, extent }) {
						const float parameter =
							(boundary - axisStart) / axisDirection;
						if (parameter > 0.0f && parameter < 1.0f) {
							breakpoints.push_back(parameter);
						}
					}
				}

				(std::sort)(breakpoints.begin(), breakpoints.end());
				breakpoints.erase(
					std::unique(
						breakpoints.begin(),
						breakpoints.end(),
						[](float first, float second) {
							return std::abs(first - second) <=
								BoundsEpsilon;
						}),
					breakpoints.end());

				SegmentBoxClosestPoints result;
				for (std::size_t index = 0;
					index + 1 < breakpoints.size();
					++index) {
					const float intervalStart = breakpoints[index];
					const float intervalEnd = breakpoints[index + 1];
					const float midpoint =
						(intervalStart + intervalEnd) * 0.5f;

					float numerator = 0.0f;
					float denominator = 0.0f;
					for (std::size_t axis = 0; axis < 3; ++axis) {
						const float axisStart =
							GetComponent(start, axis);
						const float axisDirection =
							GetComponent(direction, axis);
						const float midpointValue =
							axisStart + axisDirection * midpoint;
						const float extent =
							GetComponent(extents, axis);

						float boundary = 0.0f;
						if (midpointValue < -extent) {
							boundary = -extent;
						}
						else if (midpointValue > extent) {
							boundary = extent;
						}
						else {
							continue;
						}

						numerator +=
							axisDirection * (axisStart - boundary);
						denominator +=
							axisDirection * axisDirection;
					}

					const float stationaryPoint =
						denominator > BoundsEpsilon
						? (std::clamp)(
							-numerator / denominator,
							intervalStart,
							intervalEnd)
						: midpoint;

					EvaluateSegmentBoxDistance(
						start,
						direction,
						extents,
						intervalStart,
						result);
					EvaluateSegmentBoxDistance(
						start,
						direction,
						extents,
						stationaryPoint,
						result);
					EvaluateSegmentBoxDistance(
						start,
						direction,
						extents,
						intervalEnd,
						result);
				}

				return result;
			}

			// 中心が完全一致して方向を作れない場合、カプセル軸に直交する安定した法線を作る。
			Vector3 MakeFallbackNormal(
				const Component::BoundingCapsule& capsule) noexcept
			{
				Vector3 normal =
					capsule.Axis.Cross(Vector3::UnitX);
				if (normal.LengthSquared() <= BoundsEpsilon) {
					normal =
						capsule.Axis.Cross(Vector3::UnitZ);
				}
				if (normal.LengthSquared() <= BoundsEpsilon) {
					return Vector3::UnitX;
				}
				normal.Normalize();
				return normal;
			}

			// 形状別レイ計算はCollider参照を持たず、距離と法線だけを返す。
			struct RayShapeHit {
				float Distance =
					(std::numeric_limits<float>::max)();
				Vector3 Normal = Vector3::Zero;
			};

			bool IsFiniteVector(const Vector3& value) noexcept
			{
				return std::isfinite(value.x) &&
					std::isfinite(value.y) &&
					std::isfinite(value.z);
			}

			// 計算済みBoundsに不正値が混ざると、比較結果が崩れて誤ヒットするため先に弾く。
			bool IsValidBoxBounds(
				const Component::OrientedBoundingBox& box) noexcept
			{
				if (!IsFiniteVector(box.Center) ||
					!IsFiniteVector(box.HalfExtents) ||
					box.HalfExtents.x < 0.0f ||
					box.HalfExtents.y < 0.0f ||
					box.HalfExtents.z < 0.0f) {
					return false;
				}

				for (const Vector3& axis : box.Axis) {
					const float axisLengthSquared = axis.LengthSquared();
					if (!IsFiniteVector(axis) ||
						!std::isfinite(axisLengthSquared) ||
						axisLengthSquared <= BoundsEpsilon * BoundsEpsilon) {
						return false;
					}
				}

				return true;
			}

			bool IsValidSphereBounds(
				const Component::BoundingSphere& sphere) noexcept
			{
				return IsFiniteVector(sphere.Center) &&
					std::isfinite(sphere.Radius) &&
					sphere.Radius >= 0.0f;
			}

			bool IsValidCapsuleBounds(
				const Component::BoundingCapsule& capsule) noexcept
			{
				return IsFiniteVector(capsule.Center) &&
					IsFiniteVector(capsule.PointA) &&
					IsFiniteVector(capsule.PointB) &&
					IsFiniteVector(capsule.Axis) &&
					std::isfinite(capsule.Radius) &&
					capsule.Radius >= 0.0f;
			}

			Vector3 NormalizeOrFallback(
				Vector3 normal,
				const Vector3& fallback) noexcept
			{
				const float lengthSquared = normal.LengthSquared();
				if (lengthSquared <= BoundsEpsilon * BoundsEpsilon) {
					return fallback;
				}

				normal /= std::sqrt(lengthSquared);
				return normal;
			}

			// 誤差範囲内の候補を距離範囲へ収め、現在より近い場合だけ保存する。
			void StoreRayCandidate(
				float distance,
				const Vector3& normal,
				const Vector3& fallbackNormal,
				float maxDistance,
				bool& found,
				RayShapeHit& closest) noexcept
			{
				if (!std::isfinite(distance) ||
					distance < -RayDistanceTolerance ||
					distance > maxDistance + RayDistanceTolerance) {
					return;
				}

				const float clampedDistance = (std::clamp)(
					distance,
					0.0f,
					maxDistance);
				if (found &&
					clampedDistance >=
						closest.Distance - RayDistanceTolerance) {
					return;
				}

				closest.Distance = clampedDistance;
				closest.Normal = NormalizeOrFallback(
					normal,
					fallbackNormal);
				found = true;
			}

			bool PointIsInsideBox(
				const Vector3& point,
				const Component::OrientedBoundingBox& box) noexcept
			{
				const Vector3 localPoint = ToBoxLocal(point, box);
				return std::abs(localPoint.x) <=
					box.HalfExtents.x + ContactTolerance &&
					std::abs(localPoint.y) <=
					box.HalfExtents.y + ContactTolerance &&
					std::abs(localPoint.z) <=
					box.HalfExtents.z + ContactTolerance;
			}

			// Slab法: 箱の各軸でレイが内部にいる距離区間を絞り、共通区間の入口を採用する。
			bool RaycastBoxBounds(
				const Component::OrientedBoundingBox& box,
				const Vector3& origin,
				const Vector3& direction,
				float maxDistance,
				RayShapeHit& hit) noexcept
			{
				if (PointIsInsideBox(origin, box)) {
					hit.Distance = 0.0f;
					hit.Normal = -direction;
					return true;
				}

				const Vector3 localOrigin = ToBoxLocal(origin, box);
				float nearDistance = 0.0f;
				float farDistance =
					(std::numeric_limits<float>::max)();
				Vector3 nearNormal = -direction;

				for (std::size_t axis = 0; axis < 3; ++axis) {
					const float localPosition =
						GetComponent(localOrigin, axis);
					const float localDirection =
						direction.Dot(box.Axis[axis]);
					const float extent =
						GetComponent(box.HalfExtents, axis);

					if (std::abs(localDirection) <= BoundsEpsilon) {
						if (localPosition < -extent - ContactTolerance ||
							localPosition > extent + ContactTolerance) {
							return false;
						}
						continue;
					}

					float firstDistance =
						(-extent - localPosition) / localDirection;
					float secondDistance =
						(extent - localPosition) / localDirection;
					Vector3 firstNormal = -box.Axis[axis];
					Vector3 secondNormal = box.Axis[axis];
					if (firstDistance > secondDistance) {
						std::swap(firstDistance, secondDistance);
						std::swap(firstNormal, secondNormal);
					}

					if (firstDistance > nearDistance) {
						nearDistance = firstDistance;
						nearNormal = firstNormal;
					}
					farDistance =
						(std::min)(farDistance, secondDistance);
					if (nearDistance >
						farDistance + RayDistanceTolerance) {
						return false;
					}
				}

				if (farDistance < -RayDistanceTolerance ||
					nearDistance > maxDistance + RayDistanceTolerance) {
					return false;
				}

				hit.Distance = (std::clamp)(
					nearDistance,
					0.0f,
					maxDistance);
				hit.Normal = NormalizeOrFallback(
					nearNormal,
					-direction);
				return true;
			}

			bool PointIsInsideSphere(
				const Vector3& point,
				const Vector3& center,
				float radius) noexcept
			{
				const float expandedRadius =
					radius + ContactTolerance;
				return (point - center).LengthSquared() <=
					expandedRadius * expandedRadius;
			}

			// 球面との2つの交点を調べ、距離範囲内の最短候補を保存する。
			void AddSphereRayCandidates(
				const Vector3& center,
				float radius,
				const Vector3& origin,
				const Vector3& direction,
				float maxDistance,
				bool& found,
				RayShapeHit& closest) noexcept
			{
				const Vector3 centerToOrigin = origin - center;
				const float projection = centerToOrigin.Dot(direction);
				const float constant =
					centerToOrigin.LengthSquared() - radius * radius;
				float discriminant =
					projection * projection - constant;
				const float discriminantTolerance =
					RayDistanceTolerance * (std::max)({
						1.0f,
						std::abs(projection * projection),
						std::abs(constant),
					});
				if (discriminant < -discriminantTolerance) {
					return;
				}

				discriminant = (std::max)(0.0f, discriminant);
				const float root = std::sqrt(discriminant);
				const std::array<float, 2> distances = {
					-projection - root,
					-projection + root,
				};
				for (const float distance : distances) {
					const Vector3 point =
						origin + direction * distance;
					StoreRayCandidate(
						distance,
						point - center,
						-direction,
						maxDistance,
						found,
						closest);
				}
			}

			bool RaycastSphereBounds(
				const Component::BoundingSphere& sphere,
				const Vector3& origin,
				const Vector3& direction,
				float maxDistance,
				RayShapeHit& hit) noexcept
			{
				if (PointIsInsideSphere(
					origin,
					sphere.Center,
					sphere.Radius)) {
					hit.Distance = 0.0f;
					hit.Normal = -direction;
					return true;
				}

				bool found = false;
				AddSphereRayCandidates(
					sphere.Center,
					sphere.Radius,
					origin,
					direction,
					maxDistance,
					found,
					hit);
				return found;
			}

			// 円柱側面と両端の球を別々に調べ、最も近い交点をカプセルのヒットにする。
			bool RaycastCapsuleBounds(
				const Component::BoundingCapsule& capsule,
				const Vector3& origin,
				const Vector3& direction,
				float maxDistance,
				RayShapeHit& hit) noexcept
			{
				const Vector3 segment =
					capsule.PointB - capsule.PointA;
				const float segmentLengthSquared =
					segment.LengthSquared();
				const Vector3 closestAxisPoint = ClosestPointOnSegment(
					capsule.PointA,
					capsule.PointB,
					origin);
				const float expandedRadius =
					capsule.Radius + ContactTolerance;
				if ((origin - closestAxisPoint).LengthSquared() <=
					expandedRadius * expandedRadius) {
					hit.Distance = 0.0f;
					hit.Normal = -direction;
					return true;
				}

				if (segmentLengthSquared <= BoundsEpsilon) {
					const Component::BoundingSphere sphere = {
						capsule.PointA,
						capsule.Radius,
					};
					return RaycastSphereBounds(
						sphere,
						origin,
						direction,
						maxDistance,
						hit);
				}

				bool found = false;
				const Vector3 axisToOrigin =
					origin - capsule.PointA;
				const float axisDirection =
					segment.Dot(direction);
				const float axisOrigin =
					segment.Dot(axisToOrigin);
				const float rayOriginProjection =
					direction.Dot(axisToOrigin);
				const float originLengthSquared =
					axisToOrigin.LengthSquared();
				const float quadraticA =
					segmentLengthSquared -
					axisDirection * axisDirection;
				const float quadraticB =
					segmentLengthSquared * rayOriginProjection -
					axisOrigin * axisDirection;
				const float quadraticC =
					segmentLengthSquared * originLengthSquared -
					axisOrigin * axisOrigin -
					capsule.Radius * capsule.Radius *
					segmentLengthSquared;

				if (quadraticA > BoundsEpsilon) {
					float discriminant =
						quadraticB * quadraticB -
						quadraticA * quadraticC;
					const float discriminantTolerance =
						RayDistanceTolerance * (std::max)({
							1.0f,
							std::abs(quadraticB * quadraticB),
							std::abs(quadraticA * quadraticC),
						});
					if (discriminant >= -discriminantTolerance) {
						discriminant =
							(std::max)(0.0f, discriminant);
						const float root = std::sqrt(discriminant);
						const std::array<float, 2> distances = {
							(-quadraticB - root) / quadraticA,
							(-quadraticB + root) / quadraticA,
						};

						for (const float distance : distances) {
							const float axisParameter =
								axisOrigin +
								distance * axisDirection;
							if (axisParameter < -ContactTolerance ||
								axisParameter >
									segmentLengthSquared + ContactTolerance) {
								continue;
							}

							const Vector3 point =
								origin + direction * distance;
							const float clampedAxisParameter =
								(std::clamp)(
									axisParameter,
									0.0f,
									segmentLengthSquared);
							const Vector3 axisPoint =
								capsule.PointA +
								segment *
									(clampedAxisParameter /
										segmentLengthSquared);
							StoreRayCandidate(
								distance,
								point - axisPoint,
								-direction,
								maxDistance,
								found,
								hit);
						}
					}
				}

				// カプセルの半球部分も調べ、円柱側面との最短候補を採用する。
				AddSphereRayCandidates(
					capsule.PointA,
					capsule.Radius,
					origin,
					direction,
					maxDistance,
					found,
					hit);
				AddSphereRayCandidates(
					capsule.PointB,
					capsule.Radius,
					origin,
					direction,
					maxDistance,
					found,
					hit);
				return found;
			}
		}

		bool CollisionDetector::GenerateContact(
			Component::Collider& first,
			Component::Collider& second,
			Component::ContactManifold& contact) const
		{
			// 実装済みの形状順へ振り分け、逆順の場合だけ結果の向きを戻す。
			Component::ContactManifold generatedContact;
			switch (first.GetShapeType()) {
			case Component::ColliderShapeType::Box: {
				auto& firstBox =
					static_cast<Component::BoxCollider&>(first);
				switch (second.GetShapeType()) {
				case Component::ColliderShapeType::Box:
					return GenerateBoxBoxContact(
						firstBox,
						static_cast<Component::BoxCollider&>(second),
						contact);
				case Component::ColliderShapeType::Sphere:
					if (!GenerateSphereBoxContact(
						static_cast<Component::SphereCollider&>(second),
						firstBox,
						generatedContact)) {
						return false;
					}
					ReverseContact(
						generatedContact,
						first,
						second,
						contact);
					return true;
				case Component::ColliderShapeType::Capsule:
					if (!GenerateCapsuleBoxContact(
						static_cast<Component::CapsuleCollider&>(second),
						firstBox,
						generatedContact)) {
						return false;
					}
					ReverseContact(
						generatedContact,
						first,
						second,
						contact);
					return true;
				}
				break;
			}
			case Component::ColliderShapeType::Sphere: {
				auto& firstSphere =
					static_cast<Component::SphereCollider&>(first);
				switch (second.GetShapeType()) {
				case Component::ColliderShapeType::Box:
					return GenerateSphereBoxContact(
						firstSphere,
						static_cast<Component::BoxCollider&>(second),
						contact);
				case Component::ColliderShapeType::Sphere:
					return GenerateSphereSphereContact(
						firstSphere,
						static_cast<Component::SphereCollider&>(second),
						contact);
				case Component::ColliderShapeType::Capsule:
					if (!GenerateCapsuleSphereContact(
						static_cast<Component::CapsuleCollider&>(second),
						firstSphere,
						generatedContact)) {
						return false;
					}
					ReverseContact(
						generatedContact,
						first,
						second,
						contact);
					return true;
				}
				break;
			}
			case Component::ColliderShapeType::Capsule: {
				auto& firstCapsule =
					static_cast<Component::CapsuleCollider&>(first);
				switch (second.GetShapeType()) {
				case Component::ColliderShapeType::Box:
					return GenerateCapsuleBoxContact(
						firstCapsule,
						static_cast<Component::BoxCollider&>(second),
						contact);
				case Component::ColliderShapeType::Sphere:
					return GenerateCapsuleSphereContact(
						firstCapsule,
						static_cast<Component::SphereCollider&>(second),
						contact);
				case Component::ColliderShapeType::Capsule:
					return GenerateCapsuleCapsuleContact(
						firstCapsule,
						static_cast<Component::CapsuleCollider&>(second),
						contact);
				}
				break;
			}
			}

			return false;
		}

		bool CollisionDetector::Raycast(
			Component::Collider& collider,
			const Vector3& origin,
			const Vector3& direction,
			float maxDistance,
			RaycastHit& hit) const noexcept
		{
			// 公開境界では入力を検証・正規化し、形状別処理へ単位方向を渡す。
			hit = {};
			if (!IsFiniteVector(origin) ||
				!IsFiniteVector(direction) ||
				!std::isfinite(maxDistance) ||
				maxDistance <= 0.0f) {
				return false;
			}

			const float directionLengthSquared =
				direction.LengthSquared();
			if (!std::isfinite(directionLengthSquared) ||
				directionLengthSquared <=
				BoundsEpsilon * BoundsEpsilon) {
				return false;
			}

			Vector3 normalizedDirection =
				direction / std::sqrt(directionLengthSquared);
			if (!IsFiniteVector(normalizedDirection)) {
				return false;
			}

			RayShapeHit shapeHit;
			bool didHit = false;
			switch (collider.GetShapeType()) {
			case Component::ColliderShapeType::Box: {
				auto& box =
					static_cast<Component::BoxCollider&>(collider);
				didHit = box.HasValidBounds() &&
					IsValidBoxBounds(box.GetWorldBounds()) &&
					RaycastBoxBounds(
						box.GetWorldBounds(),
						origin,
						normalizedDirection,
						maxDistance,
						shapeHit);
				break;
			}
			case Component::ColliderShapeType::Sphere: {
				auto& sphere =
					static_cast<Component::SphereCollider&>(collider);
				didHit = sphere.HasValidBounds() &&
					IsValidSphereBounds(sphere.GetWorldBounds()) &&
					RaycastSphereBounds(
						sphere.GetWorldBounds(),
						origin,
						normalizedDirection,
						maxDistance,
						shapeHit);
				break;
			}
			case Component::ColliderShapeType::Capsule: {
				auto& capsule =
					static_cast<Component::CapsuleCollider&>(collider);
				didHit = capsule.HasValidBounds() &&
					IsValidCapsuleBounds(capsule.GetWorldBounds()) &&
					RaycastCapsuleBounds(
						capsule.GetWorldBounds(),
						origin,
						normalizedDirection,
						maxDistance,
						shapeHit);
				break;
			}
			}

			if (!didHit) {
				return false;
			}

			hit.HitCollider = &collider;
			hit.Distance = shapeHit.Distance;
			hit.Point =
				origin + normalizedDirection * shapeHit.Distance;
			hit.Normal = shapeHit.Normal;
			return true;
		}

		void CollisionDetector::ReverseContact(
			const Component::ContactManifold& source,
			Component::Collider& first,
			Component::Collider& second,
			Component::ContactManifold& destination) noexcept
		{
			// 接触点と深さは共通で、観測側が変わるSelf・Other・Normalだけを反転する。
			destination = source;
			destination.Self = &first;
			destination.Other = &second;
			destination.Normal = -source.Normal;
		}

		bool CollisionDetector::GenerateBoxBoxContact(
			Component::BoxCollider& first,
			Component::BoxCollider& second,
			Component::ContactManifold& contact)
		{
			// SATでは両箱の3軸と軸同士の外積9軸、最大15軸に隙間がないか調べる。
			if (!first.HasValidBounds() ||
				!second.HasValidBounds()) {
				return false;
			}

			const Component::OrientedBoundingBox& firstBox =
				first.GetWorldBounds();
			const Component::OrientedBoundingBox& secondBox =
				second.GetWorldBounds();
			const Vector3 centerDelta =
				secondBox.Center - firstBox.Center;
			float minimumOverlap =
				(std::numeric_limits<float>::max)();
			Vector3 minimumAxis = Vector3::UnitX;

			// 最も重なりが浅い軸は、箱を最短距離で分離できる接触法線になる。
			const auto testAxis = [&](Vector3 axis) {
				const float lengthSquared = axis.LengthSquared();
				if (lengthSquared <= BoundsEpsilon) {
					return true;
				}
				axis /= std::sqrt(lengthSquared);

				float firstRadius = 0.0f;
				float secondRadius = 0.0f;
				for (std::size_t index = 0; index < 3; ++index) {
					firstRadius +=
						GetComponent(firstBox.HalfExtents, index) *
						std::abs(firstBox.Axis[index].Dot(axis));
					secondRadius +=
						GetComponent(secondBox.HalfExtents, index) *
						std::abs(secondBox.Axis[index].Dot(axis));
				}

				const float signedDistance =
					centerDelta.Dot(axis);
				const float overlap =
					firstRadius + secondRadius -
					std::abs(signedDistance);
				if (overlap < -ContactTolerance) {
					return false;
				}
				if (overlap < minimumOverlap) {
					minimumOverlap =
						(std::max)(0.0f, overlap);
					minimumAxis =
						signedDistance < 0.0f ? -axis : axis;
				}
				return true;
			};

			for (const Vector3& axis : firstBox.Axis) {
				if (!testAxis(axis)) {
					return false;
				}
			}
			for (const Vector3& axis : secondBox.Axis) {
				if (!testAxis(axis)) {
					return false;
				}
			}
			for (const Vector3& firstAxis : firstBox.Axis) {
				for (const Vector3& secondAxis : secondBox.Axis) {
					if (!testAxis(firstAxis.Cross(secondAxis))) {
						return false;
					}
				}
			}

			contact.Self = &first;
			contact.Other = &second;
			contact.Normal = minimumAxis;
			contact.PenetrationDepth = minimumOverlap;
			const Vector3 firstSupport =
				CalculateBoxSupportPoint(firstBox, minimumAxis);
			const Vector3 secondSupport =
				CalculateBoxSupportPoint(secondBox, -minimumAxis);
			contact.ContactPoint =
				(firstSupport + secondSupport) * 0.5f;
			return true;
		}

		bool CollisionDetector::GenerateSphereSphereContact(
			Component::SphereCollider& first,
			Component::SphereCollider& second,
			Component::ContactManifold& contact)
		{
			// 中心間距離と半径の合計だけで接触とめり込み量を求める。
			if (!first.HasValidBounds() ||
				!second.HasValidBounds()) {
				return false;
			}

			const Component::BoundingSphere& firstSphere =
				first.GetWorldBounds();
			const Component::BoundingSphere& secondSphere =
				second.GetWorldBounds();
			const Vector3 centerDelta =
				secondSphere.Center - firstSphere.Center;
			const float distanceSquared =
				centerDelta.LengthSquared();
			const float radiusSum =
				firstSphere.Radius + secondSphere.Radius;
			const float contactDistance =
				radiusSum + ContactTolerance;
			if (distanceSquared >
				contactDistance * contactDistance) {
				return false;
			}

			const float distance = std::sqrt(distanceSquared);
			const Vector3 normal = distance > 0.0f
				? centerDelta / distance
				: Vector3::UnitX;

			contact.Self = &first;
			contact.Other = &second;
			contact.Normal = normal;
			contact.PenetrationDepth =
				(std::max)(0.0f, radiusSum - distance);
			const Vector3 firstSurface =
				firstSphere.Center + normal * firstSphere.Radius;
			const Vector3 secondSurface =
				secondSphere.Center - normal * secondSphere.Radius;
			contact.ContactPoint =
				(firstSurface + secondSurface) * 0.5f;
			return true;
		}

		bool CollisionDetector::GenerateSphereBoxContact(
			Component::SphereCollider& sphereCollider,
			Component::BoxCollider& boxCollider,
			Component::ContactManifold& contact)
		{
			// 球中心を箱ローカルへ投影し、各軸を箱範囲へ収めた点が箱表面の最近点になる。
			if (!sphereCollider.HasValidBounds() ||
				!boxCollider.HasValidBounds()) {
				return false;
			}

			const Component::BoundingSphere& sphere =
				sphereCollider.GetWorldBounds();
			const Component::OrientedBoundingBox& box =
				boxCollider.GetWorldBounds();
			const Vector3 boxToSphere =
				sphere.Center - box.Center;

			std::array<float, 3> localCenter{};
			std::array<float, 3> closestCoordinates{};
			bool centerIsInside = true;
			Vector3 closestPoint = box.Center;
			for (std::size_t axis = 0;
				axis < localCenter.size();
				++axis) {
				const float extent =
					GetComponent(box.HalfExtents, axis);
				localCenter[axis] =
					boxToSphere.Dot(box.Axis[axis]);
				closestCoordinates[axis] = (std::clamp)(
					localCenter[axis],
					-extent,
					extent);
				closestPoint +=
					box.Axis[axis] * closestCoordinates[axis];
				if (localCenter[axis] < -extent ||
					localCenter[axis] > extent) {
					centerIsInside = false;
				}
			}

			Vector3 normal = Vector3::UnitX;
			float penetrationDepth = 0.0f;
			Vector3 sphereSurface = sphere.Center;
			Vector3 boxSurface = closestPoint;
			if (!centerIsInside) {
				// 箱外では、球中心から箱の最近点へ向かう方向を法線にする。
				const Vector3 sphereToBox =
					closestPoint - sphere.Center;
				const float distanceSquared =
					sphereToBox.LengthSquared();
				const float contactDistance =
					sphere.Radius + ContactTolerance;
				if (distanceSquared >
					contactDistance * contactDistance) {
					return false;
				}

				const float distance =
					std::sqrt(distanceSquared);
				// 箱の面に極めて近く距離が0になった時は、割らずに代わりの法線（+X）を使う。
				normal = NormalizeOrFallback(sphereToBox, Vector3::UnitX);
				penetrationDepth =
					(std::max)(0.0f, sphere.Radius - distance);
				sphereSurface =
					sphere.Center + normal * sphere.Radius;
			}
			else {
				// 箱内では最近面を選び、球全体をその面の外へ出せる深さを返す。
				std::size_t nearestAxis = 0;
				float distanceToFace =
					GetComponent(box.HalfExtents, 0) -
					std::abs(localCenter[0]);
				for (std::size_t axis = 1;
					axis < localCenter.size();
					++axis) {
					const float candidateDistance =
						GetComponent(box.HalfExtents, axis) -
						std::abs(localCenter[axis]);
					if (candidateDistance < distanceToFace) {
						distanceToFace = candidateDistance;
						nearestAxis = axis;
					}
				}

				const float directionSign =
					localCenter[nearestAxis] >= 0.0f
					? 1.0f
					: -1.0f;
				const Vector3 outward =
					box.Axis[nearestAxis] * directionSign;
				normal = -outward;
				penetrationDepth =
					sphere.Radius + distanceToFace;
				boxSurface =
					sphere.Center + outward * distanceToFace;
				sphereSurface =
					sphere.Center + outward * sphere.Radius;
			}

			contact.Self = &sphereCollider;
			contact.Other = &boxCollider;
			contact.Normal = normal;
			contact.PenetrationDepth = penetrationDepth;
			contact.ContactPoint =
				(sphereSurface + boxSurface) * 0.5f;
			return true;
		}

		bool CollisionDetector::GenerateCapsuleCapsuleContact(
			Component::CapsuleCollider& first,
			Component::CapsuleCollider& second,
			Component::ContactManifold& contact)
		{
			// 2本の中心線の最近点を球の中心とみなし、半径の合計で接触を判定する。
			if (!first.HasValidBounds() ||
				!second.HasValidBounds()) {
				return false;
			}

			const Component::BoundingCapsule& firstCapsule =
				first.GetWorldBounds();
			const Component::BoundingCapsule& secondCapsule =
				second.GetWorldBounds();
			Vector3 firstPoint;
			Vector3 secondPoint;
			ClosestPointsBetweenSegments(
				firstCapsule.PointA,
				firstCapsule.PointB,
				secondCapsule.PointA,
				secondCapsule.PointB,
				firstPoint,
				secondPoint);

			const Vector3 pointDelta =
				secondPoint - firstPoint;
			const float distanceSquared =
				pointDelta.LengthSquared();
			const float radiusSum =
				firstCapsule.Radius + secondCapsule.Radius;
			const float contactDistance =
				radiusSum + ContactTolerance;
			if (distanceSquared >
				contactDistance * contactDistance) {
				return false;
			}

			const float distance = std::sqrt(distanceSquared);
			Vector3 normal;
			if (distance > BoundsEpsilon) {
				normal = pointDelta / distance;
			}
			else {
				const Vector3 centerDelta =
					secondCapsule.Center - firstCapsule.Center;
				if (centerDelta.LengthSquared() >
					BoundsEpsilon) {
					normal = centerDelta;
					normal.Normalize();
				}
				else {
					normal = MakeFallbackNormal(firstCapsule);
				}
			}

			contact.Self = &first;
			contact.Other = &second;
			contact.Normal = normal;
			contact.PenetrationDepth =
				(std::max)(0.0f, radiusSum - distance);
			const Vector3 firstSurface =
				firstPoint + normal * firstCapsule.Radius;
			const Vector3 secondSurface =
				secondPoint - normal * secondCapsule.Radius;
			contact.ContactPoint =
				(firstSurface + secondSurface) * 0.5f;
			return true;
		}

		bool CollisionDetector::GenerateCapsuleSphereContact(
			Component::CapsuleCollider& capsuleCollider,
			Component::SphereCollider& sphereCollider,
			Component::ContactManifold& contact)
		{
			// 球中心に最も近いカプセル中心線上の点を使い、球同士と同じ形へ帰着する。
			if (!capsuleCollider.HasValidBounds() ||
				!sphereCollider.HasValidBounds()) {
				return false;
			}

			const Component::BoundingCapsule& capsule =
				capsuleCollider.GetWorldBounds();
			const Component::BoundingSphere& sphere =
				sphereCollider.GetWorldBounds();
			const Vector3 capsulePoint = ClosestPointOnSegment(
				capsule.PointA,
				capsule.PointB,
				sphere.Center);
			const Vector3 pointDelta =
				sphere.Center - capsulePoint;
			const float distanceSquared =
				pointDelta.LengthSquared();
			const float radiusSum =
				capsule.Radius + sphere.Radius;
			const float contactDistance =
				radiusSum + ContactTolerance;
			if (distanceSquared >
				contactDistance * contactDistance) {
				return false;
			}

			const float distance = std::sqrt(distanceSquared);
			const Vector3 normal = distance > BoundsEpsilon
				? pointDelta / distance
				: MakeFallbackNormal(capsule);

			contact.Self = &capsuleCollider;
			contact.Other = &sphereCollider;
			contact.Normal = normal;
			contact.PenetrationDepth =
				(std::max)(0.0f, radiusSum - distance);
			const Vector3 capsuleSurface =
				capsulePoint + normal * capsule.Radius;
			const Vector3 sphereSurface =
				sphere.Center - normal * sphere.Radius;
			contact.ContactPoint =
				(capsuleSurface + sphereSurface) * 0.5f;
			return true;
		}

		bool CollisionDetector::GenerateCapsuleBoxContact(
			Component::CapsuleCollider& capsuleCollider,
			Component::BoxCollider& boxCollider,
			Component::ContactManifold& contact)
		{
			// カプセル中心線を箱ローカルへ移し、軸に沿う箱との最近点問題として解く。
			if (!capsuleCollider.HasValidBounds() ||
				!boxCollider.HasValidBounds()) {
				return false;
			}

			const Component::BoundingCapsule& capsule =
				capsuleCollider.GetWorldBounds();
			const Component::OrientedBoundingBox& box =
				boxCollider.GetWorldBounds();
			const Vector3 localStart =
				ToBoxLocal(capsule.PointA, box);
			const Vector3 localEnd =
				ToBoxLocal(capsule.PointB, box);
			const SegmentBoxClosestPoints closest =
				ClosestPointsSegmentBox(
					localStart,
					localEnd,
					box.HalfExtents);

			const float contactDistance =
				capsule.Radius + ContactTolerance;
			if (closest.DistanceSquared >
				contactDistance * contactDistance) {
				return false;
			}

			Vector3 normal;
			float penetrationDepth = 0.0f;
			Vector3 capsuleSurface;
			Vector3 boxSurface;
			if (closest.DistanceSquared >
				BoundsEpsilon * BoundsEpsilon) {
				// 中心線が箱外なら、最近点間の方向と半径差から法線・深さを作る。
				const Vector3 segmentPoint =
					ToBoxWorld(closest.SegmentPoint, box);
				boxSurface =
					ToBoxWorld(closest.BoxPoint, box);
				const Vector3 capsuleToBox =
					boxSurface - segmentPoint;
				const float distance =
					std::sqrt(closest.DistanceSquared);
				normal = capsuleToBox / distance;
				penetrationDepth =
					(std::max)(0.0f, capsule.Radius - distance);
				capsuleSurface =
					segmentPoint + normal * capsule.Radius;
			}
			else {
				// 中心線が箱内なら、半径を含めて移動量が最小になる面から外へ押し出す。
				float minimumTranslation =
					(std::numeric_limits<float>::max)();
				std::size_t selectedAxis = 0;
				float selectedSign = 1.0f;
				for (std::size_t axis = 0; axis < 3; ++axis) {
					const float startValue =
						GetComponent(localStart, axis);
					const float endValue =
						GetComponent(localEnd, axis);
					const float minimumValue =
						(std::min)(startValue, endValue);
					const float maximumValue =
						(std::max)(startValue, endValue);
					const float extent =
						GetComponent(box.HalfExtents, axis);

					const float positiveTranslation =
						extent + capsule.Radius - minimumValue;
					if (positiveTranslation < minimumTranslation) {
						minimumTranslation = positiveTranslation;
						selectedAxis = axis;
						selectedSign = 1.0f;
					}

					const float negativeTranslation =
						extent + capsule.Radius + maximumValue;
					if (negativeTranslation < minimumTranslation) {
						minimumTranslation = negativeTranslation;
						selectedAxis = axis;
						selectedSign = -1.0f;
					}
				}

				const Vector3 outward =
					box.Axis[selectedAxis] * selectedSign;
				normal = -outward;
				penetrationDepth =
					(std::max)(0.0f, minimumTranslation);

				const Vector3 segmentPoint =
					ToBoxWorld(closest.SegmentPoint, box);
				capsuleSurface =
					segmentPoint + outward * capsule.Radius;
				Vector3 facePoint =
					ClampToBox(closest.SegmentPoint, box.HalfExtents);
				if (selectedAxis == 0) {
					facePoint.x =
						box.HalfExtents.x * selectedSign;
				}
				else if (selectedAxis == 1) {
					facePoint.y =
						box.HalfExtents.y * selectedSign;
				}
				else {
					facePoint.z =
						box.HalfExtents.z * selectedSign;
				}
				boxSurface = ToBoxWorld(facePoint, box);
			}

			contact.Self = &capsuleCollider;
			contact.Other = &boxCollider;
			contact.Normal = normal;
			contact.PenetrationDepth = penetrationDepth;
			contact.ContactPoint =
				(capsuleSurface + boxSurface) * 0.5f;
			return true;
		}
	} // namespace Collision
} // namespace Engine
