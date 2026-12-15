//! @file Minimap.cpp
//! @brief Minimapコンポーネントの実装

#include "Minimap.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "../EnemyFootsteps/EnemyFootsteps.h"
#include "../HidingSpot/HidingSpot.h"
#include "../PlayerCamera/PlayerCamera.h"
#include "../StageFlow/StageFlow.h"
#include "../../Core/GamePause.h"
#include "../../Utility/ScreenProjection/ScreenProjection.h"
#include "../../../Engine/Component/Collider/BoxCollider/BoxCollider.h"
#include "../../../Engine/Component/Collider/Collider.h"
#include "../../../Engine/Component/Collider/LayerMask.h"
#include "../../../Engine/Component/Transform/Transform.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Manager/ColliderManager/ColliderManager.h"
#include "../../../Engine/Utility/GameUI/GameUI.h"

namespace Game {
	namespace Component {
		namespace {
			//! 画面の左上の角から円の縁まで（大きさと位置は、画面高720pxでの値）。
			constexpr float MapMargin = 22.0f;
			constexpr float MapRadius = 72.0f;			//!< 円の半径
			//! 円の縁に当たる、Playerからの世界の距離（Enemyの足音が届く距離より少し広く）。
			constexpr float MapWorldRadius = 700.0f;
			constexpr float ClipInset = 2.0f;			//!< 壁を切る円を、外枠の線にかからないよう内側へ寄せる量
			constexpr int ClipSegments = 48;			//!< 壁を切る円の角の数
			constexpr int CircleSegments = 72;			//!< 下地・輪の角の数
			constexpr float GridSpacing = 200.0f;		//!< 方眼の間隔（世界の距離）
			constexpr float EdgeFadeStart = 0.68f;		//!< 縁へ向けて地図を薄くし始める、半径に対する割合
			constexpr float EnemyDotRadius = 3.8f;		//!< Enemyの点の半径
			constexpr float EnemyGlowRadius = 7.0f;		//!< Enemyの点の周りのにじみの半径
			constexpr float FadeInSeconds = 0.35f;		//!< Enemyの点が現れきるまで
			constexpr float FadeOutSeconds = 0.8f;		//!< Enemyの点が消えきるまで
			constexpr float HidingSpotHalfSize = 3.5f;	//!< 隠れ場所の四角の半分の大きさ
			constexpr float GoalMarkSize = 4.5f;		//!< 目標地点の菱形の、中心から角までの大きさ
			constexpr float GoalPulseSeconds = 1.6f;	//!< 目標地点の輪が1回脈打つ秒数
			constexpr float PlayerArrowLength = 8.0f;	//!< 三角の先から中心まで
			constexpr float PlayerArrowWidth = 5.5f;	//!< 三角の後ろの半分の幅
			constexpr float ViewConeLength = 0.62f;		//!< 視界の扇の長さ（半径に対する割合）
			constexpr float ViewConeHalfAngle = 0.62f;	//!< 視界の扇の半分の角度（ラジアン）
			constexpr float NorthFontSize = 11.0f;		//!< 北の「N」の字の大きさ

			//! 円の下の影の色。
			//! @detail 色は、暗いガラスの円に琥珀色の縁。壁は明るい灰、隠れ場所は青、目標地点は緑、Enemyは赤。
			constexpr ImU32 ShadowColor = IM_COL32(0, 0, 0, 70);
			constexpr ImU32 CenterColor = IM_COL32(20, 25, 30, 190);		//!< 下地の、中心の色
			constexpr ImU32 EdgeColor = IM_COL32(6, 8, 10, 228);			//!< 下地の、縁の色
			constexpr ImU32 EdgeFadeClear = IM_COL32(6, 8, 10, 0);			//!< 縁へ溶かす輪の、内側の色（透明）
			constexpr ImU32 GridColor = IM_COL32(150, 190, 210, 16);		//!< 方眼の色
			constexpr ImU32 RangeRingColor = IM_COL32(239, 159, 39, 55);	//!< 足音が届く範囲の輪の色
			constexpr ImU32 RimDarkColor = IM_COL32(0, 0, 0, 160);			//!< 縁取りの、黒い太線の色
			constexpr ImU32 RimColor = IM_COL32(239, 159, 39, 190);			//!< 縁取りの、琥珀の線の色（「N」の字も）
			constexpr ImU32 InnerRimColor = IM_COL32(239, 159, 39, 40);		//!< 縁取りの内側の、薄い輪の色
			constexpr ImU32 MinorTickColor = IM_COL32(220, 225, 230, 70);	//!< 方位の短い目盛りの色
			constexpr ImU32 MajorTickColor = IM_COL32(239, 159, 39, 200);	//!< 東西南北の長い目盛りの色
			constexpr ImU32 WallColor = IM_COL32(196, 203, 210, 205);		//!< 壁の色
			constexpr ImU32 HidingSpotColor = IM_COL32(95, 170, 215, 235);	//!< 隠れ場所の四角の色
			constexpr ImU32 HidingSpotEdgeColor = IM_COL32(190, 230, 255, 200);	//!< 隠れ場所の四角の縁の色
			constexpr ImU32 GoalColor = IM_COL32(110, 225, 150, 245);		//!< 目標地点の色
			constexpr ImU32 PlayerColor = IM_COL32(255, 176, 56, 255);		//!< Playerの矢印の色
			constexpr ImU32 ViewConeColor = IM_COL32(255, 176, 56, 72);		//!< 視界の扇の、中心の色
			constexpr ImU32 ViewConeClear = IM_COL32(255, 176, 56, 0);		//!< 視界の扇の、先の色（透明）
			constexpr ImU32 OutlineColor = IM_COL32(0, 0, 0, 210);			//!< 矢印・印・点の縁取りの色
			constexpr ImU32 NorthBadgeColor = IM_COL32(8, 10, 12, 220);		//!< 北の「N」の後ろの丸の色

