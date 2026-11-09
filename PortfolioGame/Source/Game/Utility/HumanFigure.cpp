#include "HumanFigure.h"

#include <algorithm>
#include <cmath>

namespace Game {
	namespace Utility {
		namespace HumanFigure {
			namespace {
				using Engine::Matrix4x4;
				using Engine::Vector3;
				using Engine::Resource::ModelVertex;

				// 関節の親（Rootは-1）。親は必ず自分より前に置き、1回の走査で全体の姿勢を求められるようにする。
				constexpr std::array<int, JointCount> JointParents = {
					-1,
					static_cast<int>(Joint::Root),
					static_cast<int>(Joint::Hip),
					static_cast<int>(Joint::Spine),
					static_cast<int>(Joint::Spine),
					static_cast<int>(Joint::ShoulderL),
					static_cast<int>(Joint::ElbowL),
					static_cast<int>(Joint::Spine),
					static_cast<int>(Joint::ShoulderR),
					static_cast<int>(Joint::ElbowR),
					static_cast<int>(Joint::Hip),
					static_cast<int>(Joint::ThighL),
					static_cast<int>(Joint::KneeL),
					static_cast<int>(Joint::Hip),
					static_cast<int>(Joint::ThighR),
					static_cast<int>(Joint::KneeR),
				};

				// 親の関節から見た関節の位置（授業のCHumanSkeletonのバインドポーズと同じ値）。
				const std::array<Vector3, JointCount> JointOffsets = {
					Vector3(0.0f, 0.0f, 0.0f),		// Root
					Vector3(0.0f, 0.0f, 0.0f),		// Hip
					Vector3(0.0f, 10.0f, 0.0f),		// Spine
					Vector3(0.0f, 40.0f, 0.0f),		// Head
					Vector3(-20.0f, 32.0f, 0.0f),	// ShoulderL
					Vector3(-7.0f, -22.0f, 0.0f),	// ElbowL
					Vector3(-5.0f, -17.0f, 0.0f),	// FistL
					Vector3(20.0f, 32.0f, 0.0f),	// ShoulderR
					Vector3(7.0f, -22.0f, 0.0f),	// ElbowR
					Vector3(5.0f, -17.0f, 0.0f),	// FistR
					Vector3(-9.0f, 0.0f, 0.0f),		// ThighL
					Vector3(-2.0f, -38.0f, 0.0f),	// KneeL
					Vector3(-1.0f, -34.0f, 0.0f),	// ShoeL
					Vector3(9.0f, 0.0f, 0.0f),		// ThighR
					Vector3(2.0f, -38.0f, 0.0f),	// KneeR
					Vector3(1.0f, -34.0f, 0.0f),	// ShoeR
				};

				constexpr int CapsuleDivisionsAround = 16;
				constexpr int CapsuleDivisionsCap = 8;	// 半球2つ分の分割（偶数）
				constexpr int CapsuleDivisionsSide = 4;
				constexpr int DiscDivisions = 24;

				// バインド姿勢での関節の位置（親の位置の和）。
				Vector3 GetBindPosition(int joint) noexcept
				{
					Vector3 position = Vector3::Zero;
					for (int current = joint; current >= 0; current = JointParents[static_cast<std::size_t>(current)]) {
						position += JointOffsets[static_cast<std::size_t>(current)];
					}
					return position;
				}

				// 三角形の向きを、外向きの法線に合わせて時計回り（表）にそろえて追加する。
				void AddTriangle(
					const std::vector<ModelVertex>& vertices, std::vector<uint32_t>& indices,
					uint32_t a, uint32_t b, uint32_t c)
				{
					const Vector3 faceNormal = (vertices[b].Position - vertices[a].Position).Cross(
						vertices[c].Position - vertices[a].Position);
					const Vector3 outward = vertices[a].Normal + vertices[b].Normal + vertices[c].Normal;
					if (faceNormal.Dot(outward) < 0.0f) {
						std::swap(b, c);
					}
					indices.push_back(a);
					indices.push_back(b);
					indices.push_back(c);
				}

