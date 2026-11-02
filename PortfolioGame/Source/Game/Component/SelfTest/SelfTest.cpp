#include "SelfTest.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cwchar>
#include <fstream>
#include <utility>

#include "../EnemyController/EnemyController.h"
#include "../EnemyVision/EnemyVision.h"
#include "../PlayerController/PlayerController.h"
#include "../PlayerFootsteps/PlayerFootsteps.h"
#include "../PlayerHiding/PlayerHiding.h"
#include "../../Manager/NoiseManager/NoiseManager.h"
#include "../StageFlow/StageFlow.h"
#include "../StageResultOverlay/StageResultOverlay.h"
#include "../../../Engine/Application/Application.h"
#include "../../../Engine/Component/Transform/Transform.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Manager/AudioManager/AudioManager.h"
#include "../../../Engine/Resource/Sound/SoundResource.h"
#include "../../../Engine/Utility/Debug.h"

namespace Game {
	namespace Component {
		namespace {
			constexpr const wchar_t* SelfTestArgument = L"--selftest";
			constexpr const char* ResultFileName = "selftest_result.txt";
			constexpr const char* FootstepSoundPath = "Assets/Sounds/Footstep.wav";
			constexpr std::size_t EnemyA = 0;
			constexpr std::size_t EnemyB = 1;

			// 企画書の初版値。検証側でも書いておき、実装の値がずれたら失敗として気づけるようにする。
			constexpr float SpecViewDistance = 600.0f;
			constexpr float SpecNearDistance = 150.0f;
			constexpr float SpecNearFillSeconds = 0.5f;
			constexpr float SpecFarFillSeconds = 2.0f;
			constexpr float SpecCrouchMultiplier = 0.5f;
			constexpr float SpecRunMultiplier = 1.5f;
			constexpr float SpecWalkSpeed = 60.0f;
			constexpr float SpecRunSpeed = 110.0f;
			constexpr float SpecCrouchSpeed = 30.0f;
			constexpr float SpecWalkNoiseRadius = 100.0f;
			constexpr float SpecRunNoiseRadius = 250.0f;
			constexpr float SpecWalkStepInterval = 0.5f;
			constexpr float SpecRunStepInterval = 0.3f;
			constexpr float SpecHearingReactSeconds = 0.5f;

			// 実時間のフレームで測るため、2フレームぶんの誤差を許す。
			constexpr float FillTolerance = 0.04f;
			constexpr float NoFillSeconds = 3.0f;
			constexpr float SpeedMeasureSeconds = 1.0f;
			constexpr float ChaseStartTimeout = 3.0f;
			constexpr float EscapeRunSeconds = 2.0f;
			constexpr float EscapeMinimumGain = 60.0f;
			constexpr float CaptureTimeout = 8.0f;
			// 物音の半径は、内側・外側へこの距離だけずらした点で確かめる。
			constexpr float NoiseRangeMargin = 5.0f;
			constexpr float NoiseCheckDelay = 0.2f;
			constexpr float StepMeasureSeconds = 1.6f;
			constexpr float InvestigateTimeout = 30.0f;
			constexpr float InvestigateArriveTolerance = 25.0f;
			// 隠れ場所の検証は、西の外壁の前で東を向く隠れ場所（中心(-45,300)）を使う。正面の立ち位置は(-5,300)。
			const Engine::Vector3 LockerFront(-5.0f, 0.0f, 300.0f);
			// 鬼Bは正面から東へ150離れた所で、西（隠れ場所の方）を向いて立つ。
			const Engine::Vector3 LockerWatcherPosition(145.0f, 0.0f, 300.0f);
			constexpr float SpecUseDistance = 60.0f;
			constexpr float HideCheckDelay = 0.05f;
			constexpr float HideWaitBeforeExit = 0.5f;
			constexpr float SeenEnteringTimeout = 0.3f;
			constexpr float NotCaughtWatchSeconds = 6.0f;
			// 目標地点は中心(600,600)・一辺60。主人公（半径15）を南から北へ歩かせ、Z=555で体が触れるはず。
			const Engine::Vector3 ClearStartPosition(600.0f, 0.0f, 500.0f);
			constexpr float SpecGoalTouchZ = 600.0f - 30.0f - 15.0f;
			constexpr float GoalTouchTolerance = 2.5f;
			constexpr float ClearTimeout = 3.0f;
			constexpr float ResultFadeWait = 0.6f;

			constexpr float FaceForward = 0.0f;					// +Z
			constexpr float FaceBackward = Engine::PI;			// -Z
			constexpr float FaceRight = Engine::PI * 0.5f;		// +X
			constexpr float FaceLeft = -Engine::PI * 0.5f;		// -X

			// 低い物陰を使わない間に退かしておく位置。
			const Engine::Vector3 HiddenCoverPosition(0.0f, -1000.0f, 0.0f);

			std::string Format(const char* format, double a, double b = 0.0, double c = 0.0)
			{
				char buffer[256];
				std::snprintf(buffer, sizeof(buffer), format, a, b, c);
				return buffer;
			}