			//----------------------------------------------------------------------------
			//! 色の不透明度にfactorを掛ける。
			//! @param [in] color  元の色
			//! @param [in] factor 不透明度に掛ける値（0～1に収める）
			//! @return 不透明度を変えた色
			//----------------------------------------------------------------------------
			ImU32 Fade(ImU32 color, float factor) noexcept
			{
				const float alpha = static_cast<float>((color >> IM_COL32_A_SHIFT) & 0xFF) * std::clamp(factor, 0.0f, 1.0f);
				return (color & ~IM_COL32_A_MASK) | (static_cast<ImU32>(alpha + 0.5f) << IM_COL32_A_SHIFT);
			}

			//----------------------------------------------------------------------------
			//! 円の上の、角度angleの点を返す。
			//! @param [in] center 円の中心（画面の座標）
			//! @param [in] radius 円の半径
			//! @param [in] angle  画面の角度（ラジアン。+Xから、下向きがYの画面で時計回り）
			//! @return 円の上の点
			//----------------------------------------------------------------------------
			ImVec2 OnCircle(const ImVec2& center, float radius, float angle) noexcept
			{
				return ImVec2(center.x + std::cos(angle) * radius, center.y + std::sin(angle) * radius);
			}

			//----------------------------------------------------------------------------
			//! 中心から縁へ色の変わる円を描く。
			//! @param [in,out] drawList   描き込む先
			//! @param [in]     center     中心
			//! @param [in]     radius     半径
			//! @param [in]     innerColor 中心の色
			//! @param [in]     outerColor 縁の色
			//! @param [in]     segments   円の角の数
			//----------------------------------------------------------------------------
			void AddRadialDisc(ImDrawList& drawList, const ImVec2& center, float radius, ImU32 innerColor, ImU32 outerColor, int segments)
			{
				const ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
				drawList.PrimReserve(segments * 3, segments + 1);
				const unsigned int base = drawList._VtxCurrentIdx;
				drawList.PrimWriteVtx(center, uv, innerColor);
				for (int index = 0; index < segments; ++index) {
					drawList.PrimWriteVtx(OnCircle(center, radius, DirectX::XM_2PI * index / segments), uv, outerColor);
				}
				for (int index = 0; index < segments; ++index) {
					drawList.PrimWriteIdx(static_cast<ImDrawIdx>(base));
					drawList.PrimWriteIdx(static_cast<ImDrawIdx>(base + 1 + index));
					drawList.PrimWriteIdx(static_cast<ImDrawIdx>(base + 1 + (index + 1) % segments));
				}
			}

			//----------------------------------------------------------------------------
			//! 内側の半径から外側の半径へ色の変わる輪を描く。
			//! @param [in,out] drawList    描き込む先
			//! @param [in]     center      中心
			//! @param [in]     innerRadius 内側の半径
			//! @param [in]     outerRadius 外側の半径
			//! @param [in]     innerColor  内側の色
			//! @param [in]     outerColor  外側の色
			//! @param [in]     segments    輪の角の数
			//----------------------------------------------------------------------------
			void AddRadialRing(ImDrawList& drawList, const ImVec2& center, float innerRadius, float outerRadius,
				ImU32 innerColor, ImU32 outerColor, int segments)
			{
				const ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
				drawList.PrimReserve(segments * 6, segments * 2);
				const unsigned int base = drawList._VtxCurrentIdx;
				for (int index = 0; index < segments; ++index) {
					const float angle = DirectX::XM_2PI * index / segments;
					drawList.PrimWriteVtx(OnCircle(center, innerRadius, angle), uv, innerColor);
					drawList.PrimWriteVtx(OnCircle(center, outerRadius, angle), uv, outerColor);
				}
				for (int index = 0; index < segments; ++index) {
					const unsigned int inner = base + index * 2;
					const unsigned int next = base + ((index + 1) % segments) * 2;
					drawList.PrimWriteIdx(static_cast<ImDrawIdx>(inner));
					drawList.PrimWriteIdx(static_cast<ImDrawIdx>(inner + 1));
					drawList.PrimWriteIdx(static_cast<ImDrawIdx>(next + 1));
					drawList.PrimWriteIdx(static_cast<ImDrawIdx>(inner));
					drawList.PrimWriteIdx(static_cast<ImDrawIdx>(next + 1));
					drawList.PrimWriteIdx(static_cast<ImDrawIdx>(next));
				}
			}

