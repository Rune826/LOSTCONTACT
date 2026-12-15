//! @file PlayerCover.h
//! @brief Playerのカバー（壁に肩を付けて隠れる・端から構える・角を回り込む）を受け持つPlayerCoverコンポーネント

#pragma once

#include <cstdint>

#include "../../../Engine/Component/Component.h"
#include "../../../Engine/Utility/CommonTypes.h"

namespace Engine {
	namespace Component {
		class Transform;
	}
}

namespace Game {
	namespace Component {
		class CharacterFigure;
		class PlayerCamera;
		class PlayerController;

		//! Playerのカバー（企画書「カバー（初版の値）」。操作感はメタルギアソリッドVが手本）。
		//! @detail 壁・柱・箱・ロッカー（Wallレイヤー）へ向かって移動入力を押し続けると（走っている間は除く）、肩を壁に付けてカバーに入る。
		//! 入れるのは、体より広い面だけ（面の幅が「カバーできる面の最小の幅」以上）。樽1本のような細い物には入らず、
		//! 2本を隙間なく並べた所のように、同じ向きの面が続いていれば入れる。
		//!
		//! カバー中はPlayerControllerが壁に沿って動かして進む向きを向かせ、このComponentが体が全部壁の陰に入る所で止める。
		//! 「体」は当たり判定の円だけでなく、見た目の人型（腰を落として前かがみになった頭・肩・腕）の広がりも含む。
		//! 壁の端で構えると端の外へ体を出し、腰の高さの箱で構えると立ち上がって狙える。構えを離すと元のカバーへ戻る。
		//! 角でさらに押し続けると、隣の面へ回り込む（外側の角は角を回って側面へ、内側の角は前の壁へ）。体が全部隠れる面だけ。
		//!
		//! 壁の途中で構えた時、離れる方へ入力した時、操作が止まった時（隠れる・決着）は抜ける。カバー中という状態の表示は出さない（見た目の姿勢で分かる）。
		//! 入る判定は同じフレームのPlayerController::Updateが決めた入力の向きを読むので、PlayerControllerの直後に追加する。
		class PlayerCover final : public Engine::Component::Component {
		public:
			//! カバーから構えている時の様子。
			enum class AimState {
				None,		//!< 構えていない（または壁の途中で構えて抜けた）
				LeanOut,	//!< 壁の端から体を外へ出して構えている
				PopUp,		//!< 低い物陰から立ち上がって構えている
			};

			//  同じGameObjectのPlayerControllerと体の半径を受け取って作る。
			//! @param [in] controller   同じGameObjectのPlayerController。無いと、Initでこのコンポーネントを止める
			//! @param [in] playerRadius 体（当たり判定の円）の半径
			PlayerCover(PlayerController* controller, float playerRadius) noexcept;

			void Init() override;
			void Update(float deltaTime) override;
			void LateUpdate(float deltaTime) override;
			void Uninit() override;

