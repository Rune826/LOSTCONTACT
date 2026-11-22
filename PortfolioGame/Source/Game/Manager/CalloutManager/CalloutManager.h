#pragma once

#include <cstdint>
#include <vector>

#include "../../../Engine/Utility/CommonTypes.h"
#include "../../../Engine/Utility/NonCopyable.h"

namespace Game {
	namespace Manager {
		// 警備兵の声（内部の知らせ。実際の音は鳴らさない）を、届く仲間へ運ぶ「空気」の役。誰にも命令せず、何も決めない。
		// 声は、叫んだ位置から届く半径の内側にいる仲間へ、決めた遅れの後に届く（聞いて、何が起きたか分かるまでの間）。
		// 届いた声は、そのフレームの間だけ読める（BeginFrameで入れ替える）。届いたかの距離は、叫んだ時の位置と、
		// 聞く側の「そのフレームの始めの位置」（前のフレームの終わりの位置）で測るので、警備兵の更新の順に左右されない。
		// 時刻はこのManagerが数える（ゲームの時間。BeginFrameで進める）。記憶の「いつ知ったか」もこの時刻で持つ。
		class CalloutManager : public Engine::NonCopyable {
		public:
			enum class Kind : std::uint8_t {
				Alert,		// 発見の叫び。届いた起きている仲間は戦闘態勢になる（叫び直さない）
				Spotted,	// 居場所の叫び。見ている間、間隔ごとに。もう戦闘態勢・追跡の仲間だけが聞いて使う
				Intent,		// 行き先の宣言（自分が向かう所と役割）
			};

			struct Callout {
				Kind Type = Kind::Alert;
				std::uint32_t SpeakerId = 0;	// 叫んだ警備兵の番号（置いた順。自分の声を聞かないため・譲る順を決めるため）
				Engine::Vector3 SpeakerPosition = Engine::Vector3::Zero;	// 叫んだ時の位置
				float Radius = 0.0f;			// 届く半径（水平）
				float SentTime = 0.0f;			// 叫んだ時刻
				float ArriveTime = 0.0f;		// 届く時刻
				// 主人公について：見た（知った）位置と、その時刻。見た時の速さ（分からなければ0）。
				Engine::Vector3 Subject = Engine::Vector3::Zero;
				float ObservedTime = 0.0f;
				Engine::Vector3 SubjectVelocity = Engine::Vector3::Zero;
				// 行き先の宣言：向かう所・役割（呼ぶ側が決める番号）・決めた時刻・入る向き（行き先へ入る時の進む向き。長さ1か0）。
				Engine::Vector3 Destination = Engine::Vector3::Zero;
				std::uint8_t Role = 0;
				float DecidedTime = 0.0f;
				Engine::Vector3 EntryDirection = Engine::Vector3::Zero;
			};

			static CalloutManager& Instance()
			{
				static CalloutManager instance;
				return instance;
			}

			// フレームの最初に呼ぶ。時刻を進め、届く時刻になった声を「今届いている声」へ移す（前のフレームに届いた声は捨てる）。
			void BeginFrame(float deltaTime);
			// Sceneの開始・終了時と、自己検証の項目の始めに、届く途中の声と届いた声をすべて捨てる（時刻はそのまま）。
			void Clear() noexcept;

			// 叫ぶ。delaySecondsの後に届く。SentTime・ArriveTimeはここで決める。半径が0以下なら何もしない。
			void Emit(Callout callout, float delaySeconds);

			// このフレームに届いた声（叫んだ順）。聞く側が、自分との距離を見て使う。
			const std::vector<Callout>& GetArrived() const noexcept { return m_arrived; }
			// listenerPositionに、このcalloutが届いているか（半径の内側か）。
			static bool Reaches(const Callout& callout, const Engine::Vector3& listenerPosition) noexcept;

			// 今の時刻（秒。BeginFrameで進む）。
			float GetNow() const noexcept { return m_now; }
			// これまでに叫ばれた数（自己検証・調査用）。
			std::uint32_t GetEmittedCount() const noexcept { return m_emittedCount; }
			// 届く途中の声（ギズモで、声が飛ぶ線を描くのに使う）。
			const std::vector<Callout>& GetPending() const noexcept { return m_pending; }

		private:
			CalloutManager() = default;

			float m_now = 0.0f;
			std::vector<Callout> m_pending;	// まだ届いていない声（叫んだ順）
			std::vector<Callout> m_arrived;	// このフレームに届いた声
			std::uint32_t m_emittedCount = 0;
		};
	} // namespace Manager
} // namespace Game