			//----------------------------------------------------------------------------
			//! 中心から扇の先へ色の変わる扇を描く。
			//! @param [in,out] drawList  描き込む先
			//! @param [in]     center    扇の要の位置
			//! @param [in]     angle     扇の真ん中の向き（画面の角度。ラジアン）
			//! @param [in]     halfAngle 扇の半分の角度（ラジアン）
			//! @param [in]     length    扇の長さ
			//! @param [in]     nearColor 要の色
			//! @param [in]     farColor  扇の先の色
			//! @param [in]     segments  扇の弧の分割数
			//----------------------------------------------------------------------------
			void AddGradientWedge(ImDrawList& drawList, const ImVec2& center, float angle, float halfAngle, float length,
				ImU32 nearColor, ImU32 farColor, int segments)
			{
				const ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
				drawList.PrimReserve(segments * 3, segments + 2);
				const unsigned int base = drawList._VtxCurrentIdx;
				drawList.PrimWriteVtx(center, uv, nearColor);
				for (int index = 0; index <= segments; ++index) {
					const float t = static_cast<float>(index) / segments;
					drawList.PrimWriteVtx(OnCircle(center, length, angle - halfAngle + 2.0f * halfAngle * t), uv, farColor);
				}
				for (int index = 0; index < segments; ++index) {
					drawList.PrimWriteIdx(static_cast<ImDrawIdx>(base));
					drawList.PrimWriteIdx(static_cast<ImDrawIdx>(base + 1 + index));
					drawList.PrimWriteIdx(static_cast<ImDrawIdx>(base + 2 + index));
				}
			}

			//----------------------------------------------------------------------------
			//! originからaへの向きと、originからbへの向きの外積（2次元）を返す。
			//! @param [in] origin 基準の点
			//! @param [in] a      1つ目の点
			//! @param [in] b      2つ目の点
			//! @return 外積。画面の座標（下向きがY）で、aからbが時計回りなら正
			//----------------------------------------------------------------------------
			float Cross(const ImVec2& origin, const ImVec2& a, const ImVec2& b) noexcept
			{
				return (a.x - origin.x) * (b.y - origin.y) - (a.y - origin.y) * (b.x - origin.x);
			}

			//----------------------------------------------------------------------------
			//! 多角形の、向き付きの面積の2倍を返す。
			//! @param [in] polygon 多角形の頂点（順に並べた物）
			//! @return 面積の2倍。画面の座標（下向きがY）で時計回りなら正
			//----------------------------------------------------------------------------
			float SignedArea(const std::vector<ImVec2>& polygon) noexcept
			{
				float area = 0.0f;
				for (std::size_t index = 0; index < polygon.size(); ++index) {
					const ImVec2& a = polygon[index];
					const ImVec2& b = polygon[(index + 1) % polygon.size()];
					area += a.x * b.y - b.x * a.y;
				}
				return area;
			}

			//----------------------------------------------------------------------------
			//! 凸多角形subjectを、時計回りの凸多角形clipの内側だけへ切る（Sutherland–Hodgman）。
			//! @param [in] subject 切る凸多角形
			//! @param [in] clip    切る形（時計回りの凸多角形）
			//! @return 切った後の多角形。clipの外にある時は空
			//----------------------------------------------------------------------------
			std::vector<ImVec2> ClipConvex(std::vector<ImVec2> subject, const std::vector<ImVec2>& clip)
			{
				for (std::size_t edge = 0; edge < clip.size() && !subject.empty(); ++edge) {
					const ImVec2& a = clip[edge];
					const ImVec2& b = clip[(edge + 1) % clip.size()];
					std::vector<ImVec2> output;
					output.reserve(subject.size() + 1);
					for (std::size_t index = 0; index < subject.size(); ++index) {
						const ImVec2& current = subject[index];
						const ImVec2& next = subject[(index + 1) % subject.size()];
						const float currentSide = Cross(a, b, current);
						const float nextSide = Cross(a, b, next);
						if (currentSide >= 0.0f) {
							output.push_back(current);
						}
						if ((currentSide >= 0.0f) != (nextSide >= 0.0f)) {
							const float ratio = currentSide / (currentSide - nextSide);
							output.emplace_back(current.x + (next.x - current.x) * ratio, current.y + (next.y - current.y) * ratio);
						}
					}
					subject = std::move(output);
				}
				return subject;
			}