			//  カバーに入る条件を設定する。
			//! @param [in] reach       壁へ届く距離（体の表面から）
			//! @param [in] pushSeconds 壁へ向かって押し続ける秒数
			//! @param [in] maxAngle    壁へ向かう向きとのずれの許容（ラジアン）
			void SetEnterParameters(float reach, float pushSeconds, float maxAngle) noexcept;
			//  壁に沿って動く速さを設定する。
			//! @param [in] speed 壁に沿って動く速さ（低い物陰ではしゃがみの速さと小さい方）。負か有限でなければ何もしない
			void SetSideSpeed(float speed) noexcept;
			//  端から体を出す距離と、出す・戻すのにかける秒数を設定する。
			//! @param [in] distance 端から体を出す距離
			//! @param [in] seconds  出す・戻すのにかける秒数
			void SetLeanParameters(float distance, float seconds) noexcept;
			//  角を回り込む時に動く速さを設定する。
			//! @param [in] speed 角を回り込む時に動く速さ（units/s）。0以下か有限でなければ何もしない
			void SetCornerSpeed(float speed) noexcept;
			//  壁の端で止まる位置の余裕を設定する。
			//! @param [in] margin 体の前後の広がりへ足す余裕（ワールド単位）。正なら端の手前で止まり、負なら端へ寄る（体が端から出る）。
			//! 0なら、見た目の体が全部壁の陰に入るぎりぎりの所で止まる。有限でなければ何もしない
			void SetEdgeMargin(float margin) noexcept;
			//! 壁の端で止まる位置の余裕を返す。
			//! @return 体の前後の広がりへ足す余裕（ワールド単位）
			float GetEdgeMargin() const noexcept { return m_edgeMargin; }
			//  カバーできる面の最小の幅を設定する。
			//! @param [in] width カバーできる面の最小の幅（ワールド単位）。面（同じ向きの壁が隙間なく続く範囲）がこれより狭い物にはカバーしない。
			//! 0なら幅を見ない。負は0として扱い、有限でなければ何もしない
			void SetMinCoverWidth(float width) noexcept;
			//! カバーできる面の最小の幅を返す。
			//! @return カバーできる面の最小の幅（ワールド単位）
			float GetMinCoverWidth() const noexcept { return m_minCoverWidth; }
			//! 見た目の人型を設定する。体が壁の陰に入るかを、その広がりでも確かめる。
			//! @param [in] figure Playerの見た目。同じGameObjectが所有する。nullptrなら当たり判定の円だけで確かめる
			void SetFigure(const CharacterFigure* figure) noexcept { m_figure = figure; }
			//! Playerを追うカメラを設定する。
			//! @detail カメラのLateUpdateはPlayerより先に走るので、LateUpdateで位置を直した時に追従し直させる。
			//! @param [in] camera Playerを追うカメラ。Sceneが所有し、Playerより先に破棄する（破棄の後に更新は走らない）。nullptrなら追従し直さない
			void SetCamera(PlayerCamera* camera) noexcept { m_camera = camera; }

			//  カバー中かを返す。
			//! @retval true  カバー中
			//! @retval false カバー中ではない・PlayerControllerが無い
			bool IsInCover() const noexcept;
			//! 低い物陰でしゃがんでカバーしているかを返す。
			//! @retval true  低い物陰でカバーしている
			//! @retval false 低い物陰ではない
			bool IsLowCover() const noexcept { return m_isLowCover; }
			//! カバーから構えている時の様子を返す。
			//! @return 構えの様子
			AimState GetAimState() const noexcept { return m_aimState; }
			//! 角を回り込んでいる途中かを返す。
			//! @retval true  角を回り込んでいる途中
			//! @retval false 回り込んでいない
			bool IsTurningCorner() const noexcept { return m_isTurningCorner; }
			//  今の位置で、進む向きの先に壁が無い（壁の端にいる）かを調べる。
			//! @retval true  壁の端にいる
			//! @retval false 進む向きの先にも同じ壁がある・カバー中ではない
			bool IsAtEdge() const;
			//! 端から体を出して構えている時の、出す距離を返す。
			//! @return 端で止まった位置から出す距離。体の前の広がりが円より大きい分だけ足してある
			float GetLeanOutDistance() const noexcept { return m_leanOutDistance; }
			//  カバーして向いた時に、体が位置から前・後ろへどこまで出ているかを求める。
			//! @detail 当たり判定の半径と、見た目のカバーで落ち着いた姿勢の広がりの大きい方。
			//! @param [in]  coverNormal カバーしている壁の外向きの向き
			//! @param [in]  facing      壁に沿って向いている向き
			//! @param [out] outFront    体の前への広がり
			//! @param [out] outBack     体の後ろへの広がり
			void GetBodyExtents(const Engine::Vector3& coverNormal, const Engine::Vector3& facing, float& outFront, float& outBack) const noexcept;
			//  構えを離した後に向く側を求める。
			//! @param [in] coverNormal    カバーしている壁の外向きの向き
			//! @param [in] previousFacing 構える前に向いていた側
			//! @return 銃を向けていた向きが、壁に沿ったどちらかの側へはっきり寄っていればその側。
			//! 壁の方（どちらとも言えない向き）なら、previousFacing
			Engine::Vector3 GetFacingAfterAim(const Engine::Vector3& coverNormal, const Engine::Vector3& previousFacing) const noexcept;

