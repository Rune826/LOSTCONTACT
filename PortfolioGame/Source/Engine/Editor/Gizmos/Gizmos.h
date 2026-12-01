#pragma once

#include "../../Utility/CommonTypes.h"
#include "../../../Library/Imgui/imgui.h"

namespace Engine {
	namespace Editor {
		// 床の上のデバッグ描画（UnityのGizmos）。Component::OnDrawGizmosの中だけで使う。
		// シーンエディタが、描く先（シーン窓、またはプレイ中の全画面）とその時のカメラ行列をBeginで決めてから、
		// 全Componentの OnDrawGizmos を呼ぶ。描く先が決まっていない時（Beginの外）は、どの関数も何もしない。
		class Gizmos {
		public:
			// 描く先。Position・Sizeは、3Dが映っている範囲の画面上の位置と大きさ（ImGuiの座標）。
			struct Target {
				ImDrawList* DrawList = nullptr;
				Matrix4x4 View = Matrix4x4::Identity;
				Matrix4x4 Projection = Matrix4x4::Identity;
				ImVec2 Position = ImVec2(0.0f, 0.0f);
				ImVec2 Size = ImVec2(0.0f, 0.0f);
				float Scale = 1.0f;		// 線の太さと印の大きさの倍率
			};

			static void Begin(const Target& target) noexcept;
			static void End() noexcept;
			static bool IsDrawing() noexcept { return s_isDrawing; }
			// 経路探索のメッシュ（通れる範囲の長方形の縁）も描くか。線が多いので、エディタのギズモの選択で入れた時だけ描く。
			static bool IsNavMeshShown() noexcept { return s_showNavMesh; }
			static void SetNavMeshShown(bool shown) noexcept { s_showNavMesh = shown; }

			// ワールド座標を画面へ。カメラの後ろ・描画距離の外ならfalse。
			static bool Project(const Vector3& world, ImVec2& outScreen) noexcept;

			// 2点を結ぶ線。片方でもカメラの後ろなら描かない。
			static void Line(const Vector3& from, const Vector3& to, ImU32 color) noexcept;
			// 床と平行な円（中心と半径はワールド単位）。
			static void CircleXZ(const Vector3& center, float radius, ImU32 color, int segments = 32) noexcept;
			// 床と平行な扇形。向きは+Zを0として+Xへ回すと正のYaw（ラジアン）、halfAngleは正面から左右の角度。
			static void FanXZ(const Vector3& center, float radius, float yaw, float halfAngle, ImU32 color, int segments = 16) noexcept;
			// 画面上で決まった大きさの丸い印。
			static void Marker(const Vector3& position, ImU32 color, float radiusPixels = 6.0f) noexcept;
			// 画面上で、その位置の真上に置く文字（黒い縁取り付き。画面上で決まった大きさ）。text は UTF-8。
			static void Text(const Vector3& position, const char* text, ImU32 color) noexcept;

		private:
			static Target s_target;
			static bool s_isDrawing;
			static bool s_showNavMesh;
		};
	} // namespace Editor
} // namespace Engine