				// 授業のCHumanMesh::AddCapsuleと同じ配置の決め方のカプセル。Y方向に伸ばし、X軸→Z軸の順に回して置く。
				PartDefinition MakeCapsule(
					const char* name, Joint bone, Role role,
					float radius, float cylinderHeight, const Vector3& center, float rotZDegrees, float rotXDegrees)
				{
					PartDefinition part;
					part.Name = name;
					part.Bone = bone;
					part.ColorRole = role;
					const Matrix4x4 placement =
						Matrix4x4::CreateRotationX(DirectX::XMConvertToRadians(rotXDegrees)) *
						Matrix4x4::CreateRotationZ(DirectX::XMConvertToRadians(rotZDegrees)) *
						Matrix4x4::CreateTranslation(center);
					const float halfHeight = cylinderHeight * 0.5f;
					const int halfCap = CapsuleDivisionsCap / 2;

					// 上から下へ、輪を順に並べる（上の半球 → 円柱の側面 → 下の半球）。
					std::vector<std::pair<float, float>> rings;	// (輪の半径を決める角度, 中心のY)
					for (int i = 0; i <= halfCap; ++i) {
						rings.push_back({ Engine::PI * 0.5f * i / halfCap, halfHeight });
					}
					for (int i = 1; i < CapsuleDivisionsSide; ++i) {
						rings.push_back({ Engine::PI * 0.5f, halfHeight - cylinderHeight * i / CapsuleDivisionsSide });
					}
					for (int i = 0; i <= halfCap; ++i) {
						rings.push_back({ Engine::PI * 0.5f + Engine::PI * 0.5f * i / halfCap, -halfHeight });
					}
					for (const auto& [elevation, baseY] : rings) {
						const float ringRadius = radius * std::sin(elevation);
						const float capY = radius * std::cos(elevation);
						for (int j = 0; j <= CapsuleDivisionsAround; ++j) {
							const float azimuth = 2.0f * Engine::PI * j / CapsuleDivisionsAround;
							const Vector3 local(ringRadius * std::cos(azimuth), baseY + capY, ringRadius * std::sin(azimuth));
							const Vector3 normal(std::sin(elevation) * std::cos(azimuth), std::cos(elevation), std::sin(elevation) * std::sin(azimuth));
							ModelVertex vertex;
							vertex.Position = Vector3::Transform(local, placement);
							vertex.Normal = Vector3::TransformNormal(normal, placement);
							vertex.Normal.Normalize();
							part.Vertices.push_back(vertex);
						}
					}
					const uint32_t ringVertices = CapsuleDivisionsAround + 1;
					for (uint32_t ring = 0; ring + 1 < rings.size(); ++ring) {
						for (uint32_t j = 0; j < CapsuleDivisionsAround; ++j) {
							const uint32_t a = ring * ringVertices + j;
							const uint32_t b = a + 1;
							const uint32_t c = a + ringVertices;
							const uint32_t d = c + 1;
							AddTriangle(part.Vertices, part.Indices, a, b, d);
							AddTriangle(part.Vertices, part.Indices, a, d, c);
						}
					}
					// 極の縮退した三角形（面積0）は描かれないだけなので、そのままにする。
					return part;
				}

				// 軸に沿った箱。中心と大きさで置く。
				PartDefinition MakeBox(const char* name, Joint bone, Role role, const Vector3& center, const Vector3& size)
				{
					PartDefinition part;
					part.Name = name;
					part.Bone = bone;
					part.ColorRole = role;
					const Vector3 half = size * 0.5f;
					const std::array<Vector3, 6> normals = {
						Vector3::UnitX, -Vector3::UnitX, Vector3::UnitY, -Vector3::UnitY, Vector3::UnitZ, -Vector3::UnitZ };
					for (const Vector3& normal : normals) {
						// 面の法線に直交する2軸で、四隅を作る。
						const Vector3 u = std::abs(normal.y) > 0.5f ? Vector3::UnitX : Vector3::UnitY;
						const Vector3 v = normal.Cross(u);
						const uint32_t start = static_cast<uint32_t>(part.Vertices.size());
						for (const auto& [su, sv] : { std::pair{ -1.0f, -1.0f }, std::pair{ 1.0f, -1.0f }, std::pair{ 1.0f, 1.0f }, std::pair{ -1.0f, 1.0f } }) {
							ModelVertex vertex;
							vertex.Position = center + (normal + u * su + v * sv) * half;
							vertex.Normal = normal;
							part.Vertices.push_back(vertex);
						}
						AddTriangle(part.Vertices, part.Indices, start, start + 1, start + 2);
						AddTriangle(part.Vertices, part.Indices, start, start + 2, start + 3);
					}
					return part;
				}
			}