			//----------------------------------------------------------------------------
			//! 直線（pointを通りdirectionの向き）のうち、円の内側の部分を求める。
			//! @param [in]  center    円の中心
			//! @param [in]  radius    円の半径
			//! @param [in]  point     直線が通る点
			//! @param [in]  direction 直線の向き（長さは問わない）
			//! @param [out] outStart  円の内側の部分の始まり
			//! @param [out] outEnd    円の内側の部分の終わり
			//! @retval true  円の内側の部分がある
			//! @retval false 円と交わらない・接するだけ・向きの長さが0
			//----------------------------------------------------------------------------
			bool ClipLineToCircle(const ImVec2& center, float radius, const ImVec2& point, const ImVec2& direction,
				ImVec2& outStart, ImVec2& outEnd) noexcept
			{
				const float ox = point.x - center.x;
				const float oy = point.y - center.y;
				const float a = direction.x * direction.x + direction.y * direction.y;
				const float b = ox * direction.x + oy * direction.y;
				const float c = ox * ox + oy * oy - radius * radius;
				const float discriminant = b * b - a * c;
				if (!(a > 0.0f) || discriminant <= 0.0f) {
					return false;
				}
				const float root = std::sqrt(discriminant);
				const float t0 = (-b - root) / a;
				const float t1 = (-b + root) / a;
				outStart = ImVec2(point.x + direction.x * t0, point.y + direction.y * t0);
				outEnd = ImVec2(point.x + direction.x * t1, point.y + direction.y * t1);
				return true;
			}

			//----------------------------------------------------------------------------
			//! 中心からradiusより外の点を、縁へ寄せる。
			//! @param [in] center 円の中心
			//! @param [in] point  寄せる点
			//! @param [in] radius 円の半径
			//! @return 寄せた点。円の内の点と中心そのものは、そのまま返す
			//----------------------------------------------------------------------------
			ImVec2 ClampToRadius(const ImVec2& center, const ImVec2& point, float radius) noexcept
			{
				const float dx = point.x - center.x;
				const float dy = point.y - center.y;
				const float length = std::sqrt(dx * dx + dy * dy);
				if (length <= radius || !(length > 0.0f)) {
					return point;
				}
				return ImVec2(center.x + dx * (radius / length), center.y + dy * (radius / length));
			}

			//----------------------------------------------------------------------------
			//! 後ろに切れ込みのある矢印（先がdirectionの向き）を、黒い縁取り付きで描く。
			//! @param [in,out] drawList         描き込む先
			//! @param [in]     center           矢印の中心
			//! @param [in]     direction        矢印の先の向き（長さ1）
			//! @param [in]     length           中心から先までの長さ
			//! @param [in]     width            後ろの半分の幅
			//! @param [in]     color            塗りの色
			//! @param [in]     outlineThickness 縁取りの太さ
			//----------------------------------------------------------------------------
			void AddArrow(ImDrawList& drawList, const ImVec2& center, const Engine::Vector2& direction, float length, float width,
				ImU32 color, float outlineThickness)
			{
				const Engine::Vector2 side(-direction.y, direction.x);
				const ImVec2 tip(center.x + direction.x * length, center.y + direction.y * length);
				const ImVec2 notch(center.x - direction.x * length * 0.35f, center.y - direction.y * length * 0.35f);
				const ImVec2 backLeft(center.x - direction.x * length * 0.8f + side.x * width, center.y - direction.y * length * 0.8f + side.y * width);
				const ImVec2 backRight(center.x - direction.x * length * 0.8f - side.x * width, center.y - direction.y * length * 0.8f - side.y * width);
				const ImVec2 arrow[] = { tip, backLeft, notch, backRight };
				drawList.AddPolyline(arrow, 4, OutlineColor, ImDrawFlags_Closed, outlineThickness);
				// 切れ込みのある形は凸でないので、2つの三角に分けて塗る。
				drawList.AddTriangleFilled(tip, backLeft, notch, color);
				drawList.AddTriangleFilled(tip, notch, backRight, color);
			}
		}

		//----------------------------------------------------------------------------
		//! 地図に出す物を受け取って作る。
		//! @detail enemiesの中のnullptrは飛ばし、残りの順に点を作る（GetEnemyMarkAlphaの番号はこの順）。
		//----------------------------------------------------------------------------
		Minimap::Minimap(const Engine::Component::Transform* player, const PlayerCamera* camera, const StageFlow* flow,
			const Engine::Vector3& goalCenter, const std::vector<const EnemyFootsteps*>& enemies) noexcept
			: m_player(player),
			m_camera(camera),
			m_flow(flow),
			m_goalCenter(goalCenter)
		{
			for (const EnemyFootsteps* footsteps : enemies) {
				if (!footsteps) {
					continue;
				}
				EnemyMark mark;
				mark.Footsteps = footsteps;
				m_enemies.push_back(mark);
			}
		}