			//! 型名「PlayerCover」を返す。
			//! @return "PlayerCover"
			const char* GetTypeName() const noexcept override { return "PlayerCover"; }
			//  カバーに入る条件・動く速さ・体を出す距離を、Playerの調整値としてvisitorへ渡す。
			//! @param [in,out] visitor 値を受け取る相手。値を書き換えて返す事もある
			void Reflect(Engine::Reflection::PropertyVisitor& visitor) override;

		private:
			//  位置positionから向きdirectionへ、高さheightで壁を探す。
			//! @param [in]  position    探し始める足元の位置
			//! @param [in]  direction   探す向き（水平の成分だけを使う）
			//! @param [in]  height      レイを飛ばす高さ（足元から）
			//! @param [in]  length      レイの長さ
			//! @param [out] outNormal   壁の外向きの水平な法線
			//! @param [out] outDistance 壁までの距離
			//! @retval true  壁が見つかった
			//! @retval false 壁が無い・水平な面に当たった・向きが水平の成分を持たない
			bool FindWall(
				const Engine::Vector3& position, const Engine::Vector3& direction, float height, float length,
				Engine::Vector3& outNormal, float& outDistance) const;
			//  体が全部壁の陰に入っているかを調べる。
			//! @param [in] position    体の位置
			//! @param [in] coverNormal カバーしている壁の外向きの向き
			//! @param [in] facing      壁に沿って向いている向き
			//! @retval true  体の中心と、壁に沿った前後の端（見た目の広がりを含む）の3か所すべてで、背中側（-coverNormal）に同じ向きの壁がある
			//! @retval false どこかで背中側に同じ向きの壁が無い
			bool IsBodyCovered(const Engine::Vector3& position, const Engine::Vector3& coverNormal, const Engine::Vector3& facing) const;
			//  positionから壁に沿ってずらして、体が全部壁の陰に入る一番近い位置を探す。
			//! @param [in,out] position    探し始める位置。見つかれば、その位置へ書き換える
			//! @param [in]     coverNormal カバーする壁の外向きの向き
			//! @param [in]     facing      壁に沿って向く向き（ずらす向きにも使う）
			//! @param [in]     maxOffset   ずらす距離の上限
			//! @retval true  見つかった
			//! @retval false 見つからなかった。positionは変えない
			bool FindCoveredPosition(
				Engine::Vector3& position, const Engine::Vector3& coverNormal, const Engine::Vector3& facing, float maxOffset) const;
			//  positionの背中側（-coverNormal）にある面が、壁に沿ってどれだけ続いているかを測る。
			//! @param [in] position    測る位置
			//! @param [in] coverNormal 面の外向きの向き
			//! @param [in] limit       これだけ測ったら打ち切る幅
			//! @return positionを含む、隙間の無い範囲の幅。背中側に面が無ければ0
			float MeasureCoverWidth(const Engine::Vector3& position, const Engine::Vector3& coverNormal, float limit) const;
			//  positionの背中側の面が、カバーできる幅（m_minCoverWidth以上）を持つかを調べる。
			//! @param [in] position    調べる位置
			//! @param [in] coverNormal 面の外向きの向き
			//! @retval true  カバーできる幅がある（最小の幅が0以下なら、いつもtrue）
			//! @retval false 面が狭い
			bool IsCoverWideEnough(const Engine::Vector3& position, const Engine::Vector3& coverNormal) const;
			//  カバー中に壁を追うレイの高さを返す。
			//! @return 低い物陰なら腰の高さ、それ以外は胴の高さ（足元から）
			float GetFollowHeight() const noexcept;
			//  カバーに入る。
			//! @param [in] wallNormal 入る壁の外向きの水平な向き
			//! @param [in] input      入る前の移動入力の向き（向く側を決めるのに使う）
			void Enter(const Engine::Vector3& wallNormal, const Engine::Vector3& input);
			//  カバーを抜ける。
			void Exit();
			//  カバー中の構え（端から体を出す・低い物陰で立ち上がる・壁の途中で抜ける）を1フレームぶん進める。
			//! @param [in] deltaTime 進める秒数
			void UpdateAim(float deltaTime);
			//  カバー中に、カメラが肩越しに寄せる側を決める。
			void UpdateShoulderSide();
			//  角を回り込めるなら、回り込みを始める。
			//! @param [in] input 今の移動入力の向き。回り込んだ後に同じ入力を続けても抜けないよう覚える
			//! @retval true  回り込みを始めた
			//! @retval false 回り込める角が無い
			bool TryTurnCorner(const Engine::Vector3& input);
			//  内側の角（前に壁がある所）を探す。
			//! @param [out] outNormal 前の壁の法線
			//! @param [out] outEnd    回り込んだ先の位置
			//! @retval true  回り込める内側の角がある
			//! @retval false 無い
			bool FindInnerCorner(Engine::Vector3& outNormal, Engine::Vector3& outEnd);
			//  外側の角（壁の端の向こうに側面がある所）を探す。
			//! @param [out] outNormal 側面の法線
			//! @param [out] outEnd    角を回った先の位置
			//! @retval true  回り込める外側の角がある
			//! @retval false 無い
			bool FindOuterCorner(Engine::Vector3& outNormal, Engine::Vector3& outEnd);
			//  新しい面で、positionの近くに体が全部隠れる位置を探す。新しい面が低いかどうかで姿勢も合わせる。
			//! @param [in,out] position 探し始める位置。見つかれば、その位置へ書き換える
			//! @param [in]     normal   新しい面の外向きの向き
			//! @param [in]     facing   新しい面に沿って向く向き
			//! @retval true  見つかった
			//! @retval false 見つからなかった。姿勢は元へ戻す
			bool FindCoveredOnNewFace(Engine::Vector3& position, const Engine::Vector3& normal, const Engine::Vector3& facing);
			//  角の回り込みの道に沿って、1フレームぶん進める。
			//! @param [in] deltaTime 進める秒数
			void UpdateCornerTurn(float deltaTime);
			//  角の回り込みをやめ、押し続けた時間と覚えた入力を捨てる。
			void CancelCornerTurn() noexcept;
			//  Playerの位置を変え、カメラを同じフレームのうちに追従し直させる。
			//! @param [in] position 新しい位置
			void SetPositionAndRefollow(const Engine::Vector3& position);