			std::vector<PartDefinition> CreateBodyParts()
			{
				// 授業のCHumanMesh::Initと同じ15個のカプセル（バインドポーズはAポーズ）。
				std::vector<PartDefinition> parts;
				parts.push_back(MakeCapsule("頭", Joint::Head, Role::Skin, 15.0f, 5.0f, Vector3(0.0f, 65.0f, 0.0f), 0.0f, 0.0f));
				parts.push_back(MakeCapsule("胴", Joint::Spine, Role::Torso, 18.0f, 28.0f, Vector3(0.0f, 30.0f, 0.0f), 0.0f, 0.0f));
				parts.push_back(MakeCapsule("腰", Joint::Hip, Role::Pelvis, 16.0f, 10.0f, Vector3(0.0f, 8.0f, 0.0f), 0.0f, 0.0f));
				parts.push_back(MakeCapsule("左上腕", Joint::ShoulderL, Role::Arm, 7.0f, 22.0f, Vector3(-23.5f, 31.0f, 0.0f), -18.0f, 0.0f));
				parts.push_back(MakeCapsule("右上腕", Joint::ShoulderR, Role::Arm, 7.0f, 22.0f, Vector3(23.5f, 31.0f, 0.0f), 18.0f, 0.0f));
				parts.push_back(MakeCapsule("左前腕", Joint::ElbowL, Role::Arm, 6.0f, 14.0f, Vector3(-29.5f, 11.0f, 0.0f), -16.0f, 0.0f));
				parts.push_back(MakeCapsule("右前腕", Joint::ElbowR, Role::Arm, 6.0f, 14.0f, Vector3(29.5f, 11.0f, 0.0f), 16.0f, 0.0f));
				parts.push_back(MakeCapsule("左こぶし", Joint::FistL, Role::Hand, 6.5f, 2.0f, Vector3(-33.0f, -1.0f, 0.0f), -16.0f, 0.0f));
				parts.push_back(MakeCapsule("右こぶし", Joint::FistR, Role::Hand, 6.5f, 2.0f, Vector3(33.0f, -1.0f, 0.0f), 16.0f, 0.0f));
				parts.push_back(MakeCapsule("左もも", Joint::ThighL, Role::Leg, 9.0f, 24.0f, Vector3(-10.0f, -19.0f, 0.0f), -3.0f, 0.0f));
				parts.push_back(MakeCapsule("右もも", Joint::ThighR, Role::Leg, 9.0f, 24.0f, Vector3(10.0f, -19.0f, 0.0f), 3.0f, 0.0f));
				parts.push_back(MakeCapsule("左すね", Joint::KneeL, Role::Leg, 7.0f, 22.0f, Vector3(-11.5f, -54.0f, 0.0f), -2.0f, 0.0f));
				parts.push_back(MakeCapsule("右すね", Joint::KneeR, Role::Leg, 7.0f, 22.0f, Vector3(11.5f, -54.0f, 0.0f), 2.0f, 0.0f));
				parts.push_back(MakeCapsule("左靴", Joint::ShoeL, Role::Foot, 6.0f, 10.0f, Vector3(-12.0f, -78.0f, 4.0f), 0.0f, 90.0f));
				parts.push_back(MakeCapsule("右靴", Joint::ShoeR, Role::Foot, 6.0f, 10.0f, Vector3(12.0f, -78.0f, 4.0f), 0.0f, 90.0f));
				return parts;
			}

			std::vector<PartDefinition> CreateGoggleParts()
			{
				// 頭巾から出ている顔（横に寝かせた平たいカプセル）と、目の高さで顔を横切る帯を、頭の前へ少し出して付ける。
				std::vector<PartDefinition> parts;
				parts.push_back(MakeCapsule("顔", Joint::Head, Role::Face, 8.5f, 6.0f, Vector3(0.0f, 63.0f, 8.5f), 90.0f, 0.0f));
				parts.push_back(MakeCapsule("ゴーグル", Joint::Head, Role::Accent, 4.5f, 18.0f, Vector3(0.0f, 68.0f, 11.5f), 90.0f, 0.0f));
				return parts;
			}

