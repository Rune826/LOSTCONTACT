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
#include "../StageFlow/StageFlow.h"
#include "../../../Engine/Application/Application.h"
#include "../../../Engine/Component/Transform/Transform.h"
#include "../../../Engine/Utility/Debug.h"

namespace Game {
	namespace Component {
		namespace {
			constexpr const wchar_t* SelfTestArgument = L"--selftest";
			constexpr const char* ResultFileName = "selftest_result.txt";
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

			// 実時間のフレームで測るため、2フレームぶんの誤差を許す。
			constexpr float FillTolerance = 0.04f;
			constexpr float NoFillSeconds = 3.0f;
			constexpr float SpeedMeasureSeconds = 1.0f;
			constexpr float ChaseStartTimeout = 3.0f;
			constexpr float EscapeRunSeconds = 2.0f;
			constexpr float EscapeMinimumGain = 60.0f;
			constexpr float CaptureTimeout = 8.0f;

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
			if (!m_targets.Player || !m_targets.PlayerControl || m_targets.Enemies.size() < 2 ||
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
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, true);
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
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, false);
			}, SpecWalkSpeed, SpecWalkSpeed * 0.05f });
			m_cases.push_back({ "走る速さ110", CaseKind::Speed, [this]() {
				PlaceEnemy(EnemyB, Engine::Vector3(0.0f, 0.0f, 600.0f), FaceLeft, true);
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 100.0f), false);
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, true);
			}, SpecRunSpeed, SpecRunSpeed * 0.05f });
			m_cases.push_back({ "しゃがみの速さ30", CaseKind::Speed, [this]() {
				PlaceEnemy(EnemyB, Engine::Vector3(0.0f, 0.0f, 600.0f), FaceLeft, true);
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 100.0f), true);
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, false);
			}, SpecCrouchSpeed, SpecCrouchSpeed * 0.05f });
			// 鬼Bを動かして主人公を見つけさせ、追跡が始まったら北へ2秒走る。
			m_cases.push_back({ "追跡されても走れば引き離せる", CaseKind::ChaseEscape, [this]() {
				PlaceEnemy(EnemyB, Engine::Vector3(300.0f, 0.0f, 150.0f), FaceForward, false);
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 300.0f), false);
			} });
			// 直前の追跡を続けたまま立ち止まり、追いつかれて捕まるかを見る。捕獲で全て止まるので最後に置く。
			m_cases.push_back({ "追跡中に立ち止まると捕まる", CaseKind::Capture, [this]() {
				m_targets.PlayerControl->ClearScriptedInput();
			} });
		}

		void SelfTest::StartCase()
		{
			Case& current = m_cases[m_caseIndex];
			m_targets.PlayerControl->ClearScriptedInput();
			if (current.Kind != CaseKind::Capture) {
				// 捕獲の検証は直前の追跡を引き継ぐので、配置と気づきを戻さない。
				ParkEnemies();
				HideLowCover();
				ResetAllAwareness();
			}
			if (current.Setup) {
				current.Setup();
			}
			m_startPosition = m_targets.Player->GetPosition();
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
						m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, true);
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
					FinishCase(false, Format("走っている途中 %.2f 秒で捕まった", m_phaseTime));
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