			float HorizontalDistance(const Engine::Vector3& a, const Engine::Vector3& b) noexcept
			{
				return Engine::Vector3(a.x - b.x, 0.0f, a.z - b.z).Length();
			}
		}

		bool SelfTest::IsRequested() noexcept
		{
			const wchar_t* commandLine = GetCommandLineW();
			return commandLine && std::wcsstr(commandLine, SelfTestArgument) != nullptr;
		}

		SelfTest::SelfTest(Targets targets) noexcept
			: m_targets(std::move(targets))
		{
		}

		void SelfTest::Init()
		{
			if (!m_targets.Player || !m_targets.PlayerControl || !m_targets.Footsteps || !m_targets.Hiding ||
				m_targets.Enemies.size() < 2 ||
				!m_targets.Stage || !m_targets.LowCover) {
				Engine::LogError("SelfTestに必要な主人公・鬼2体・StageFlow・低い物陰が揃っていません。");
				SetActive(false);
				return;
			}
			for (const EnemyRefs& enemy : m_targets.Enemies) {
				if (!enemy.Controller || !enemy.Vision || !enemy.Body) {
					Engine::LogError("SelfTestの鬼の参照が欠けています。");
					SetActive(false);
					return;
				}
			}
			BuildCases();
			// 開始直後から鬼を止め、検証の配置を始めるまで勝手に動かないようにする。
			ParkEnemies();
			Engine::LogInfo("自己検証を開始します。");
		}

		void SelfTest::LateUpdate(float deltaTime)
		{
			if (m_isFinished || !IsActive() || !std::isfinite(deltaTime) || deltaTime <= 0.0f) {
				return;
			}
			if (m_caseIndex >= m_cases.size()) {
				FinishAll();
				return;
			}
			// 配置したフレームは測らず、次のフレームから鬼の視界と同じ経過時間を数える。
			if (!m_isCaseStarted) {
				StartCase();
				return;
			}
			m_caseTime += deltaTime;
			UpdateCase(deltaTime);
		}

		void SelfTest::Uninit()
		{
			if (m_targets.PlayerControl) {
				m_targets.PlayerControl->ClearScriptedInput();
			}
			m_targets = Targets{};
			m_cases.clear();
		}