		//----------------------------------------------------------------------------
		//! 描画の関数をGameUIへ登録する。
		//! @detail PlayerのTransformかカメラが無ければ、このコンポーネントを止める。
		//----------------------------------------------------------------------------
		void Minimap::Init()
		{
			if (!m_player || !m_camera) {
				SetActive(false);
				return;
			}
			// ゲームUIへ登録し、毎フレーム描いてもらう。
			m_uiFunctionId = Engine::GameUI::Register(
				[this]() {
					DrawOverlay();
				});
		}

		//----------------------------------------------------------------------------
		//! Enemyの点のフェードと、目標地点の脈打ちの時間を進める。
		//! @detail 一時停止の間は呼ばれないので止まる。
		//----------------------------------------------------------------------------
		void Minimap::Update(float deltaTime)
		{
			if (!m_player || !(deltaTime > 0.0f)) {
				return;
			}
			m_time += deltaTime;
			const Engine::Vector3 playerPosition = m_player->GetPosition();
			for (EnemyMark& mark : m_enemies) {
				// 足音が届く距離にいる起きているEnemyへ向けて濃く、外れたら薄くする。
				const bool isAudible = mark.Footsteps->IsAudibleFrom(playerPosition);
				if (isAudible) {
					mark.Alpha = (std::min)(1.0f, mark.Alpha + deltaTime / FadeInSeconds);
				}
				else {
					mark.Alpha = (std::max)(0.0f, mark.Alpha - deltaTime / FadeOutSeconds);
				}
			}
		}

		//----------------------------------------------------------------------------
		//! GameUIへの登録を外し、参照と点を手放す。
		//----------------------------------------------------------------------------
		void Minimap::Uninit()
		{
			// リトライやScene終了時に古いthisを呼ばないよう、破棄前に登録を解除する。
			Engine::GameUI::Unregister(m_uiFunctionId);
			m_uiFunctionId = Engine::InvalidGameUIFunctionId;
			m_player = nullptr;
			m_camera = nullptr;
			m_flow = nullptr;
			m_enemies.clear();
		}

		//----------------------------------------------------------------------------
		//! 世界の水平な差（X・Z）を、カメラの左右角viewYawで回し、地図の上の向きへ直す。
		//----------------------------------------------------------------------------
		Engine::Vector2 Minimap::ToMapDirection(float deltaX, float deltaZ, float viewYaw) noexcept
		{
			// カメラの前（sin v, cos v）を上、右（cos v, -sin v）を右にする。画面は下向きがYなので、前は -Y。
			const float sine = std::sin(viewYaw);
			const float cosine = std::cos(viewYaw);
			return Engine::Vector2(deltaX * cosine - deltaZ * sine, -(deltaX * sine + deltaZ * cosine));
		}

		//----------------------------------------------------------------------------
		//! Enemyの点の濃さを返す。自己検証用。
		//----------------------------------------------------------------------------
		float Minimap::GetEnemyMarkAlpha(std::size_t index) const noexcept
		{
			return index < m_enemies.size() ? m_enemies[index].Alpha : 0.0f;
		}

