//! @file LocalLight.h
//! @brief 場所ごとの明かり（点光源・スポットライト）を置くLocalLightコンポーネント

#pragma once

#include "../Component.h"
#include "../../Renderer/Renderer.h"

namespace Engine {
	namespace Component {
		class Transform;

		//! 場所ごとの明かり（点光源・スポットライト）。同じGameObjectのTransformの位置から照らす。
		//! @detail スポットライトは、Transformを回していない時に真下（-Y）を照らし、Transformの回転で傾ける（天井の照明を想定）。
		//!
		//! 色・明るさ・届く距離・スポットの角度は種類ごとの調整値（同じ種類の全ての明かりで同じ。全体の雰囲気をまとめて変えられる）、
		//! 「明るさの倍率」は1つごとの値（この明かりだけ暗くする・消す）。
		//! 描画のたびに、RenderPreparation（Game::Drawから呼ぶ）が全ての明かりを集めてRenderer::SetLocalLightsへ渡す。
		//!
		//! スポットライトは影を落とす（壁や物の向こうへ光を届かせない）。明かりの位置から見た距離を、Rendererの影の地図の1枚へ描いておく。
		//! 動かない物の影は焼いたまま使い、動く物（人物）が照らす範囲へ入っている間だけ、毎フレーム描き直す（→ RenderPreparation::UpdateLocalLights）。
		//! 全方向を照らす点光源は、影を落とさない（6方向ぶんの地図が要るため）。
		class LocalLight final : public Component {
		public:
			void Init() override;
			void Uninit() override;

			//  Rendererへ渡す形にする。
			//! @param [out] outData Rendererへ渡す明かりの値。影を描いてある時は、影の地図の番号と行列も入る
			//! @retval true  outDataを作った
			//! @retval false 無効・明るさ0・届く距離0・Transformが無いので、照らさない
			bool BuildLightData(LocalLightData& outData) const noexcept;
			//  明かりの位置を返す。
			//! @return 明かりの位置（集める時に、カメラに近い順へ並べるために使う）。Transformが無ければ原点
			Vector3 GetPosition() const noexcept;

			//--------------------------------------------------------------
			//! @name 影
			//--------------------------------------------------------------
			//!@{

			//! 影の地図の番号（Rendererから借りた層）を返す。
			//! @return 影の地図の番号。借りられなかった時は-1
			int GetShadowSlot() const noexcept { return m_shadowSlot; }
			//  影を描く時の、明かりから見た行列を作る。
			//! @param [out] outView       明かりから見たビュー行列
			//! @param [out] outProjection 照らす円すいが全部入る射影行列
			//! @retval true  行列を作った
			//! @retval false 影を落とさない明かり（点光源・無効・番号なし・「影を落とす」が切・描画設定で照明の影が切）
			bool BuildShadowView(Matrix4x4& outView, Matrix4x4& outProjection) const noexcept;
			//  焼いてある影（動かない物だけ）が古いかを返す。
			//! @param [in] staticSceneVersion 動かない物の配置の今の版
			//! @retval true  古い（まだ描いていない・動かない物の配置が変わった・明かりを動かした）
			//! @retval false 焼いてある影をそのまま使える
			bool NeedsShadowUpdate(uint32_t staticSceneVersion) const noexcept;
			//  動かない物の影を焼いたことを覚える。
			//! @param [in] staticSceneVersion 焼いた時の、動かない物の配置の版
			void MarkShadowDrawn(uint32_t staticSceneVersion) noexcept;
			//! 使う地図に、動く物（人物）の影を描き足してあるかを返す。
			//! @detail 居なくなったら、焼いた地図へ戻すために覚える。
			//! @retval true  描き足してある
			//! @retval false 焼いた地図のまま
			bool HasMovingShadow() const noexcept { return m_hasMovingShadow; }
			//! 使う地図に、動く物（人物）の影を描き足してあるかを設定する。
			//! @param [in] hasMovingShadow trueで描き足してある
			void SetHasMovingShadow(bool hasMovingShadow) noexcept { m_hasMovingShadow = hasMovingShadow; }
			//  pointが、照らす範囲（スポットの円すい。届く距離まで）からmargin以内にあるかを返す。影へ描く物を選ぶのに使う。
			//! @param [in] point  調べる点（ワールド）
			//! @param [in] margin 照らす範囲の外へ足す余裕（ワールドの長さ）
			//! @retval true  margin以内にある
			//! @retval false 離れている。Transformが無い時も
			bool IsNearCone(const Vector3& point, float margin) const noexcept;
			//  照らす範囲（スポットの円すい。届く距離まで）を全部包む、一番小さい球を返す。
			//! @param [out] outCenter 球の中心（ワールド）
			//! @param [out] outRadius 球の半径。照らす範囲が画面に映っているかを調べるのに使う
			void GetLitSphere(Vector3& outCenter, float& outRadius) const noexcept;
			//  GetLitSphereの計算だけを取り出した物（自己検証が、いろいろな角度で確かめるのに使う）。
			//! @param [in]  position  明かりの位置
			//! @param [in]  direction 照らす向き（長さ1）
			//! @param [in]  range     届く距離
			//! @param [in]  angle     照らす向きから縁までの角度（ラジアン）
			//! @param [in]  isSpot    スポットライトか。falseなら届く距離の球そのものを返す
			//! @param [out] outCenter 球の中心
			//! @param [out] outRadius 球の半径
			static void ComputeLitSphere(const Vector3& position, const Vector3& direction, float range, float angle, bool isSpot,
				Vector3& outCenter, float& outRadius) noexcept;

