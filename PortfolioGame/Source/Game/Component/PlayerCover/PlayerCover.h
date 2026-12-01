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

		// 主人公のカバー（企画書「カバー（初版の値）」。操作感はメタルギアソリッドVが手本）。
		// 壁・柱・箱・ロッカー（Wallレイヤー）へ向かって移動入力を押し続けると（走っている間は除く）、肩を壁に付けてカバーに入る。
		// 入れるのは、体より広い面だけ（面の幅が「カバーできる面の最小の幅」以上）。樽1本のような細い物には入らず、
		// 2本を隙間なく並べた所のように、同じ向きの面が続いていれば入れる。
		// カバー中はPlayerControllerが壁に沿って動かして進む向きを向かせ、このComponentが体が全部壁の陰に入る所で止める。
		// 「体」は当たり判定の円だけでなく、見た目の人型（腰を落として前かがみになった頭・肩・腕）の広がりも含む。
		// 壁の端で構えると端の外へ体を出し、腰の高さの箱で構えると立ち上がって狙える。構えを離すと元のカバーへ戻る。
		// 角でさらに押し続けると、隣の面へ回り込む（外側の角は角を回って側面へ、内側の角は前の壁へ）。体が全部隠れる面だけ。
		// 壁の途中で構えた時、離れる方へ入力した時、操作が止まった時（隠れる・決着）は抜ける。カバー中という状態の表示は出さない（見た目の姿勢で分かる）。
		// 入る判定は同じフレームのPlayerController::Updateが決めた入力の向きを読むので、PlayerControllerの直後に追加する。
		class PlayerCover final : public Engine::Component::Component {
		public:
			// カバーから構えている時の様子。
			enum class AimState {
				None,		// 構えていない（または壁の途中で構えて抜けた）
				LeanOut,	// 壁の端から体を外へ出して構えている
				PopUp,		// 低い物陰から立ち上がって構えている
			};

			// controllerは同じGameObjectのPlayerController。playerRadiusは体の半径。
			PlayerCover(PlayerController* controller, float playerRadius) noexcept;

			void Init() override;
			void Update(float deltaTime) override;
			void LateUpdate(float deltaTime) override;
			void Uninit() override;

			// 壁へ届く距離（体の表面から）、押し続ける秒数、壁へ向かう向きとのずれの許容（ラジアン）。
			void SetEnterParameters(float reach, float pushSeconds, float maxAngle) noexcept;
			// 壁に沿って動く速さ（低い物陰ではしゃがみの速さと小さい方）。
			void SetSideSpeed(float speed) noexcept;
			// 端から体を出す距離と、出す・戻すのにかける秒数。
			void SetLeanParameters(float distance, float seconds) noexcept;
			// 角を回り込む時に動く速さ（units/s）。
			void SetCornerSpeed(float speed) noexcept;
			// 壁の端で止まる位置の余裕（ワールド単位）。体の前後の広がりへ足す。正なら端の手前で止まり、負なら端へ寄る（体が端から出る）。
			// 0なら、見た目の体が全部壁の陰に入るぎりぎりの所で止まる。
			void SetEdgeMargin(float margin) noexcept;
			float GetEdgeMargin() const noexcept { return m_edgeMargin; }
			// カバーできる面の最小の幅（ワールド単位）。面（同じ向きの壁が隙間なく続く範囲）がこれより狭い物にはカバーしない。0なら幅を見ない。
			void SetMinCoverWidth(float width) noexcept;
			float GetMinCoverWidth() const noexcept { return m_minCoverWidth; }
			// 見た目の人型。体が壁の陰に入るかを、その広がりでも確かめる。同じGameObjectが所有する（nullptrなら当たり判定の円だけ）。
			void SetFigure(const CharacterFigure* figure) noexcept { m_figure = figure; }
			// 主人公を追うカメラ。カメラのLateUpdateは主人公より先に走るので、LateUpdateで位置を直した時に追従し直させる。
			// Sceneが所有し、主人公より先に破棄する（破棄の後に更新は走らない）。nullptrなら追従し直さない。
			void SetCamera(PlayerCamera* camera) noexcept { m_camera = camera; }

			bool IsInCover() const noexcept;
			// 低い物陰でしゃがんでカバーしているか。
			bool IsLowCover() const noexcept { return m_isLowCover; }
			AimState GetAimState() const noexcept { return m_aimState; }
			// 角を回り込んでいる途中か。
			bool IsTurningCorner() const noexcept { return m_isTurningCorner; }
			// 今の位置で、進む向きの先に壁が無い（壁の端にいる）か。
			bool IsAtEdge() const;
			// 端から体を出して構えている時の、出す距離（端で止まった位置から）。体の前の広がりが円より大きい分だけ足す。
			float GetLeanOutDistance() const noexcept { return m_leanOutDistance; }
			// 壁coverNormalにカバーして向きfacingを向いた時、体が位置から前・後ろへどこまで出ているか
			// （当たり判定の半径と、見た目のカバーで落ち着いた姿勢の広がりの大きい方）。
			void GetBodyExtents(const Engine::Vector3& coverNormal, const Engine::Vector3& facing, float& outFront, float& outBack) const noexcept;
			// 構えを離した後に向く側。銃を向けていた向きが、壁に沿ったどちらかの側へはっきり寄っていればその側、
			// 壁の方（どちらとも言えない向き）なら、構える前に向いていた側（previousFacing）。
			Engine::Vector3 GetFacingAfterAim(const Engine::Vector3& coverNormal, const Engine::Vector3& previousFacing) const noexcept;

			// カバーに入る条件・動く速さ・体を出す距離を、主人公の調整値として出す。
			const char* GetTypeName() const noexcept override { return "PlayerCover"; }
			void Reflect(Engine::Reflection::PropertyVisitor& visitor) override;

		private:
			// 位置positionから向きdirectionへ、高さheightで壁を探す。見つかれば壁の外向きの水平な法線と距離を返す。
			bool FindWall(
				const Engine::Vector3& position, const Engine::Vector3& direction, float height, float length,
				Engine::Vector3& outNormal, float& outDistance) const;
			// 体の中心と、壁に沿った前後の端（見た目の広がりを含む）の3か所すべてで、背中側（-coverNormal）に同じ向きの壁があるか（体が全部壁の陰か）。
			bool IsBodyCovered(const Engine::Vector3& position, const Engine::Vector3& coverNormal, const Engine::Vector3& facing) const;
			// positionから壁に沿って1ずつ左右交互に、maxOffsetまでずらして、体が全部壁の陰に入る一番近い位置を探す。
			bool FindCoveredPosition(
				Engine::Vector3& position, const Engine::Vector3& coverNormal, const Engine::Vector3& facing, float maxOffset) const;
			// positionの背中側（-coverNormal）にある面が、壁に沿ってどれだけ続いているか（positionを含む、隙間の無い範囲の幅）。
			// 別々の物でも、同じ向きの面が隙間なく並んでいれば続きとして数える。limitまで測ったら打ち切る。
			float MeasureCoverWidth(const Engine::Vector3& position, const Engine::Vector3& coverNormal, float limit) const;
			// positionの背中側の面が、カバーできる幅（m_minCoverWidth以上）を持つか。
			bool IsCoverWideEnough(const Engine::Vector3& position, const Engine::Vector3& coverNormal) const;
			float GetFollowHeight() const noexcept;
			void Enter(const Engine::Vector3& wallNormal, const Engine::Vector3& input);
			void Exit();
			void UpdateAim(float deltaTime);
			// カバー中に、カメラが肩越しに寄せる側を決める。向いている側（端から体を出している間は、出した側）と、壁から離れる側が
			// 画面の左なら左、右なら右。決めた側が変わった時だけカメラへ渡す（その後にプレイヤーがFで替えた側は、次に変わるまで残る）。
			// カバーを出たら、プレイヤーが選んでいる側へ戻す。
			void UpdateShoulderSide();
			// 角：今の位置で、内側の角（前に壁）か外側の角（壁の端の向こうに側面）があり、回り込んだ先で体が全部隠れるなら始める。
			bool TryTurnCorner(const Engine::Vector3& input);
			// 内側の角。前の壁の法線と、回り込んだ先の位置を返す。
			bool FindInnerCorner(Engine::Vector3& outNormal, Engine::Vector3& outEnd);
			// 外側の角。側面の法線と、角を回った先の位置を返す。
			bool FindOuterCorner(Engine::Vector3& outNormal, Engine::Vector3& outEnd);
			// 新しい面（normal・facing）で、startの近くに体が全部隠れる位置を探す。新しい面が低いかどうかで姿勢も合わせる。
			// 見つからなければ姿勢を元へ戻してfalse。
			bool FindCoveredOnNewFace(Engine::Vector3& position, const Engine::Vector3& normal, const Engine::Vector3& facing);
			void UpdateCornerTurn(float deltaTime);
			void CancelCornerTurn() noexcept;
			// LateUpdateで主人公の位置を変えた後、カメラを同じフレームのうちに追従し直させる。
			void SetPositionAndRefollow(const Engine::Vector3& position);

			PlayerController* m_controller = nullptr;				// 同じGameObjectが所有する。
			const CharacterFigure* m_figure = nullptr;				// 同じGameObjectが所有する。
			PlayerCamera* m_camera = nullptr;						// Sceneが所有する。所有権は持たない。
			Engine::Component::Transform* m_transform = nullptr;	// 同じGameObjectが所有する。
			float m_playerRadius = 15.0f;
			float m_reach = 12.0f;
			float m_pushSeconds = 0.2f;
			float m_maxAngle = DirectX::XMConvertToRadians(35.0f);
			float m_sideSpeed = 60.0f;
			float m_leanDistance = 32.0f;
			float m_leanSeconds = 0.15f;

			float m_pushTimer = 0.0f;
			bool m_isLowCover = false;
			bool m_wasCrouching = false;
			Engine::Vector3 m_lastValidPosition = Engine::Vector3::Zero;
			// 構えの様子。端から出る前のカバーの位置と、出している度合い（0〜1）。
			AimState m_aimState = AimState::None;
			Engine::Vector3 m_coverPosition = Engine::Vector3::Zero;
			float m_leanBlend = 0.0f;
			float m_leanOutDistance = 0.0f;
			// 構えている間の、銃を向けている向き（カメラの水平の向き）。構えを離した時に、向けていた側を向くために覚える。
			bool m_hasAimForward = false;
			Engine::Vector3 m_aimForward = Engine::Vector3::Zero;
			// 端から体を出す向き（出し始めた時に向いていた側）。出している間・戻る間にカバーの向きが変わっても、同じ向きで戻る。
			Engine::Vector3 m_leanDirection = Engine::Vector3::Zero;
			// 壁の途中で構えてカバーを抜けた時の、壁の向き・向いていた側・位置。構えを離して同じ壁へ入り直す時に、向く側を決めるために覚える。
			bool m_hasAimExit = false;
			Engine::Vector3 m_aimExitNormal = Engine::Vector3::Zero;
			Engine::Vector3 m_aimExitFacing = Engine::Vector3::Zero;
			Engine::Vector3 m_aimExitPosition = Engine::Vector3::Zero;
			// 角の回り込み。押し続けた時間、途中か、通る道（今の位置→角の外→回った先）と進んだ距離。
			float m_cornerSpeed = 180.0f;
			float m_edgeMargin = 0.0f;	// 壁の端で止まる位置の余裕。体の前後の広がりへ足す
			float m_minCoverWidth = 45.0f;	// カバーできる面の最小の幅（体の幅30の1.5倍。樽1本32・端末1台44には入らず、箱60・ロッカー50には入る）
			float m_cornerPushTimer = 0.0f;
			bool m_isTurningCorner = false;
			Engine::Vector3 m_cornerPath[3] = { Engine::Vector3::Zero, Engine::Vector3::Zero, Engine::Vector3::Zero };
			float m_cornerTravel = 0.0f;
			// 回り込んだ時の入力。同じ向きの入力が続く間は、新しい面から離れる方への入力として抜けない。
			bool m_hasCornerHeldInput = false;
			// カバー中に、カメラへ最後に渡した寄せる側（+1＝右、-1＝左、0＝まだ渡していない）。
			float m_autoShoulderSide = 0.0f;
			Engine::Vector3 m_cornerHeldInput = Engine::Vector3::Zero;
		};
	} // namespace Component
} // namespace Game