		//----------------------------------------------------------------------------
		//! ミニマップを描く。
		//! @detail GameUIから呼ばれる。下地 → 方眼 → 壁と隠れ場所 → 足音が届く範囲の輪 → 縁の溶かし → 目標地点 →
		//! 縁取りと方位 → Enemyの点 → Playerの視界と矢印、の順に重ねる。
		//! 一時停止の間と、決着した後は描かない。
		//----------------------------------------------------------------------------
		void Minimap::DrawOverlay()
		{
			if (!m_player || !m_camera || !IsActive() || GamePause::IsPaused() || (m_flow && m_flow->IsFinished())) {
				return;
			}
			ImDrawList* drawList = ImGui::GetBackgroundDrawList();
			const ImGuiViewport* viewport = ImGui::GetMainViewport();
			if (!drawList || !viewport) {
				return;
			}

			const float scale = Utility::GetUiScale();
			const float radius = MapRadius * scale;
			const ImVec2 center(viewport->Pos.x + (MapMargin + MapRadius) * scale, viewport->Pos.y + (MapMargin + MapRadius) * scale);
			const float clipRadius = radius - ClipInset * scale;
			const float pixelsPerUnit = radius / MapWorldRadius;
			const float viewYaw = m_camera->GetViewYaw();
			const Engine::Vector3 playerPosition = m_player->GetPosition();
			const auto toScreen = [&](float worldX, float worldZ) {
				const Engine::Vector2 direction = ToMapDirection(worldX - playerPosition.x, worldZ - playerPosition.z, viewYaw);
				return ImVec2(center.x + direction.x * pixelsPerUnit, center.y + direction.y * pixelsPerUnit);
			};

			// 影と、中心が少し明るい暗いガラスの円。
			drawList->AddCircleFilled(center, radius + 4.0f * scale, ShadowColor, CircleSegments);
			drawList->AddCircleFilled(center, radius + 2.0f * scale, ShadowColor, CircleSegments);
			AddRadialDisc(*drawList, center, radius, CenterColor, EdgeColor, CircleSegments);

			// 方眼。世界の X・Z の線を、地図と一緒に回して描く。
			{
				const Engine::Vector2 alongZ = ToMapDirection(0.0f, 1.0f, viewYaw);
				const Engine::Vector2 alongX = ToMapDirection(1.0f, 0.0f, viewYaw);
				const int first = static_cast<int>(std::floor((-MapWorldRadius) / GridSpacing)) - 1;
				const int last = static_cast<int>(std::ceil(MapWorldRadius / GridSpacing)) + 1;
				const float baseX = std::floor(playerPosition.x / GridSpacing) * GridSpacing;
				const float baseZ = std::floor(playerPosition.z / GridSpacing) * GridSpacing;
				for (int index = first; index <= last; ++index) {
					ImVec2 start;
					ImVec2 end;
					// X が一定の線（Z の向きに伸びる）と、Z が一定の線。
					if (ClipLineToCircle(center, clipRadius, toScreen(baseX + index * GridSpacing, playerPosition.z),
						ImVec2(alongZ.x, alongZ.y), start, end)) {
						drawList->AddLine(start, end, GridColor, 1.0f * scale);
					}
					if (ClipLineToCircle(center, clipRadius, toScreen(playerPosition.x, baseZ + index * GridSpacing),
						ImVec2(alongX.x, alongX.y), start, end)) {
						drawList->AddLine(start, end, GridColor, 1.0f * scale);
					}
				}
			}

			// 壁を切る円（時計回りの多角形）。
			std::vector<ImVec2> clipCircle;
			clipCircle.reserve(ClipSegments);
			for (int index = 0; index < ClipSegments; ++index) {
				clipCircle.push_back(OnCircle(center, clipRadius, DirectX::XM_2PI * index / ClipSegments));
			}

			// 壁と隠れ場所。動かない・通り抜けられない壁のレイヤーの Collider の水平な形を、円の内側だけ塗る。
			// 隠れ場所（HidingSpot を持つ物）は、壁と違う色の小さな四角で示す。
			std::vector<ImVec2> hidingSpots;
			for (const Engine::Component::Collider* collider : Engine::Manager::ColliderManager::Instance().GetColliders()) {
				if (!collider || !collider->IsActive() || !collider->IsStatic() || collider->IsTrigger() ||
					collider->GetLayer() != Engine::CollisionLayer::Wall) {
					continue;
				}
				const Engine::Component::AxisAlignedBoundingBox& bounds = collider->GetBroadPhaseBounds();
				if (!std::isfinite(bounds.Min.x) || !std::isfinite(bounds.Min.z) || !std::isfinite(bounds.Max.x) || !std::isfinite(bounds.Max.z)) {
					continue;
				}
				// 円に届かない物は飛ばす（Playerから境界までの水平距離で見る）。
				const float gapX = std::clamp(playerPosition.x, bounds.Min.x, bounds.Max.x) - playerPosition.x;
				const float gapZ = std::clamp(playerPosition.z, bounds.Min.z, bounds.Max.z) - playerPosition.z;
				if (gapX * gapX + gapZ * gapZ > MapWorldRadius * MapWorldRadius) {
					continue;
				}
				const Engine::GameObject* owner = collider->GetOwner();
				if (owner && owner->GetComponent<HidingSpot>()) {
					hidingSpots.push_back(toScreen((bounds.Min.x + bounds.Max.x) * 0.5f, (bounds.Min.z + bounds.Max.z) * 0.5f));
					continue;
				}
				// 箱は Y 軸まわりに回った4つの角、ほかの形は軸に沿った境界の4つの角。
				std::vector<ImVec2> polygon;
				polygon.reserve(4);
				if (collider->GetShapeType() == Engine::Component::ColliderShapeType::Box) {
					const Engine::Component::OrientedBoundingBox& box =
						static_cast<const Engine::Component::BoxCollider*>(collider)->GetWorldBounds();
					const Engine::Vector3 side = box.Axis[0] * box.HalfExtents.x;
					const Engine::Vector3 depth = box.Axis[2] * box.HalfExtents.z;
					const Engine::Vector3 corners[] = {
						box.Center + side + depth, box.Center + side - depth, box.Center - side - depth, box.Center - side + depth };
					for (const Engine::Vector3& corner : corners) {
						polygon.push_back(toScreen(corner.x, corner.z));
					}
				}
				else {
					polygon = {
						toScreen(bounds.Min.x, bounds.Min.z), toScreen(bounds.Max.x, bounds.Min.z),
						toScreen(bounds.Max.x, bounds.Max.z), toScreen(bounds.Min.x, bounds.Max.z) };
				}
				// 切る前に時計回りへそろえる（ImGui の縁の滑らかな塗りは時計回りを前提にしている）。
				if (SignedArea(polygon) < 0.0f) {
					std::reverse(polygon.begin(), polygon.end());
				}
				const std::vector<ImVec2> clipped = ClipConvex(std::move(polygon), clipCircle);
				if (clipped.size() >= 3) {
					drawList->AddConvexPolyFilled(clipped.data(), static_cast<int>(clipped.size()), WallColor);
				}
			}
			const float spotHalf = HidingSpotHalfSize * scale;
			for (const ImVec2& spot : hidingSpots) {
				if (std::hypot(spot.x - center.x, spot.y - center.y) > clipRadius - spotHalf) {
					continue;
				}
				const ImVec2 topLeft(spot.x - spotHalf, spot.y - spotHalf);
				const ImVec2 bottomRight(spot.x + spotHalf, spot.y + spotHalf);
				drawList->AddRectFilled(topLeft, bottomRight, HidingSpotColor, 1.5f * scale);
				drawList->AddRect(topLeft, bottomRight, HidingSpotEdgeColor, 1.5f * scale, 0, 1.0f * scale);
			}

			// 足音が届く範囲の輪（点線）。Enemyごとに値を持つが、同じ種類の値なので最初の1人の値を使う。
			if (!m_enemies.empty()) {
				const float rangeRadius = m_enemies.front().Footsteps->GetAudibleDistance() * pixelsPerUnit;
				if (rangeRadius > 0.0f && rangeRadius < clipRadius) {
					constexpr int Dashes = 40;
					for (int index = 0; index < Dashes; ++index) {
						const float startAngle = DirectX::XM_2PI * index / Dashes;
						drawList->PathArcTo(center, rangeRadius, startAngle, startAngle + DirectX::XM_2PI / Dashes * 0.5f, 3);
						drawList->PathStroke(RangeRingColor, 0, 1.0f * scale);
					}
				}
			}

			// 縁へ向けて地図を下地の色へ溶かす（壁・方眼が円の縁でぷつりと切れて見えないように）。
			AddRadialRing(*drawList, center, radius * EdgeFadeStart, radius, EdgeFadeClear, EdgeColor, CircleSegments);

			// 目標地点。円の内なら脈打つ輪の付いた菱形、外なら縁に、その向きを指す矢印。
			{
				const ImVec2 goal = toScreen(m_goalCenter.x, m_goalCenter.z);
				const float dx = goal.x - center.x;
				const float dy = goal.y - center.y;
				const float length = std::sqrt(dx * dx + dy * dy);
				const float size = GoalMarkSize * scale;
				if (length <= clipRadius - size * 2.0f) {
					const float phase = std::fmod(m_time, GoalPulseSeconds) / GoalPulseSeconds;
					drawList->AddCircle(goal, size * (1.2f + 1.6f * phase), Fade(GoalColor, 0.8f * (1.0f - phase)), 24, 1.2f * scale);
					const ImVec2 diamond[] = {
						ImVec2(goal.x, goal.y - size), ImVec2(goal.x + size, goal.y), ImVec2(goal.x, goal.y + size), ImVec2(goal.x - size, goal.y) };
					drawList->AddPolyline(diamond, 4, OutlineColor, ImDrawFlags_Closed, 2.0f * scale);
					drawList->AddConvexPolyFilled(diamond, 4, GoalColor);
				}
				else if (length > 0.0f) {
					const Engine::Vector2 direction(dx / length, dy / length);
					const float arrowLength = 6.0f * scale;
					const float distance = clipRadius - arrowLength - 2.0f * scale;
					AddArrow(*drawList, ImVec2(center.x + direction.x * distance, center.y + direction.y * distance), direction,
						arrowLength, 4.0f * scale, GoalColor, 2.0f * scale);
				}
			}

			// 縁取り。黒い太線の上に琥珀の線、内側に薄い輪。
			drawList->AddCircle(center, radius, RimDarkColor, CircleSegments, 3.0f * scale);
			drawList->AddCircle(center, radius, RimColor, CircleSegments, 1.5f * scale);
			drawList->AddCircle(center, radius - 5.0f * scale, InnerRimColor, CircleSegments, 1.0f * scale);

			// 方位の目盛り（地図と一緒に回る）。15°ごとに短い目盛り、東西南北に長い琥珀の目盛り。
			const Engine::Vector2 north = ToMapDirection(0.0f, 1.0f, viewYaw);
			const float northAngle = std::atan2(north.y, north.x);
			for (int index = 0; index < 24; ++index) {
				const float angle = northAngle + DirectX::XM_2PI * index / 24.0f;
				const bool isMajor = index % 6 == 0;
				const float inner = radius - (isMajor ? 7.0f : 4.0f) * scale;
				drawList->AddLine(OnCircle(center, inner, angle), OnCircle(center, radius - 1.0f * scale, angle),
					isMajor ? MajorTickColor : MinorTickColor, (isMajor ? 1.5f : 1.0f) * scale);
			}

			// 北の「N」。暗い丸の上に琥珀の字で、縁の内側へ。
			{
				ImFont* font = Engine::GameUI::GetMenuFont();
				if (!font) {
					font = ImGui::GetFont();
				}
				const float fontSize = NorthFontSize * scale;
				const ImVec2 textSize = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, "N");
				const ImVec2 badge = OnCircle(center, radius - 13.0f * scale, northAngle);
				drawList->AddCircleFilled(badge, 6.5f * scale, NorthBadgeColor, 20);
				drawList->AddCircle(badge, 6.5f * scale, Fade(RimColor, 0.6f), 20, 1.0f * scale);
				drawList->AddText(font, fontSize, ImVec2(badge.x - textSize.x * 0.5f, badge.y - textSize.y * 0.5f), RimColor, "N");
			}