		void SelfTest::BuildCases()
		{
			// 音は鳴らさず、読み込みと出力先の準備だけを確かめる。
			m_cases.push_back({ "足音のWAVを読み込め、音声の出力先がある（鳴らさない）", CaseKind::SoundAsset, nullptr });
			// 鬼Bを南、主人公を北に置き、間に壁のない列（X=300）で測る。
			m_cases.push_back({ "気づき・立ち・距離150で0.5秒", CaseKind::Fill, [this]() {
				PlaceEnemy(EnemyB, Engine::Vector3(300.0f, 0.0f, 0.0f), FaceForward, true);
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 150.0f), false);
			} });
			m_cases.push_back({ "気づき・しゃがみ・距離150で1.0秒（0.5倍）", CaseKind::Fill, [this]() {
				PlaceEnemy(EnemyB, Engine::Vector3(300.0f, 0.0f, 0.0f), FaceForward, true);
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 150.0f), true);
			} });
			m_cases.push_back({ "気づき・立ち・距離590で約1.97秒（距離で補間）", CaseKind::Fill, [this]() {
				PlaceEnemy(EnemyB, Engine::Vector3(300.0f, 0.0f, 0.0f), FaceForward, true);
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 590.0f), false);
			} });
			// 走りは移動入力が要るので、北の外壁へ向かって走り込ませ、位置を止めたまま走らせる。
			m_cases.push_back({ "気づき・走り・距離約150で約0.34秒（1.5倍）", CaseKind::Fill, [this]() {
				PlaceEnemy(EnemyB, Engine::Vector3(300.0f, 0.0f, 500.0f), FaceForward, true);
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 650.0f), false);
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, true, true);
			} });
			// 鬼(150,300)と主人公(150,150)の間に、Z=225の壁（X=75～225）がある。
			m_cases.push_back({ "壁の陰では見つからない", CaseKind::NoFill, [this]() {
				PlaceEnemy(EnemyB, Engine::Vector3(150.0f, 0.0f, 300.0f), FaceBackward, true);
				PlacePlayer(Engine::Vector3(150.0f, 0.0f, 150.0f), false);
			} });
			// 高さ60の物陰を主人公の30手前に置く。立った頭(80)へは視線が通り、しゃがんだ頭(50)・胴へは通らない。
			m_cases.push_back({ "低い物陰・立っていると見つかる", CaseKind::Fill, [this]() {
				PlaceEnemy(EnemyB, Engine::Vector3(300.0f, 0.0f, 0.0f), FaceForward, true);
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 150.0f), false);
				PlaceLowCover(Engine::Vector3(300.0f, 0.0f, 120.0f));
			} });
			m_cases.push_back({ "低い物陰・しゃがむと見つからない", CaseKind::NoFill, [this]() {
				PlaceEnemy(EnemyB, Engine::Vector3(300.0f, 0.0f, 0.0f), FaceForward, true);
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 150.0f), true);
				PlaceLowCover(Engine::Vector3(300.0f, 0.0f, 120.0f));
			} });
			m_cases.push_back({ "鬼の背後では見つからない", CaseKind::NoFill, [this]() {
				PlaceEnemy(EnemyB, Engine::Vector3(300.0f, 0.0f, 300.0f), FaceForward, true);
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 150.0f), false);
			} });
			// 速さは、鬼を部屋の隅で壁へ向けて止め、主人公をX=300の列で北へ1秒動かして測る。
			m_cases.push_back({ "歩く速さ60", CaseKind::Speed, [this]() {
				PlaceEnemy(EnemyB, Engine::Vector3(0.0f, 0.0f, 600.0f), FaceLeft, true);
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 100.0f), false);
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, false, true);
			}, SpecWalkSpeed, SpecWalkSpeed * 0.05f });
			m_cases.push_back({ "走る速さ110", CaseKind::Speed, [this]() {
				PlaceEnemy(EnemyB, Engine::Vector3(0.0f, 0.0f, 600.0f), FaceLeft, true);
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 100.0f), false);
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, true, true);
			}, SpecRunSpeed, SpecRunSpeed * 0.05f });
			m_cases.push_back({ "しゃがみの速さ30", CaseKind::Speed, [this]() {
				PlaceEnemy(EnemyB, Engine::Vector3(0.0f, 0.0f, 600.0f), FaceLeft, true);
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 100.0f), true);
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, false, true);
			}, SpecCrouchSpeed, SpecCrouchSpeed * 0.05f });
			// 足音の物音。主人公をX=300の列で北へ動かし、真横（X方向）へずらした点で届くかを見る。
			m_cases.push_back({ "足音・歩きは半径100に届く", CaseKind::NoiseRange, [this]() {
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 100.0f), false);
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, false, true);
			}, SpecWalkNoiseRadius });
			m_cases.push_back({ "足音・走りは半径250に届く", CaseKind::NoiseRange, [this]() {
				PlacePlayer(Engine::Vector3(100.0f, 0.0f, 100.0f), false);
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, true, true);
			}, SpecRunNoiseRadius });
			m_cases.push_back({ "足音・しゃがみ歩きは鳴らない", CaseKind::NoiseSilent, [this]() {
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 100.0f), true);
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, false, true);
			} });
			m_cases.push_back({ "足音・止まっていると鳴らない", CaseKind::NoiseSilent, [this]() {
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 100.0f), false);
			} });
			// 鳴らす回数は、動き出しの1歩目＋間隔ごと。消音中なので実際には鳴らない。
			m_cases.push_back({ "足音の間隔・歩き0.5秒（消音のまま）", CaseKind::StepCount, [this]() {
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 100.0f), false);
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, false, true);
			}, SpecWalkStepInterval });
			m_cases.push_back({ "足音の間隔・走り0.3秒（消音のまま）", CaseKind::StepCount, [this]() {
				PlacePlayer(Engine::Vector3(100.0f, 0.0f, 100.0f), false);
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, true, true);
			}, SpecRunStepInterval });
			// 鬼Bの視界を一時的に切り、物音への反応だけを見る。物音は(300,300)で一度だけ出す。
			// 鬼は北の端で外壁を向いて立ち、振り返って南の物音へ歩く。カメラ（主人公の後ろから北向き）に頭上の「？」が映る。
			m_cases.push_back({ "物音を聞いた鬼は調べに行き、捜索して巡回へ戻る", CaseKind::Investigate, [this]() {
				PlaceEnemy(EnemyB, Engine::Vector3(300.0f, 0.0f, 600.0f), FaceForward, false);
				m_targets.Enemies[EnemyB].Vision->SetTarget(nullptr);
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 100.0f), false);
				m_noisePosition = Engine::Vector3(300.0f, 0.0f, 300.0f);
				Game::Manager::NoiseManager::Instance().Emit(m_noisePosition, 400.0f);
			} });
			// 隠れ場所。正面の立ち位置で入り、正面から使える距離（60）より遠いと入れない。
			m_cases.push_back({ "隠れ場所の正面でEを押すと隠れる", CaseKind::HideEnter, [this]() {
				PlacePlayer(LockerFront, false);
				m_toggleResult = m_targets.Hiding->RequestToggle();
			} });
			m_cases.push_back({ "隠れ場所から100離れていると隠れられない", CaseKind::HideTooFar, [this]() {
				PlacePlayer(LockerFront + Engine::Vector3(100.0f, 0.0f, 0.0f), false);
				m_toggleResult = m_targets.Hiding->RequestToggle();
			}, SpecUseDistance });
			m_cases.push_back({ "隠れている間は、正面の鬼にも見つからない", CaseKind::NoFill, [this]() {
				PlaceEnemy(EnemyB, LockerWatcherPosition, FaceLeft, true);
				PlacePlayer(LockerFront, false);
				m_targets.Hiding->RequestToggle();
			} });
			m_cases.push_back({ "隠れている間は、動こうとしても足音が出ない", CaseKind::NoiseSilent, [this]() {
				PlacePlayer(LockerFront, false);
				m_targets.Hiding->RequestToggle();
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, true, true);
			} });
			m_cases.push_back({ "隠れ場所から出ると正面に戻り、また見つかる", CaseKind::HideExitSeen, [this]() {
				PlaceEnemy(EnemyB, LockerWatcherPosition, FaceLeft, true);
				PlacePlayer(LockerFront, false);
				m_targets.Hiding->RequestToggle();
			} });
			m_cases.push_back({ "隠れる瞬間を見ていた鬼には、すぐ見つかる", CaseKind::HideSeenEntering, [this]() {
				PlaceEnemy(EnemyB, LockerWatcherPosition, FaceLeft, true);
				PlacePlayer(LockerFront, false);
			} });
			// 鬼Bは背を向けて立たせ、見られずに隠れた後で、隠れた位置を最後に見たとして追わせる。
			m_cases.push_back({ "見られずに隠れれば、鬼がそばまで来ても捕まらない", CaseKind::HideNotCaught, [this]() {
				PlaceEnemy(EnemyB, LockerWatcherPosition, FaceRight, false);
				PlacePlayer(LockerFront, false);
				m_targets.Hiding->RequestToggle();
				m_targets.Enemies[EnemyB].Vision->ForceFullAwareness(LockerFront);
			} });
			// 目標地点。クリアを確かめた後は決着を取り消し、残りの項目（追跡・捕獲）を続ける。
			m_cases.push_back({ "目標地点に触れるとクリアになる", CaseKind::Clear, [this]() {
				PlacePlayer(ClearStartPosition, false);
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, false, true);
			} });
			// 鬼Bを動かして主人公を見つけさせ、追跡が始まったら北へ2秒走る。
			m_cases.push_back({ "追跡されても走れば引き離せる", CaseKind::ChaseEscape, [this]() {
				PlaceEnemy(EnemyB, Engine::Vector3(300.0f, 0.0f, 150.0f), FaceForward, false);
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 300.0f), false);
			} });
			// 直前の追跡を続けたまま立ち止まり、追いつかれて捕まるかを見る。捕獲で全て止まるので最後に置く。
			m_cases.push_back({ "追跡中に立ち止まると捕まる", CaseKind::Capture, [this]() {
				m_targets.PlayerControl->ClearScriptedInput();
			} });
			m_cases.push_back({ "自己検証の間、音を一度も鳴らしていない", CaseKind::MuteCheck, nullptr });
		}

		void SelfTest::StartCase()
		{
			Case& current = m_cases[m_caseIndex];
			// 前の項目で隠れたままなら、先に出しておく。
			if (m_targets.Hiding->IsHidden()) {
				m_targets.Hiding->RequestToggle();
			}
			m_targets.PlayerControl->ClearScriptedInput();
			if (current.Kind != CaseKind::Capture && current.Kind != CaseKind::MuteCheck &&
				current.Kind != CaseKind::SoundAsset) {
				// 捕獲の検証は直前の追跡を引き継ぐので、配置と気づきを戻さない。
				ParkEnemies();
				HideLowCover();
				ResetAllAwareness();
				// 視界を切った項目の後でも、鬼は主人公を見る状態へ戻す。
				for (const EnemyRefs& enemy : m_targets.Enemies) {
					enemy.Vision->SetTarget(m_targets.Player);
				}
			}
			// 配置の中で出入りの結果を記録する項目があるので、配置より前に消しておく。
			m_toggleResult = false;
			if (current.Setup) {
				current.Setup();
			}
			m_startPosition = m_targets.Player->GetPosition();
			m_startStepCount = m_targets.Footsteps->GetStepCount();
			m_startPlayRequests = Engine::Manager::AudioManager::Instance().GetPlayRequestCount();
			m_startPlayed = Engine::Manager::AudioManager::Instance().GetPlayedCount();
			m_minimumDistance = 1.0e9f;
			m_sawChase = false;
			m_caseTime = 0.0f;
			m_phase = 0;
			m_phaseTime = 0.0f;
			m_recordedDistance = 0.0f;
			m_isCaseStarted = true;
		}

		void SelfTest::UpdateCase(float deltaTime)
		{
			const Case& current = m_cases[m_caseIndex];
			EnemyVision* vision = m_targets.Enemies[EnemyB].Vision;
			switch (current.Kind) {
			case CaseKind::Fill: {
				const float distance = GetEnemyDistance(EnemyB);
				const float expected = ExpectedFillSeconds(distance);
				if (vision->GetAwareness() >= 1.0f) {
					const bool passed = std::abs(m_caseTime - expected) <= FillTolerance;
					FinishCase(passed, Format("満タンまで %.3f 秒（期待 %.3f 秒、距離 %.1f）",
						m_caseTime, expected, distance));
				}
				else if (m_caseTime > expected + 1.0f) {
					FinishCase(false, Format("%.1f 秒で満タンにならない（気づき %.2f、期待 %.3f 秒）",
						m_caseTime, vision->GetAwareness(), expected));
				}
				break;
			}
			case CaseKind::NoFill:
				if (vision->GetAwareness() > 0.0f) {
					FinishCase(false, Format("%.3f 秒で気づきが溜まり始めた（%.3f）", m_caseTime, vision->GetAwareness()));
				}
				else if (m_caseTime >= NoFillSeconds) {
					FinishCase(true, Format("%.1f 秒間、気づき 0 のまま", m_caseTime));
				}
				break;
			case CaseKind::Speed:
				if (m_caseTime >= SpeedMeasureSeconds) {
					const float speed = HorizontalDistance(m_targets.Player->GetPosition(), m_startPosition) / m_caseTime;
					FinishCase(std::abs(speed - current.Expected) <= current.Tolerance,
						Format("毎秒 %.1f（期待 %.1f ± %.1f）", speed, current.Expected, current.Tolerance));
				}
				break;
			case CaseKind::ChaseEscape: {
				EnemyController* enemy = m_targets.Enemies[EnemyB].Controller;
				if (m_phase == 0) {
					if (enemy->GetState() == EnemyController::State::Chase) {
						// 追跡が始まった時点の距離を覚えて、北へ走り出す。
						m_recordedDistance = GetEnemyDistance(EnemyB);
						m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, true, true);
						m_phase = 1;
						m_phaseTime = 0.0f;
					}
					else if (m_caseTime >= ChaseStartTimeout) {
						FinishCase(false, Format("%.1f 秒たっても追跡が始まらない", m_caseTime));
					}
					break;
				}
				m_phaseTime += deltaTime;
				if (m_targets.Stage->IsFinished()) {
					FinishCase(false, Format("走っている途中 %.2f 秒で決着した", m_phaseTime) +
						(m_targets.Stage->GetResult() == StageFlow::Result::Caught ? "（捕まった）" : "（クリアになった）"));
				}
				else if (m_phaseTime >= EscapeRunSeconds) {
					const float distance = GetEnemyDistance(EnemyB);
					const bool stillChasing = enemy->GetState() == EnemyController::State::Chase;
					FinishCase(distance >= m_recordedDistance + EscapeMinimumGain && stillChasing,
						Format("距離 %.1f → %.1f（%.1f 秒走った）", m_recordedDistance, distance, m_phaseTime) +
						(stillChasing ? "、鬼は追跡を続けている" : "、鬼が追跡をやめた"));
				}
				break;
			}
			case CaseKind::NoiseRange:
				if (m_caseTime >= NoiseCheckDelay) {
					const Engine::Vector3 position = m_targets.Player->GetPosition();
					Engine::Vector3 heard;
					const bool insideHeard = Game::Manager::NoiseManager::Instance().FindNearestAudible(
						position + Engine::Vector3(current.Expected - NoiseRangeMargin, 0.0f, 0.0f), heard);
					const bool outsideHeard = Game::Manager::NoiseManager::Instance().FindNearestAudible(
						position + Engine::Vector3(current.Expected + NoiseRangeMargin, 0.0f, 0.0f), heard);
					FinishCase(insideHeard && !outsideHeard,
						Format("距離 %.0f と %.0f で確認（足音の半径 %.1f）",
							current.Expected - NoiseRangeMargin, current.Expected + NoiseRangeMargin,
							m_targets.Footsteps->GetCurrentNoiseRadius()) +
						(insideHeard ? "、内側は聞こえる" : "、内側で聞こえない") +
						(outsideHeard ? "、外側でも聞こえる" : "、外側は聞こえない"));
				}
				break;
			case CaseKind::NoiseSilent:
				if (m_caseTime >= NoiseCheckDelay) {
					Engine::Vector3 heard;
					const bool isHeard = Game::Manager::NoiseManager::Instance().FindNearestAudible(
						m_targets.Player->GetPosition() + Engine::Vector3(NoiseRangeMargin, 0.0f, 0.0f), heard);
					const std::uint64_t steps = m_targets.Footsteps->GetStepCount() - m_startStepCount;
					FinishCase(!isHeard && steps == 0,
						Format("足音を鳴らそうとした回数 %.0f", static_cast<double>(steps)) +
						(isHeard ? "、すぐ横で物音が聞こえる" : "、すぐ横でも物音は聞こえない"));
				}
				break;
			case CaseKind::StepCount:
				if (m_caseTime >= StepMeasureSeconds) {
					const std::uint64_t steps = m_targets.Footsteps->GetStepCount() - m_startStepCount;
					const std::uint64_t requests =
						Engine::Manager::AudioManager::Instance().GetPlayRequestCount() - m_startPlayRequests;
					const std::uint64_t played =
						Engine::Manager::AudioManager::Instance().GetPlayedCount() - m_startPlayed;
					// 動き出しの1歩目と、その後の間隔ごと。フレームの区切りで1回ずれることは許す。
					const double expected = std::floor(m_caseTime / current.Expected) + 1.0;
					const bool countOk = std::abs(static_cast<double>(steps) - expected) <= 1.0;
					const bool muted = Engine::Manager::AudioManager::Instance().IsMuted();
					FinishCase(countOk && requests == steps && played == 0 && muted,
						Format("%.2f 秒で %.0f 歩（期待 %.0f 歩）", m_caseTime, static_cast<double>(steps), expected) +
						Format("、再生の要求 %.0f 回・実際に鳴らした回数 %.0f 回", static_cast<double>(requests), static_cast<double>(played)) +
						(muted ? "（消音中）" : "（消音になっていない）"));
				}
				break;
			case CaseKind::Investigate: {
				EnemyController* enemy = m_targets.Enemies[EnemyB].Controller;
				m_minimumDistance = (std::min)(m_minimumDistance,
					HorizontalDistance(m_targets.Enemies[EnemyB].Body->GetPosition(), m_noisePosition));
				const EnemyController::State state = enemy->GetState();
				// 段階0: 調べ始める → 段階1: 捜索へ移る → 段階2: 巡回へ戻る。
				if (m_phase == 0 && state == EnemyController::State::Investigate) {
					m_phase = 1;
					m_recordedDistance = m_caseTime;	// 調べ始めるまでの秒数
				}
				else if (m_phase == 1 && state == EnemyController::State::Search) {
					m_phase = 2;
					m_phaseTime = m_caseTime;			// 捜索へ移った時刻
				}
				else if (m_phase == 2 && state == EnemyController::State::Patrol) {
					FinishCase(m_minimumDistance <= InvestigateArriveTolerance,
						Format("%.2f 秒で調べ始め、%.1f 秒で捜索へ、", m_recordedDistance, m_phaseTime) +
						Format("%.1f 秒で巡回へ戻った。音の地点まで最も近づいた距離 %.1f", m_caseTime, m_minimumDistance));
				}
				else if (m_phase == 0 && m_caseTime >= SpecHearingReactSeconds) {
					FinishCase(false, Format("%.2f 秒たっても物音に反応しない", m_caseTime));
				}
				else if (m_caseTime >= InvestigateTimeout) {
					FinishCase(false, Format("%.1f 秒で終わらない（段階 %.0f、最も近づいた距離 %.1f）",
						m_caseTime, static_cast<double>(m_phase), m_minimumDistance));
				}
				break;
			}
			case CaseKind::HideEnter:
				if (m_caseTime >= HideCheckDelay) {
					const bool hidden = m_targets.Hiding->IsHidden();
					const bool stopped = !m_targets.PlayerControl->IsControlEnabled();
					FinishCase(m_toggleResult && hidden && stopped,
						std::string(hidden ? "隠れた" : "隠れていない") +
						(stopped ? "、操作は止まっている" : "、操作が止まっていない") +
						(m_targets.Hiding->IsExposed() ? "、見られていた" : "、見られていない"));
				}
				break;
			case CaseKind::HideTooFar:
				FinishCase(!m_toggleResult && !m_targets.Hiding->IsHidden(),
					Format("正面から %.0f の位置（使える距離 %.0f）で", 100.0, current.Expected) +
					(m_targets.Hiding->IsHidden() ? "隠れてしまった" : "隠れられなかった"));
				break;
			case CaseKind::HideExitSeen: {
				EnemyVision* watcher = m_targets.Enemies[EnemyB].Vision;
				if (m_phase == 0) {
					if (m_caseTime >= HideWaitBeforeExit) {
						if (watcher->GetAwareness() > 0.0f) {
							FinishCase(false, Format("隠れている間に気づき %.2f が溜まった", watcher->GetAwareness()));
							break;
						}
						m_targets.Hiding->RequestToggle();
						const float frontError = HorizontalDistance(m_targets.Player->GetPosition(), LockerFront);
						if (m_targets.Hiding->IsHidden() || frontError > 1.0f) {
							FinishCase(false, Format("出られない、または正面に戻らない（正面からのずれ %.1f）", frontError));
							break;
						}
						m_phase = 1;
						m_phaseTime = 0.0f;
					}
					break;
				}
				m_phaseTime += deltaTime;
				const float expected = ExpectedFillSeconds(GetEnemyDistance(EnemyB));
				if (watcher->GetAwareness() >= 1.0f) {
					FinishCase(std::abs(m_phaseTime - expected) <= FillTolerance + 0.02f,
						Format("隠れている %.1f 秒間は気づき 0、出てから %.3f 秒で満タン（期待 %.3f 秒）",
							HideWaitBeforeExit, m_phaseTime, expected));
				}
				else if (m_phaseTime > expected + 1.0f) {
					FinishCase(false, Format("出てから %.1f 秒たっても見つからない", m_phaseTime));
				}
				break;
			}
			case CaseKind::HideSeenEntering: {
				EnemyVision* watcher = m_targets.Enemies[EnemyB].Vision;
				if (watcher->CanSeeTarget()) {
					// 見えている状態で隠れる。
					m_targets.Hiding->RequestToggle();
					const bool hidden = m_targets.Hiding->IsHidden();
					FinishCase(hidden && watcher->GetAwareness() >= 1.0f && m_targets.Hiding->IsExposed(),
						Format("鬼に見えている状態で隠れた直後の気づき %.2f", watcher->GetAwareness()) +
						(m_targets.Hiding->IsExposed() ? "、見られていた扱い" : "、見られていない扱い"));
				}
				else if (m_caseTime >= SeenEnteringTimeout) {
					FinishCase(false, Format("%.2f 秒たっても鬼に見えない", m_caseTime));
				}
				break;
			}
			case CaseKind::HideNotCaught: {
				EnemyController* enemy = m_targets.Enemies[EnemyB].Controller;
				m_sawChase = m_sawChase || enemy->GetState() == EnemyController::State::Chase;
				m_minimumDistance = (std::min)(m_minimumDistance, GetEnemyDistance(EnemyB));
				if (m_targets.Stage->IsFinished()) {
					FinishCase(false, Format("%.2f 秒で捕まった（距離 %.1f）", m_caseTime, GetEnemyDistance(EnemyB)));
				}
				else if (m_caseTime >= NotCaughtWatchSeconds) {
					const bool reachedCaptureRange = m_minimumDistance <= m_targets.Stage->GetCaptureDistance();
					FinishCase(m_sawChase && reachedCaptureRange && m_targets.Hiding->IsHidden(),
						Format("鬼は追跡して %.1f まで近づいた（捕獲距離 %.0f）が、", m_minimumDistance, m_targets.Stage->GetCaptureDistance()) +
						Format("%.0f 秒間捕まらなかった", NotCaughtWatchSeconds) +
						(m_sawChase ? "" : " ※鬼が追跡しなかった"));
				}
				break;
			}
			case CaseKind::Clear: {
				if (m_phase == 0) {
					if (m_targets.Stage->GetResult() == StageFlow::Result::Cleared) {
						// 触れた瞬間の位置（Z）を覚え、表示が暗くなり終わるのを待つ。
						m_recordedDistance = m_targets.Player->GetPosition().z;
						m_phase = 1;
						m_phaseTime = 0.0f;
					}
					else if (m_targets.Stage->IsFinished()) {
						FinishCase(false, "クリアではない結果で終わった");
					}
					else if (m_caseTime >= ClearTimeout) {
						FinishCase(false, Format("%.1f 秒歩いてもクリアにならない（X=%.1f, Z=%.1f）", m_caseTime,
							m_targets.Player->GetPosition().x, m_targets.Player->GetPosition().z) +
							(m_targets.Stage->HasGoal() ? "、目標地点は設定済み" : "、目標地点が設定されていない") +
							(m_targets.PlayerControl->IsControlEnabled() ? "、操作は有効" : "、操作が止まっている") +
							(m_targets.PlayerControl->IsCrouching() ? "、しゃがみ中" : ""));
					}
					break;
				}
				m_phaseTime += deltaTime;
				if (m_phaseTime >= ResultFadeWait) {
					Engine::GameObject* owner = m_targets.Stage->GetOwner();
					const StageResultOverlay* overlay = owner ? owner->GetComponent<StageResultOverlay>() : nullptr;
					const bool fadeComplete = overlay && overlay->IsFadeComplete();
					const bool stopped = !m_targets.PlayerControl->IsControlEnabled();
					const bool touchOk = std::abs(m_recordedDistance - SpecGoalTouchZ) <= GoalTouchTolerance;
					FinishCase(touchOk && stopped && fadeComplete,
						Format("Z=%.1f で触れてクリア（期待 Z=%.1f）", m_recordedDistance, SpecGoalTouchZ) +
						(stopped ? "、操作は止まった" : "、操作が止まっていない") +
						(fadeComplete ? "、結果とリトライの案内が出た" : "、結果の表示が出ていない"));
					// 目標地点に立ったまま決着を取り消すと、次のフレームにまたクリアになるので、先に離れた所へ移す。
					PlacePlayer(Engine::Vector3(300.0f, 0.0f, 300.0f), false);
					m_targets.Stage->ResetResult();
				}
				break;
			}
			case CaseKind::SoundAsset: {
				auto& audio = Engine::Manager::AudioManager::Instance();
				const auto sound = audio.Load(FootstepSoundPath);
				const WAVEFORMATEX* format = sound ? sound->GetFormat() : nullptr;
				const bool loaded = sound && sound->IsLoaded() && format;
				FinishCase(loaded && audio.IsAvailable(),
					loaded
						? Format("%.0f Hz・%.0f ch・%.0f bit", format->nSamplesPerSec, format->nChannels, format->wBitsPerSample) +
							Format("・%.0f バイト", static_cast<double>(sound->GetData().size())) +
							(audio.IsAvailable() ? "、出力先あり（消音中）" : "、音声の出力先を作れていない")
						: std::string("読み込めない: ") + audio.GetLastError());
				break;
			}
			case CaseKind::MuteCheck: {
				const auto& audio = Engine::Manager::AudioManager::Instance();
				FinishCase(audio.IsMuted() && audio.GetPlayedCount() == 0,
					Format("再生の要求 %.0f 回・実際に鳴らした回数 %.0f 回",
						static_cast<double>(audio.GetPlayRequestCount()), static_cast<double>(audio.GetPlayedCount())) +
					(audio.IsMuted() ? "（消音中）" : "（消音になっていない）"));
				break;
			}
			case CaseKind::Capture:
				if (m_targets.Stage->GetResult() == StageFlow::Result::Caught) {
					FinishCase(true, Format("%.2f 秒で捕まった（捕まった時の距離 %.1f）", m_caseTime, GetEnemyDistance(EnemyB)));
				}
				else if (m_caseTime >= CaptureTimeout) {
					FinishCase(false, Format("%.1f 秒たっても捕まらない（距離 %.1f）", m_caseTime, GetEnemyDistance(EnemyB)));
				}
				break;
			}
		}

		void SelfTest::FinishCase(bool passed, const std::string& detail)
		{
			const std::string line = std::string(passed ? "[合格] " : "[不合格] ") +
				m_cases[m_caseIndex].Name + " : " + detail;
			m_results.push_back(line);
			if (passed) {
				Engine::LogInfo(line);
			}
			else {
				++m_failedCount;
				Engine::LogError(line);
			}
			m_targets.PlayerControl->ClearScriptedInput();
			++m_caseIndex;
			m_isCaseStarted = false;
		}

		void SelfTest::FinishAll()
		{
			m_isFinished = true;
			const std::string summary = m_failedCount == 0
				? "結果: 全 " + std::to_string(m_results.size()) + " 項目に合格"
				: "結果: " + std::to_string(m_failedCount) + " / " + std::to_string(m_results.size()) + " 項目が不合格";
			std::ofstream file(ResultFileName, std::ios::binary | std::ios::trunc);
			if (file) {
				for (const std::string& line : m_results) {
					file << line << "\n";
				}
				file << summary << "\n";
			}
			else {
				Engine::LogError("selftest_result.txt を書き込めませんでした。");
			}
			Engine::LogInfo(summary);
			// 通常の終了と同じ経路で閉じる（WM_CLOSE → WM_DESTROY → メッセージループの終了）。
			PostMessage(Engine::Application::GetWindowHandle(), WM_CLOSE, 0, 0);
		}

		void SelfTest::PlaceEnemy(std::size_t index, const Engine::Vector3& position, float yaw, bool halted)
		{
			const EnemyRefs& enemy = m_targets.Enemies[index];
			enemy.Body->SetPosition(position);
			enemy.Body->SetRotation(Engine::Quaternion::CreateFromYawPitchRoll(yaw, 0.0f, 0.0f));
			enemy.Controller->SetHalted(halted);
		}

		void SelfTest::ParkEnemies()
		{
			// 部屋の隅で外壁を向かせて止め、検証の邪魔をさせない。
			PlaceEnemy(EnemyA, Engine::Vector3(600.0f, 0.0f, 0.0f), FaceRight, true);
			PlaceEnemy(EnemyB, Engine::Vector3(0.0f, 0.0f, 600.0f), FaceLeft, true);
		}

		void SelfTest::PlacePlayer(const Engine::Vector3& position, bool crouching)
		{
			m_targets.Player->SetPosition(position);
			m_targets.PlayerControl->SetCrouching(crouching);
		}

		void SelfTest::PlaceLowCover(const Engine::Vector3& position)
		{
			m_targets.LowCover->SetPosition(position);
		}

		void SelfTest::HideLowCover()
		{
			m_targets.LowCover->SetPosition(HiddenCoverPosition);
		}

		void SelfTest::ResetAllAwareness()
		{
			for (const EnemyRefs& enemy : m_targets.Enemies) {
				enemy.Vision->ResetAwareness();
			}
		}

		float SelfTest::GetEnemyDistance(std::size_t index) const noexcept
		{
			return HorizontalDistance(m_targets.Enemies[index].Body->GetPosition(), m_targets.Player->GetPosition());
		}

		float SelfTest::ExpectedFillSeconds(float distance) const noexcept
		{
			const float ratio = std::clamp(
				(distance - SpecNearDistance) / (SpecViewDistance - SpecNearDistance), 0.0f, 1.0f);
			const float seconds = SpecNearFillSeconds + (SpecFarFillSeconds - SpecNearFillSeconds) * ratio;
			const PlayerController* player = m_targets.PlayerControl;
			if (player->IsRunning()) {
				return seconds / SpecRunMultiplier;
			}
			return player->IsCrouching() ? seconds / SpecCrouchMultiplier : seconds;
		}
	} // namespace Component
} // namespace Game