			PlayerController* m_controller = nullptr;				//!< Playerの操作。同じGameObjectが所有する。
			const CharacterFigure* m_figure = nullptr;				//!< Playerの見た目。同じGameObjectが所有する。
			PlayerCamera* m_camera = nullptr;						//!< Playerを追うカメラ。Sceneが所有する。所有権は持たない。
			Engine::Component::Transform* m_transform = nullptr;	//!< Playerの位置と向き。同じGameObjectが所有する。
			float m_playerRadius = 15.0f;	//!< 体（当たり判定の円）の半径
			float m_reach = 12.0f;	//!< 壁へ届く距離（体の表面から）
			float m_pushSeconds = 0.2f;	//!< カバーに入る・角を回り込むまでに押し続ける秒数
			float m_maxAngle = DirectX::XMConvertToRadians(35.0f);	//!< 壁へ向かう向きとのずれの許容（ラジアン）
			float m_sideSpeed = 60.0f;	//!< 壁に沿って動く速さ
			float m_leanDistance = 32.0f;	//!< 端から体を出す距離
			float m_leanSeconds = 0.15f;	//!< 端から体を出す・戻すのにかける秒数

			float m_pushTimer = 0.0f;	//!< 壁へ向かって押し続けた秒数
			bool m_isLowCover = false;	//!< 低い物陰でカバーしているか
			bool m_wasCrouching = false;	//!< カバーに入る前にしゃがんでいたか（低い物陰を出る時に戻す）
			Engine::Vector3 m_lastValidPosition = Engine::Vector3::Zero;	//!< 体が全部壁の陰に入っていた最後の位置
			AimState m_aimState = AimState::None;	//!< 構えの様子
			Engine::Vector3 m_coverPosition = Engine::Vector3::Zero;	//!< 端から出る前のカバーの位置
			float m_leanBlend = 0.0f;	//!< 端から体を出している度合い（0〜1）
			float m_leanOutDistance = 0.0f;	//!< 端から体を出す距離（端で止まった位置から）
			//! 構えている間の、銃を向けている向き（カメラの水平の向き）を覚えているか。
			//! @detail 構えを離した時に、向けていた側を向くために覚える。
			bool m_hasAimForward = false;
			Engine::Vector3 m_aimForward = Engine::Vector3::Zero;	//!< 構えている間の、銃を向けている向き（カメラの水平の向き）
			//! 端から体を出す向き（出し始めた時に向いていた側）。
			//! @detail 出している間・戻る間にカバーの向きが変わっても、同じ向きで戻る。
			Engine::Vector3 m_leanDirection = Engine::Vector3::Zero;
			//! 壁の途中で構えてカバーを抜けた時の様子を覚えているか。
			//! @detail 構えを離して同じ壁へ入り直す時に、向く側を決めるために覚える。
			bool m_hasAimExit = false;
			Engine::Vector3 m_aimExitNormal = Engine::Vector3::Zero;	//!< 壁の途中で構えて抜けた時の、壁の向き
			Engine::Vector3 m_aimExitFacing = Engine::Vector3::Zero;	//!< 壁の途中で構えて抜けた時に、向いていた側
			Engine::Vector3 m_aimExitPosition = Engine::Vector3::Zero;	//!< 壁の途中で構えて抜けた時の位置
			float m_cornerSpeed = 180.0f;	//!< 角を回り込む時に動く速さ（units/s）
			float m_edgeMargin = 0.0f;	//!< 壁の端で止まる位置の余裕。体の前後の広がりへ足す
			//! カバーできる面の最小の幅。
			//! @detail 体の幅30の1.5倍。樽1本32・端末1台44には入らず、箱60・ロッカー50には入る。
			float m_minCoverWidth = 45.0f;
			float m_cornerPushTimer = 0.0f;	//!< 角で進む向きへ押し続けた秒数
			bool m_isTurningCorner = false;	//!< 角を回り込んでいる途中か
			//! 角を回り込む時に通る道（今の位置→角の外→回った先）。
			Engine::Vector3 m_cornerPath[3] = { Engine::Vector3::Zero, Engine::Vector3::Zero, Engine::Vector3::Zero };
			float m_cornerTravel = 0.0f;	//!< 角を回り込む道を進んだ距離
			//! 回り込んだ時の入力を覚えているか。
			//! @detail 同じ向きの入力が続く間は、新しい面から離れる方への入力として抜けない。
			bool m_hasCornerHeldInput = false;
			//! カバー中に、カメラへ最後に渡した寄せる側（+1＝右、-1＝左、0＝まだ渡していない）。
			float m_autoShoulderSide = 0.0f;
			Engine::Vector3 m_cornerHeldInput = Engine::Vector3::Zero;	//!< 回り込んだ時の入力の向き（長さ1）
		};
	} // namespace Component
} // namespace Game