			// 円の上の外に、カメラが向いている側を示す小さな三角。
			{
				const float top = center.y - radius - 2.0f * scale;
				const float half = 4.0f * scale;
				drawList->AddTriangleFilled(ImVec2(center.x - half - 1.0f * scale, top - half - 1.5f * scale),
					ImVec2(center.x + half + 1.0f * scale, top - half - 1.5f * scale), ImVec2(center.x, top + 1.0f * scale), OutlineColor);
				drawList->AddTriangleFilled(ImVec2(center.x - half, top - half), ImVec2(center.x + half, top - half), ImVec2(center.x, top), RimColor);
			}

			// Enemy。足音が届く距離にいる、起きている者だけを、向きのない赤い点で（届く距離が円より広ければ縁へ寄せる）。
			// 点はフェードで出入りする。目立ちすぎないよう、周りのにじみは小さく薄く。
			const float dotRadius = EnemyDotRadius * scale;
			for (const EnemyMark& mark : m_enemies) {
				if (mark.Alpha <= 0.0f) {
					continue;
				}
				const Engine::GameObject* owner = mark.Footsteps->GetOwner();
				const Engine::Component::Transform* transform = owner ? owner->GetComponent<Engine::Component::Transform>() : nullptr;
				if (!transform) {
					continue;
				}
				const Engine::Vector3 position = transform->GetPosition();
				const ImVec2 point = ClampToRadius(center, toScreen(position.x, position.z), clipRadius - dotRadius - 1.0f * scale);
				// なめらかに見えるよう、濃さは緩やかな曲線で。
				const float alpha = mark.Alpha * mark.Alpha * (3.0f - 2.0f * mark.Alpha);
				AddRadialDisc(*drawList, point, EnemyGlowRadius * scale, IM_COL32(255, 70, 60, static_cast<int>(55.0f * alpha)),
					IM_COL32(255, 70, 60, 0), 20);
				drawList->AddCircleFilled(point, dotRadius + 1.2f * scale, Fade(OutlineColor, alpha), 16);
				drawList->AddCircleFilled(point, dotRadius, IM_COL32(232, 64, 58, static_cast<int>(255.0f * alpha)), 16);
				drawList->AddCircleFilled(ImVec2(point.x - 0.8f * scale, point.y - 0.8f * scale), dotRadius * 0.4f,
					IM_COL32(255, 190, 180, static_cast<int>(200.0f * alpha)), 10);
			}

			// Player。カメラの見ている側へ薄く広がる視界の扇と、体の向きを示す琥珀色の矢印。
			AddGradientWedge(*drawList, center, -DirectX::XM_PIDIV2, ViewConeHalfAngle, radius * ViewConeLength,
				ViewConeColor, ViewConeClear, 16);
			{
				const Engine::Vector3 forward = Engine::Vector3::Transform(Engine::Vector3::UnitZ, m_player->GetRotation());
				Engine::Vector2 direction = ToMapDirection(forward.x, forward.z, viewYaw);
				if (direction.LengthSquared() < 1.0e-6f) {
					direction = Engine::Vector2(0.0f, -1.0f);
				}
				direction.Normalize();
				AddArrow(*drawList, center, direction, PlayerArrowLength * scale, PlayerArrowWidth * scale, PlayerColor, 2.5f * scale);
			}
		}
	} // namespace Component
} // namespace Game
