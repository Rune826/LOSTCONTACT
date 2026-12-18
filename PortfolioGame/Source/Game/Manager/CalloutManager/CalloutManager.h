//! @file CalloutManager.h
//! @brief Enemyの声（内部の知らせ）を、届く仲間へ運ぶCalloutManager

#pragma once

#include <cstdint>
#include <vector>

#include "../../../Engine/Utility/CommonTypes.h"
#include "../../../Engine/Utility/NonCopyable.h"

namespace Game {
	namespace Manager {
		//! Enemyの声（内部の知らせ。実際の音は鳴らさない）を、届く仲間へ運ぶ「空気」の役。誰にも命令せず、何も決めない。
		//! @detail 声は、叫んだ位置から届く半径の内側にいる仲間へ、決めた遅れの後に届く（聞いて、何が起きたか分かるまでの間）。
		//!
		//! 届いた声は、そのフレームの間だけ読める（BeginFrameで入れ替える）。
		//! 届いたかの距離は、叫んだ時の位置と、聞く側の「そのフレームの始めの位置」（前のフレームの終わりの位置）で測るので、
		//! Enemyの更新の順に左右されない。
		//!
		//! 時刻はこのManagerが数える（ゲームの時間。BeginFrameで進める）。記憶の「いつ知ったか」もこの時刻で持つ。
		class CalloutManager : public Engine::NonCopyable {
		public:
			//! 声の種類。
			enum class Kind : std::uint8_t {
				Alert,		//!< 発見の叫び。届いた起きている仲間は戦闘態勢になる（叫び直さない）
				Spotted,	//!< 居場所の叫び。見ている間、間隔ごとに。もう戦闘態勢・追跡の仲間だけが聞いて使う
				Intent,		//!< 行き先の宣言（自分が向かう所と役割）
				//! 見つからないの知らせ。最後に知った所を確かめたEnemyが、見つけられずに戦闘扱いを解く時に上げる。
				//! 同じ所を見張っていた仲間は、聞くと警戒へ移る
				AllClear,
			};

			//! 1つの声。叫んだEnemy・届く範囲と時刻と、種類ごとの中身を持つ。
			struct Callout {
				Kind Type = Kind::Alert;		//!< 声の種類
				//! 叫んだEnemyの番号（置いた順。自分の声を聞かないため・譲る順を決めるため）
				std::uint32_t SpeakerId = 0;
				Engine::Vector3 SpeakerPosition = Engine::Vector3::Zero;	//!< 叫んだ時の位置
				float Radius = 0.0f;			//!< 届く半径（水平）
				float SentTime = 0.0f;			//!< 叫んだ時刻
				float ArriveTime = 0.0f;		//!< 届く時刻

				//! Playerについて：見た（知った）位置。
				Engine::Vector3 Subject = Engine::Vector3::Zero;
				float ObservedTime = 0.0f;		//!< Playerを見た（知った）時刻
				//! Playerを見た時の速さ（分からなければ0）。
				Engine::Vector3 SubjectVelocity = Engine::Vector3::Zero;

				//! 行き先の宣言：向かう所。
				Engine::Vector3 Destination = Engine::Vector3::Zero;
				std::uint8_t Role = 0;			//!< 行き先の宣言：役割（呼ぶ側が決める番号）
				float DecidedTime = 0.0f;		//!< 行き先の宣言：決めた時刻
				//! 行き先の宣言：入る向き（行き先へ入る時の進む向き。長さ1か0）。
				Engine::Vector3 EntryDirection = Engine::Vector3::Zero;
				//! 行き先の宣言：見失った後に名乗った、最後に知った位置までの道のり（確かめる役を決める時に比べる）。負は名乗っていない。
				float ClaimDistance = -1.0f;
			};

			//! CalloutManagerのインスタンスを取得する静的メソッド。
			//! @return ただ1つのCalloutManager
			static CalloutManager& Instance()
			{
				static CalloutManager instance;
				return instance;
			}

			//  フレームの最初に呼ぶ。時刻を進め、届く時刻になった声を「今届いている声」へ移す。
			//! @param [in] deltaTime 進める秒数。有限で正の時だけ進める
			void BeginFrame(float deltaTime);
			//  届く途中の声と届いた声をすべて捨てる（時刻はそのまま）。
			void Clear() noexcept;

			//  叫ぶ。delaySecondsの後に届く。
			//! @param [in] callout      叫ぶ声。SentTime・ArriveTimeはここで決めるので、入れなくてよい。半径が0以下なら何もしない
			//! @param [in] delaySeconds 届くまでの秒数。0以下か有限でなければ、次のBeginFrameで届く
			void Emit(Callout callout, float delaySeconds);

			//! このフレームに届いた声（叫んだ順）を返す。
			//! @detail 聞く側が、自分との距離を見て使う。
			//! @return このフレームに届いた声
			const std::vector<Callout>& GetArrived() const noexcept { return m_arrived; }
			//  listenerPositionに、このcalloutが届いているか（半径の内側か）を調べる。
			//! @param [in] callout          調べる声
			//! @param [in] listenerPosition 聞く側の位置
			//! @retval true  水平の距離が届く半径の内側（縁を含む）
			//! @retval false 届く半径の外側
			static bool Reaches(const Callout& callout, const Engine::Vector3& listenerPosition) noexcept;

			//! 今の時刻を返す。
			//! @return 今の時刻（秒。BeginFrameで進む）
			float GetNow() const noexcept { return m_now; }
			//! これまでに叫ばれた数を返す（自己検証・調査用）。
			//! @return これまでに叫ばれた数
			std::uint32_t GetEmittedCount() const noexcept { return m_emittedCount; }
			//! 届く途中の声を返す。
			//! @detail ギズモで、声が飛ぶ線を描くのに使う。
			//! @return まだ届いていない声（叫んだ順）
			const std::vector<Callout>& GetPending() const noexcept { return m_pending; }

		private:
			//! Instance()からのみ生成できるよう、コンストラクタを非公開にする。
			CalloutManager() = default;

			float m_now = 0.0f;					//!< 今の時刻（秒。BeginFrameで進む）
			std::vector<Callout> m_pending;		//!< まだ届いていない声（叫んだ順）
			std::vector<Callout> m_arrived;		//!< このフレームに届いた声
			std::uint32_t m_emittedCount = 0;	//!< これまでに叫ばれた数
		};
	} // namespace Manager
} // namespace Game