			std::vector<PartDefinition> CreateOniParts()
			{
				// 頭の上に外へ開いた2本の角、顔の前に横長の光る目。
				std::vector<PartDefinition> parts;
				parts.push_back(MakeCapsule("左の角", Joint::Head, Role::Horn, 3.0f, 9.0f, Vector3(-8.0f, 82.0f, 2.0f), 25.0f, 0.0f));
				parts.push_back(MakeCapsule("右の角", Joint::Head, Role::Horn, 3.0f, 9.0f, Vector3(8.0f, 82.0f, 2.0f), -25.0f, 0.0f));
				parts.push_back(MakeCapsule("目", Joint::Head, Role::Eyes, 3.0f, 14.0f, Vector3(0.0f, 68.0f, 12.5f), 90.0f, 0.0f));
				return parts;
			}

			PartDefinition CreateTranquilizerPart()
			{
				// 右こぶしから下（腕の先の向き）へ伸びる細長い箱。腕を前へ伸ばすと銃身が前を向く。
				const Vector3 fist = GetBindPosition(static_cast<int>(Joint::FistR));
				return MakeBox("麻酔銃", Joint::FistR, Role::Weapon, fist + Vector3(0.0f, -10.0f, 0.0f), Vector3(5.0f, 22.0f, 7.0f));
			}

			PartDefinition CreateShadowDisc(float radius)
			{
				PartDefinition part;
				part.Name = "影";
				part.Bone = Joint::Root;
				part.ColorRole = Role::Torso;
				ModelVertex center;
				center.Normal = Vector3::UnitY;
				part.Vertices.push_back(center);
				for (int i = 0; i <= DiscDivisions; ++i) {
					const float angle = 2.0f * Engine::PI * i / DiscDivisions;
					ModelVertex vertex;
					vertex.Position = Vector3(radius * std::cos(angle), 0.0f, radius * std::sin(angle));
					vertex.Normal = Vector3::UnitY;
					part.Vertices.push_back(vertex);
				}
				for (uint32_t i = 1; i <= DiscDivisions; ++i) {
					AddTriangle(part.Vertices, part.Indices, 0, i, i + 1);
				}
				return part;
			}

			void ComputeSkinMatrices(const Pose& pose, std::array<Matrix4x4, JointCount>& out)
			{
				// 関節の回転は関節の位置を中心に掛ける。バインド姿勢の頂点を関節の位置へ戻してから回し、親へつなぐ。
				std::array<Matrix4x4, JointCount> global{};
				for (int joint = 0; joint < JointCount; ++joint) {
					const Vector3& rotation = pose.Rotations[static_cast<std::size_t>(joint)];
					Vector3 offset = JointOffsets[static_cast<std::size_t>(joint)];
					if (joint == static_cast<int>(Joint::Root)) {
						offset.y += pose.HipHeight;
					}
					const Matrix4x4 local =
						Matrix4x4::CreateFromYawPitchRoll(rotation.y, rotation.x, rotation.z) *
						Matrix4x4::CreateTranslation(offset);
					const int parent = JointParents[static_cast<std::size_t>(joint)];
					global[static_cast<std::size_t>(joint)] = parent < 0
						? local
						: local * global[static_cast<std::size_t>(parent)];
					out[static_cast<std::size_t>(joint)] =
						Matrix4x4::CreateTranslation(-GetBindPosition(joint)) * global[static_cast<std::size_t>(joint)];
				}
			}

			float ComputeGroundedHipHeight(const Pose& pose) noexcept
			{
				// ももを角度a、ひざをkだけ回すと、すねは鉛直から(a+k)傾く。低い方の足の裏が床に着く高さにする。
				// ももを横（Z）へ開いた分だけ、脚全体の高さが縮む。
				const auto legHeight = [&](Joint thigh, Joint knee) {
					const float a = pose.Rotations[static_cast<std::size_t>(thigh)].x;
					const float side = pose.Rotations[static_cast<std::size_t>(thigh)].z;
					const float k = pose.Rotations[static_cast<std::size_t>(knee)].x;
					return (ThighLength * std::cos(a) + ShinLength * std::cos(a + k)) * std::cos(side) + AnkleToSole;
				};
				return (std::max)(legHeight(Joint::ThighL, Joint::KneeL), legHeight(Joint::ThighR, Joint::KneeR));
			}

			Vector3 GetHeadTopPoint() noexcept
			{
				return Vector3(0.0f, HeadTopAboveHip, 0.0f);
			}

			Vector3 GetSolePoint(bool left) noexcept
			{
				return Vector3(left ? -12.0f : 12.0f, -StandingHipHeight, 4.0f);
			}
		} // namespace HumanFigure
	} // namespace Utility
} // namespace Game
