#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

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
		class EnemyController;
		class EnemyVision;
		class PlayerCamera;
		class PlayerController;
		class PlayerCover;
		class PlayerFootsteps;
		class PlayerHiding;
		class PlayerTranquilizer;
		class StageFlow;

		// 実際のゲームの中で、鬼の気づき・主人公の速さ・追跡からの逃走・捕獲を決まった配置で測り、
		// 企画書の初版値どおりかを確かめる自己検証。起動引数に --selftest を付けたDebugビルドだけで動く。
		// 自己検証の間は消音（AudioManager）なので、足音は数えるだけで一度も鳴らさない。
		// 結果は実行フォルダの selftest_result.txt とコンソールへ出し、全項目が終わるとゲームを閉じる。
		// 主人公・鬼・ステージ進行・低い物陰は別GameObjectの非所有参照。Sceneはこれを最初に破棄する。
		class SelfTest final : public Engine::Component::Component {
		public:
			struct EnemyRefs {
				EnemyController* Controller = nullptr;
				EnemyVision* Vision = nullptr;
				Engine::Component::Transform* Body = nullptr;
			};

			struct Targets {
				Engine::Component::Transform* Player = nullptr;
				PlayerController* PlayerControl = nullptr;
				PlayerFootsteps* Footsteps = nullptr;
				PlayerHiding* Hiding = nullptr;
				PlayerTranquilizer* Tranquilizer = nullptr;
				CharacterFigure* PlayerFigure = nullptr;
				PlayerCover* Cover = nullptr;
				PlayerCamera* Camera = nullptr;
				std::vector<EnemyRefs> Enemies;	// [0]=鬼A（検証中は端へ退かす）、[1]=鬼B（検証に使う）
				StageFlow* Stage = nullptr;
				Engine::Component::Transform* LowCover = nullptr;	// 低い物陰。使わない間は床の下へ退かす
				Engine::Component::Transform* CornerBox = nullptr;	// 角を回り込む確認用の高い箱。使わない間は床の下へ退かす
				Engine::Component::Transform* BarrelA = nullptr;	// 小物の樽（ステージと同じ作り）。使わない間は床の下へ退かす
				Engine::Component::Transform* BarrelB = nullptr;	// 2本目の樽
			};

			// 起動引数に --selftest が付いているか。
			static bool IsRequested() noexcept;

			explicit SelfTest(Targets targets) noexcept;

			void Init() override;
			// Eキーで隠れるのと同じ時（Updateの中、主人公のLateUpdateより前）に頼まれた操作をする。
			void Update(float deltaTime) override;
			void LateUpdate(float deltaTime) override;
			void Uninit() override;

		private:
			enum class CaseKind {
				Fill,			// 気づきゲージが満タンになるまでの秒数を測る。
				NoFill,			// 一定時間、気づきゲージが溜まらないことを確かめる。
				Speed,			// 主人公の移動の速さを測る。
				FigureHeight,	// 見た目の人型の背丈（立ち・しゃがみ）と、歩き・走りでモーションの進む速さが実際の速さと合う（足が滑らない）ことを確かめる。
				CoverEnter,		// 壁へ押し続けるとカバーに入り、肩を壁に付けて壁に沿った向きを向くことを確かめる。
				CoverEnterNearEdge,	// 壁の端の近くで押しても、体が全部壁の陰に入る所まで寄ってカバーに入ることを確かめる。
				CoverSlide,		// カバー中は壁に沿って動いて進む向きを向き（足音なし）、体が全部壁の陰に入る所で止まることを確かめる。
				CoverEdgeAim,	// 壁の端で構えると体を端の外へ出して撃て、離すと元の位置のカバーへ戻ることを確かめる。
				CoverMiddleAim,	// 壁の途中で構えるとカバーを抜けることを確かめる。
				CoverReenterFacing,	// 壁の途中で構えてカバーを抜け、離して壁へ押し続けると、構える前と同じ向きで入り直すことを確かめる。
				CoverTurn,		// カバー中に向きを変える時、壁の側を向かずに壁と反対側を回ることを確かめる。
				CoverTurnCamera,	// カバー中に向きを変えると、視点の寄せる側が、Fキーの切り替えよりゆっくり、折り返さずに反対へ移ることを確かめる。
				CoverTurnBody,	// カバーで止まった所から反対へ短く入力しても、見た目の体が壁の外を向いたままで、向きが飛ばないことを確かめる。
				CoverEdgeHidden,	// 壁の端でカバーしている間は壁の向こうの鬼に見つからず、体を出すと見つかることを確かめる。
				CoverLowExit,	// 低い物陰ではしゃがんでカバーし、構えると立ち上がり、離すとしゃがみに戻り、離れる方へ入力すると抜けることを確かめる。
				CoverCornerInner,	// 内側の角でさらに押すと、前の壁へ移って向きを変えることを確かめる。
				CoverCornerOuter,	// 箱の角でさらに押すと、角を回って側面へ移り、同じ入力を続けても抜けないことを確かめる。
				CoverNarrow,	// 体の幅と変わらない細い物にはカバーに入らず、同じ物を体より広くすると入ることを確かめる。
				CoverBarrels,	// 小物の樽1本にはカバーに入らず、2本を隙間なく並べると入ることを確かめる。
				ShoulderSwitch,	// 構えていない時も視点が横へ寄り、側を替えると反対へ移り、距離（見える広さ）は変わらないことを確かめる。
				ChaseEscape,	// 追跡されてから走ると、鬼との距離が開くことを確かめる。
				Capture,		// 追跡中に立ち止まると捕まることを確かめる。
				NoiseRange,		// 足音の物音が、決めた半径の内側には届き、外側には届かないことを確かめる。
				NoiseSilent,	// 物音が出ていないことを確かめる。
				StepCount,		// 足音を鳴らす回数（間隔）と、消音中は実際には鳴らないことを確かめる。
				Investigate,	// 物音を聞いた鬼が、調べに行き、捜索して、巡回へ戻ることを確かめる。
				MuteCheck,		// 自己検証の間、音を一度も鳴らしていないことを確かめる。
				SoundAsset,		// 足音のWAVを読み込め、音声の出力先も作れていることを確かめる（鳴らさない）。
				LightCulling,	// 描画を軽くするために明かりを省く計算が、光の届く所を落とさないことを確かめる（計算だけ。描かない）。
				OverlayGlyphs,	// 結果の表示（見出し・案内）に出す字を、Fontが全部持っていることを確かめる（見出しのFontは字を絞っている）。
				HideEnter,		// 隠れ場所の正面で隠れられることを確かめる。
				HideTooFar,		// 隠れ場所から遠いと隠れられないことを確かめる。
				HideFromCover,	// 隠れ場所にカバーしたまま隠れても、正面に立って隠れる（カバーの位置へ戻されない）ことを確かめる。
				HideExitSeen,	// 隠れ場所から出ると正面に姿が戻り、また鬼に見つかることを確かめる。
				HideSeenEntering,	// 隠れる瞬間を見ていた鬼には、すぐ見つかることを確かめる。
				HideEnterMoment,	// 見られたかは、前のフレームではなく隠れるその瞬間の視線で決まることを確かめる。
				HideNotCaught,	// 見られずに隠れていれば、追ってきた鬼がそばまで来ても捕まらないことを確かめる。
				GoalCorner,		// 目標地点の角の斜め外側では、体が触れるまでクリアにならないことを確かめる。
				Clear,			// 目標地点に触れた瞬間にクリアになり、止まって結果が出ることを確かめる。
				TranqNoAim,		// 構えていないと麻酔銃を撃てないことを確かめる。
				TranqHit,		// 構えて撃つと正面の鬼に当たって眠り、弾が減り、発射音が出て、眠る間は見ないことを確かめる。
				TranqWake,		// 眠った鬼が決めた秒数で起き、撃たれた位置の方を向いて不審になることを確かめる。
				TranqMiss,		// 外れた弾が当たった位置で着弾音を出すことを確かめる。
				TranqCooldown,	// 次の発射まで間隔があき、弾が0なら撃てないことを確かめる。
				TranqHidden,	// 隠れている間は構えられず、撃てないことを確かめる。
				WeaponModel,	// 構えると麻酔銃が手に出て前を向き、左手が添えられ、離すと消える。警備兵はライフルを両手で持つ
				CameraAimFraming,	// 構えると視点が上がって画角が狭まり（ズーム）、離すと戻ることを確かめる。
			CameraPosture,	// 見る高さが、立ち→しゃがみ→匍匐の順に低くなり、しゃがんで構えるとしゃがんだ構えの高さになることを確かめる。
				CameraSmoothing,	// 視点の回転と追従が、飛ばずに滑らかに追い付き、置き直しでは一瞬で合うことを確かめる。
				TranqAllyNotice,	// 眠っている鬼を見た鬼が、そのそばまで調べに行くことを確かめる（眠り1回に1度）。
				ProneControl,	// Ctrlの短押しでしゃがみ・立ち、長押しで伏せ、伏せる途中は動けず、匍匐中は構えられず足音が出ず、
								// 短押しでしゃがみへ起き、Shiftで走ると立ち上がってから走ることを確かめる。
			ProneCrawlLimbs,	// 匍匐で這う間、両膝が交互に曲がり、手のひらが床に付き（床に付いている間は地面に対して滑らず）、指が前を向くことを確かめる。
			ProneWall,		// 匍匐で壁へ這い寄ると頭が壁の手前で止まり、壁際で伏せると見た目の体が壁から離れる向きへずれ、
							// 壁の方へ向きを変えようとしても、体が壁に入る手前の向きで止まることを確かめる。
			};

			struct Case {
				std::string Name;
				CaseKind Kind = CaseKind::Fill;
				std::function<void()> Setup;
				float Expected = 0.0f;	// Speedは速さ、NoiseRangeは半径、StepCountは間隔。Fillは配置から計算する。
				float Tolerance = 0.0f;
			};

			void BuildCases();
			void StartCase();
			void UpdateCase(float deltaTime);
			void FinishCase(bool passed, const std::string& detail);
			void FinishAll();

			// 麻酔銃の項目で、構えてから撃とうとする。構えの切り替えが終わるまで待ち、撃つと段階を進める。
			// 撃てたらtrue（このフレームで直前の1発が確定している）。
			bool AimAndFire(float deltaTime);

			// 配置の補助。yawは+Zを0とした向き（ラジアン）。
			void PlaceEnemy(std::size_t index, const Engine::Vector3& position, float yaw, bool halted);
			void ParkEnemies();
			void PlacePlayer(const Engine::Vector3& position, bool crouching);
			void PlaceLowCover(const Engine::Vector3& position);
			void HideLowCover();
			void ResetAllAwareness();
			float GetEnemyDistance(std::size_t index) const noexcept;
			// 企画書「鬼の視界（初版の値）」「走る・しゃがむ（初版の値）」から、満タンまでの秒数を求める。
			float ExpectedFillSeconds(float distance) const noexcept;

			Targets m_targets;
			std::vector<Case> m_cases;
			std::vector<std::string> m_results;
			std::size_t m_caseIndex = 0;
			bool m_isCaseStarted = false;
			bool m_isFinished = false;
			float m_caseTime = 0.0f;
			int m_phase = 0;
			float m_phaseTime = 0.0f;
			float m_recordedDistance = 0.0f;
			float m_recordedSide = 0.0f;		// 構えた時の、視点の肩の側（右が正）
			Engine::Vector3 m_startPosition = Engine::Vector3::Zero;
			std::uint64_t m_startStepCount = 0;
			std::uint64_t m_startPlayRequests = 0;
			std::uint64_t m_startPlayed = 0;
			float m_minimumDistance = 0.0f;
			// 項目ごとのフレーム数と、1フレームの経過時間の最大（遅いフレームが結果に効いたかを見る）。
			int m_caseFrames = 0;
			float m_caseMaxDeltaTime = 0.0f;
			// 物音を調べる項目。項目を始めた時の鬼の状態、調べている間に一番近づいた距離、調べ終えた時の記録。
			int m_investigateStartState = 0;
			float m_investigateMinimum = 0.0f;
			float m_investigateEndDistance = 0.0f;
			float m_investigateTargetGap = 0.0f;
			bool m_investigateArrived = false;
			int m_investigateRetargets = 0;
			Engine::Vector3 m_noisePosition = Engine::Vector3::Zero;
			bool m_toggleResult = false;
			// 壁の端で構える項目。壁に沿って進む向き（東が+1、西が-1）と、構えを離して戻る間に体が進む向きから一番それた時の内積。
			float m_edgeDirection = 1.0f;
			float m_minimumFacingDot = 1.0f;
			// 構えている間に銃を向ける側（0なら壁の方＝北へまっすぐ、+1なら東寄り、-1なら西寄りへ45°）。
			float m_aimSide = 0.0f;
			bool m_isToggleInUpdateRequested = false;	// 次のUpdateで隠れ場所に出入りする（Eキーと同じ時）
			bool m_isEarlyFireBlocked = false;	// 発射の間隔の少し手前で、撃てなかったか
			bool m_sawChase = false;
			// 麻酔銃の項目。カメラの向き、撃つ前の発射回数と時刻、眠りの記録。
			float m_viewYaw = 0.0f;
			float m_viewPitch = 0.0f;
			std::uint32_t m_startShotCount = 0;
			std::uint32_t m_requestShotCount = 0;
			float m_maximumAwareness = 0.0f;
			float m_shotTime = 0.0f;
			std::string m_note;
			// 起動してから、最初の項目を始めるまでに待った時間。
			float m_warmupTime = 0.0f;
			// カメラの滑らかさの項目。回す前の視点の向き、動かした量、ここまでの確認が全部通っているか。
			float m_cameraStartYaw = 0.0f;
			float m_cameraMoved = 0.0f;
			bool m_isCameraSmoothOk = true;
			// カバーで向きを変える滑らかさの項目。直前のフレームの値（寄せる側、または見た目の体のヨー）、1秒あたりの変化の最大、
			// 壁の外向きからのずれの最大、Fキーの切り替えなら着いている時刻での寄せる側、変化の向きが途中で逆にならなかったか。
			float m_turnPrevious = 0.0f;
			float m_turnMaxSpeed = 0.0f;
			float m_turnMaxDeviation = 0.0f;
			float m_turnEarlySide = 0.0f;
			bool m_hasTurnEarlySide = false;
			bool m_isTurnMonotonic = true;
			// 匍匐の操作の項目。段階ごとの確認が全部通っているか、伏せる・起きる途中の位置、途中で動いた距離の最大。
			bool m_isProneOk = true;
			// 匍匐の手足の項目。左右の膝の一番の曲がり（度）と、その時刻、手が床に付いている間に地面に対して動いた距離と秒数、
			// 手の一番低い高さ、指が前を向いていなかった回数、前のフレームの手の位置と床に付いていたか。
			float m_kneeMax[2] = { 0.0f, 0.0f };
			float m_kneeMaxTime[2] = { 0.0f, 0.0f };
			float m_handSlide[2] = { 0.0f, 0.0f };
			float m_handStanceTime[2] = { 0.0f, 0.0f };
			float m_handLowest = 1.0e9f;
			int m_fingerMisses = 0;
			int m_fingerSamples = 0;
			Engine::Vector3 m_handPrevious[2];
			bool m_wasHandPlanted[2] = { false, false };
			Engine::Vector3 m_pronePosition = Engine::Vector3::Zero;
			float m_proneLockedMove = 0.0f;
			int m_failedCount = 0;
		};
	} // namespace Component
} // namespace Game
