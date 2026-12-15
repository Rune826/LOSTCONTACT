//! @file Gizmos.h
//! @brief 床の上のデバッグ描画（UnityのGizmos）を行うGizmos

#pragma once

#include "../../Utility/CommonTypes.h"
#include "../../../Library/Imgui/imgui.h"

namespace Engine {
	namespace Editor {
		//! 床の上のデバッグ描画（UnityのGizmos）。Component::OnDrawGizmosの中だけで使う。
		//! @detail シーンエディタが、描く先（シーン窓、またはプレイ中の全画面）とその時のカメラ行列をBeginで決めてから、
		//! 全Componentの OnDrawGizmos を呼ぶ。描く先が決まっていない時（Beginの外）は、どの関数も何もしない。
		class Gizmos {
		public:
			//! 描く先。
			//! @detail Position・Sizeは、3Dが映っている範囲の画面上の位置と大きさ（ImGuiの座標）。
			struct Target {
				ImDrawList* DrawList = nullptr;					//!< 描き込む先
				Matrix4x4 View = Matrix4x4::Identity;			//!< カメラのビュー行列
				Matrix4x4 Projection = Matrix4x4::Identity;		//!< カメラの射影行列
				ImVec2 Position = ImVec2(0.0f, 0.0f);			//!< 3Dが映っている範囲の左上（ImGuiの座標）
				ImVec2 Size = ImVec2(0.0f, 0.0f);				//!< 3Dが映っている範囲の大きさ（ImGuiの座標）
				float Scale = 1.0f;		//!< 線の太さと印の大きさの倍率
			};

			//  描く先とカメラ行列を決め、描き始める。
			//! @param [in] target 描く先。DrawListが無い・大きさが0の時は描かない
			static void Begin(const Target& target) noexcept;
			//  描き終え、描く先を空に戻す。
			static void End() noexcept;
			//! 描く先が決まっている（Beginの中）かを返す。
			//! @retval true  描く先が決まっている
			//! @retval false Beginの外か、描く先が使えない
			static bool IsDrawing() noexcept { return s_isDrawing; }
			//! 経路探索のメッシュ（通れる範囲の長方形の縁）も描くかを返す。
			//! @detail 線が多いので、エディタのギズモの選択で入れた時だけ描く。
			//! @retval true  描く
			//! @retval false 描かない
			static bool IsNavMeshShown() noexcept { return s_showNavMesh; }
			//! 経路探索のメッシュも描くかを設定する。
			//! @param [in] shown trueで描く
			static void SetNavMeshShown(bool shown) noexcept { s_showNavMesh = shown; }

			//  ワールド座標を画面の座標へ変える。
			//! @param [in]  world     ワールド座標
			//! @param [out] outScreen 画面の座標（ImGuiの座標）。trueの時だけ入れる
			//! @retval true  変えた
			//! @retval false Beginの外か、カメラの後ろ・描画距離の外
			static bool Project(const Vector3& world, ImVec2& outScreen) noexcept;

			//  2点を結ぶ線を描く。
			//! @param [in] from  始点（ワールド座標）
			//! @param [in] to    終点（ワールド座標）
			//! @param [in] color 色
			static void Line(const Vector3& from, const Vector3& to, ImU32 color) noexcept;
			//  床と平行な円を描く。
			//! @param [in] center   中心（ワールド座標）
			//! @param [in] radius   半径（ワールド単位）。0以下なら描かない
			//! @param [in] color    色
			//! @param [in] segments 円周を分ける数。3未満なら描かない
			static void CircleXZ(const Vector3& center, float radius, ImU32 color, int segments = 32) noexcept;
			//  床と平行な扇形を描く。
			//! @param [in] center    中心（ワールド座標）
			//! @param [in] radius    半径（ワールド単位）。0以下なら描かない
			//! @param [in] yaw       向き。+Zを0として+Xへ回すと正（ラジアン）
			//! @param [in] halfAngle 正面から左右の角度（ラジアン）
			//! @param [in] color     色
			//! @param [in] segments  外周を分ける数。1未満なら描かない
			static void FanXZ(const Vector3& center, float radius, float yaw, float halfAngle, ImU32 color, int segments = 16) noexcept;
			//  画面上で決まった大きさの丸い印を描く。
			//! @param [in] position     位置（ワールド座標）
			//! @param [in] color        色
			//! @param [in] radiusPixels 画面上の半径（ピクセル。Target::Scaleを掛ける）
			static void Marker(const Vector3& position, ImU32 color, float radiusPixels = 6.0f) noexcept;
			//  画面上で、その位置の真上に文字を置く。
			//! @param [in] position 位置（ワールド座標）。文字の下端の真ん中を合わせる
			//! @param [in] text     文字（UTF-8）。nullptrか空なら描かない
			//! @param [in] color    色
			static void Text(const Vector3& position, const char* text, ImU32 color) noexcept;

		private:
			static Target s_target;		//!< 今の描く先
			static bool s_isDrawing;	//!< 描く先が決まっている（Beginの中）か
			static bool s_showNavMesh;	//!< 経路探索のメッシュも描くか
		};
	} // namespace Editor
} // namespace Engine