			//!@}

			//  明かりの位置と、照らす範囲（スポットは床に落ちる円、点光源は届く距離の円）を描く。
			void OnDrawGizmos() override;

			//! 型名「LocalLight」を返す。
			//! @return "LocalLight"
			const char* GetTypeName() const noexcept override { return "LocalLight"; }
			//  色・明るさ・届く距離・スポットの形・影を種類ごとの調整値、明るさの倍率を1つごとの値としてvisitorへ渡す。
			//! @param [in,out] visitor 値を受け取る相手。値を書き換えて返す事もある
			void Reflect(Reflection::PropertyVisitor& visitor) override;

		private:
			Transform* m_transform = nullptr;	//!< 明かりの位置と向き。同じGameObjectが所有する。

			//--------------------------------------------------------------
			//! @name 種類ごとの調整値
			//! @detail 同じ種類の全ての明かりで同じ。
			//--------------------------------------------------------------
			//!@{

			Color m_color = Color(1.0f, 0.95f, 0.85f, 1.0f);	//!< 明かりの色（sRGB）
			float m_intensity = 1.6f;			//!< 明るさ（真正面・すぐ近くの面へ足される明るさ）
			float m_range = 420.0f;				//!< 届く距離。この距離で明るさが0になる
			bool m_isSpot = true;				//!< スポットライトか（falseなら全方向を照らす点光源）
			float m_spotAngle = 0.66f;			//!< スポットの広がり（照らす向きから縁までの角度。ラジアン。約38°）
			float m_spotSoftness = 0.3f;		//!< 縁のぼかし（0で縁がくっきり、1で中心から縁までなだらか）
			bool m_castsShadow = true;			//!< 影を落とすか（スポットライトだけ）

			//!@}

			// 1つごとの値。
			float m_brightness = 1.0f;			//!< 明るさの倍率（0で消える）。この明かりだけの値

			//  照らす向きを返す。
			//! @return 照らす向き（長さ1）。回していない時は真下
			Vector3 GetDirection() const noexcept;
			//  スポットの縁の角度（上限つき）を返す。
			//! @return 照らす向きから縁までの角度（ラジアン）
			float GetOuterAngle() const noexcept;

			//--------------------------------------------------------------
			//! @name 影の状態
			//! @detail 借りた番号と、動かない物を最後に焼いた時の様子（配置の版・明かりの位置と向きと形）、動く物を描き足してあるか。
			//--------------------------------------------------------------
			//!@{

			int m_shadowSlot = -1;						//!< 借りた影の地図の番号。借りていなければ-1
			bool m_isShadowDrawn = false;				//!< 動かない物の影を焼いてあるか
			bool m_hasMovingShadow = false;				//!< 使う地図に、動く物の影を描き足してあるか
			uint32_t m_drawnSceneVersion = 0;			//!< 焼いた時の、動かない物の配置の版
			Vector3 m_drawnPosition = Vector3::Zero;	//!< 焼いた時の明かりの位置
			Vector3 m_drawnDirection = Vector3::Zero;	//!< 焼いた時の照らす向き
			float m_drawnAngle = 0.0f;					//!< 焼いた時のスポットの縁の角度
			float m_drawnRange = 0.0f;					//!< 焼いた時の届く距離

			//!@}
		};
	} // namespace Component
} // namespace Engine
