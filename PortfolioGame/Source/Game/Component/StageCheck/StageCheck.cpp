#include "StageCheck.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cwchar>
#include <fstream>
#include <map>
#include <queue>
#include <utility>

#include "../EnemyController/EnemyController.h"
#include "../EnemyVision/EnemyVision.h"
#include "../HidingSpot/HidingSpot.h"
#include "../PlayerController/PlayerController.h"
#include "../../../Engine/Application/Application.h"
#include "../../../Engine/Collision/CollisionTypes.h"
#include "../../../Engine/Component/Collider/LayerMask.h"
#include "../../../Engine/Component/Transform/Transform.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Manager/ColliderManager/ColliderManager.h"
#include "../../../Engine/Manager/InputManager/InputManager.h"
#include "../../../Engine/Utility/Debug/Debug.h"
#include "../../../Engine/Utility/LaunchOptions/LaunchOptions.h"
#include "../../Manager/NavigationManager/NavigationManager.h"
#include "../../Utility/DiagnosticRun/DiagnosticRun.h"

namespace Game {
	namespace Component {
		namespace {
			constexpr const wchar_t* StageCheckArgument = L"--stagecheck";
			constexpr const char* ResultFileName = "stagecheck_result.txt";
			// 見分けた部屋と出入口の図（調べる時に開く）。
			constexpr const char* RegionsFileName = "stagecheck_regions.txt";

			// 鬼と主人公の体の半径（15）より少し外側を、足元・胴・頭の高さで調べる。
			constexpr float BodyClearance = 16.0f;
			constexpr std::array<float, 3> RayHeights = { 10.0f, 45.0f, 85.0f };
			constexpr Engine::LayerMask BlockingMask =
				Engine::LayerMask::FromLayer(Engine::CollisionLayer::Wall);
			constexpr float DirectionEpsilon = 1.0e-6f;

			// 開始直後に気づかれないかを見る秒数。
			constexpr float StartSafetySeconds = 5.0f;
			// 巡回を一周させる間は速さを3倍にして、検査の時間を縮める（阻まれるかどうかは速さに依らない）。
			constexpr float PatrolSpeedMultiplier = 3.0f;
			constexpr float PatrolLapTimeout = 90.0f;

			std::string Format(const char* format, double a, double b = 0.0, double c = 0.0)
			{
				char buffer[256];
				std::snprintf(buffer, sizeof(buffer), format, a, b, c);
				return buffer;
			}
		}

		bool StageCheck::IsRequested() noexcept
		{
			return Engine::LaunchOptions::Has(StageCheckArgument);
		}

		StageCheck::StageCheck(Targets targets) noexcept
			: m_targets(std::move(targets))
		{
		}

		void StageCheck::Init()
		{
			if (m_targets.FloorCenters.empty() || m_targets.CellSize <= 0.0f ||
				!m_targets.Player || !m_targets.PlayerControl || m_targets.Enemies.empty()) {
				Game::Utility::DiagnosticRun::Abort("ステージの検査に必要な床・主人公・鬼が揃っていません。");
				SetActive(false);
				return;
			}
			for (const EnemyRefs& enemy : m_targets.Enemies) {
				if (!enemy.Controller || !enemy.Vision) {
					Game::Utility::DiagnosticRun::Abort("ステージの検査の鬼の参照が欠けています。");
					SetActive(false);
					return;
				}
			}
			// 検査の間、キーボードで主人公が動かないよう、止まった入力を与え続け、実際の入力も読まない。
			m_targets.PlayerControl->SetScriptedInput(0.0f, 0.0f, false, true);
			Engine::Manager::InputManager::Instance().SetDeviceInputBlocked(true);
			Engine::LogInfo("ステージの検査を開始します。");
			CheckSavedScene();
			CheckReachability();
		}

		void StageCheck::LateUpdate(float deltaTime)
		{
			if (m_step == Step::Done || !IsActive() || !std::isfinite(deltaTime) || deltaTime <= 0.0f) {
				return;
			}
			switch (m_step) {
			case Step::Geometry:
				// 最初のLateUpdateでは、ColliderManagerが全てのColliderの境界を揃え終えている。
				CheckGeometry();
				CheckRegions();
				CheckCoverPoints();
				m_step = Step::StartSafety;
				m_stepTime = 0.0f;
				m_maximumVisibility = 0.0f;
				break;
			case Step::StartSafety:
				UpdateStartSafety(deltaTime);
				break;
			case Step::PatrolLap:
				UpdatePatrolLap(deltaTime);
				break;
			case Step::Done:
				break;
			}
		}

		void StageCheck::Uninit()
		{
			if (m_targets.PlayerControl) {
				m_targets.PlayerControl->ClearScriptedInput();
			}
			Engine::Manager::InputManager::Instance().SetDeviceInputBlocked(false);
			m_targets = {};
		}

		void StageCheck::CheckSavedScene()
		{
			if (!m_targets.CheckSavedScene) {
				return;
			}
			std::string detail;
			const bool passed = m_targets.CheckSavedScene(detail);
			Report(passed, "今のシーンを書き出すと、読み込んだ保存データと同じになる", detail);
		}

		void StageCheck::CheckReachability()
		{
			// 床1枚を1区画として、区画の番号（位置を区画の幅で割って丸めた値）から床を引けるようにする。
			const float cellSize = m_targets.CellSize;
			const auto toCell = [cellSize](const Engine::Vector3& position) {
				return std::pair<int, int>{
					static_cast<int>(std::lround(position.x / cellSize)),
					static_cast<int>(std::lround(position.z / cellSize)) };
			};
			std::map<std::pair<int, int>, std::size_t> cells;
			for (std::size_t index = 0; index < m_targets.FloorCenters.size(); ++index) {
				cells.emplace(toCell(m_targets.FloorCenters[index]), index);
			}
			const int totalCells = static_cast<int>(cells.size());
			const auto startCell = cells.find(toCell(m_targets.Player->GetPosition()));
			const auto goalCell = cells.find(toCell(m_targets.GoalCenter));
			if (startCell == cells.end() || goalCell == cells.end()) {
				Report(false, "開始区画から目標地点の区画まで歩いて行ける",
					startCell == cells.end() ? "主人公の足元に床が無い" : "目標地点の下に床が無い");
				Report(false, "閉じ込められた区画がない", "調べられない");
				return;
			}

			// 隣の区画の中心へ胴の高さでレイを飛ばし、種類が壁の物に当たらない時だけ隣へたどる（箱や隠れ場所は区画を隔てない）。
			auto& colliders = Engine::Manager::ColliderManager::Instance();
			const std::string& wallKind = m_targets.WallKind;
			const auto isWall = [&wallKind](const Engine::Component::Collider& collider) {
				const Engine::GameObject* owner = collider.GetOwner();
				return owner && owner->GetKind() == wallKind;
			};
			std::map<std::pair<int, int>, int> steps;
			std::queue<std::pair<int, int>> open;
			steps[startCell->first] = 0;
			open.push(startCell->first);
			constexpr std::array<std::pair<int, int>, 4> Directions = {
				std::pair{ 0, 1 }, std::pair{ 0, -1 }, std::pair{ 1, 0 }, std::pair{ -1, 0 } };
			int reachedCells = 0;
			while (!open.empty()) {
				const std::pair<int, int> cell = open.front();
				open.pop();
				++reachedCells;
				const Engine::Vector3 center(cell.first * cellSize, RayHeights[1], cell.second * cellSize);
				for (const auto& [dColumn, dRow] : Directions) {
					const std::pair<int, int> next{ cell.first + dColumn, cell.second + dRow };
					if (!cells.contains(next) || steps.contains(next)) {
						continue;
					}
					Engine::Collision::RaycastHit hit;
					const Engine::Vector3 direction(static_cast<float>(dColumn), 0.0f, static_cast<float>(dRow));
					if (colliders.Raycast(center, direction, cellSize, BlockingMask, hit, nullptr, isWall)) {
						continue;
					}
					steps[next] = steps[cell] + 1;
					open.push(next);
				}
			}
			const auto goalSteps = steps.find(goalCell->first);
			const bool isGoalReached = goalSteps != steps.end() && goalSteps->second > 0;
			Report(isGoalReached, "開始区画から目標地点の区画まで歩いて行ける",
				(isGoalReached ? Format("最短 %.0f 区画", goalSteps->second) : std::string("たどり着けない")) +
				Format("、行ける区画 %.0f / %.0f", reachedCells, totalCells));
			Report(reachedCells == totalCells, "閉じ込められた区画がない",
				Format("行ける区画 %.0f / %.0f", reachedCells, totalCells));
		}

		void StageCheck::CheckGeometry()
		{
			auto& colliders = Engine::Manager::ColliderManager::Instance();
			// 鬼の巡回路。隣り合う地点の間（最後から先頭へ戻る区間も含む）を、体の幅の両端と中心、3つの高さで調べる。
			for (const EnemyRefs& enemy : m_targets.Enemies) {
				const std::size_t count = enemy.Waypoints.size();
				int blocked = 0;
				std::string firstHit;
				for (std::size_t i = 0; i < count && count >= 2; ++i) {
					const Engine::Vector3 from = enemy.Waypoints[i];
					const Engine::Vector3 to = enemy.Waypoints[(i + 1) % count];
					Engine::Vector3 direction = to - from;
					direction.y = 0.0f;
					const float length = direction.Length();
					if (length <= DirectionEpsilon) {
						continue;
					}
					direction /= length;
					const Engine::Vector3 side(direction.z, 0.0f, -direction.x);
					for (const float offset : { -BodyClearance, 0.0f, BodyClearance }) {
						for (const float height : RayHeights) {
							Engine::Collision::RaycastHit hit;
							const Engine::Vector3 origin = from + side * offset + Engine::Vector3(0.0f, height, 0.0f);
							if (colliders.Raycast(origin, direction, length, BlockingMask, hit)) {
								if (blocked == 0) {
									firstHit = Format("区間 %.0f で (%.0f, ", static_cast<double>(i), hit.Point.x) +
										Format("%.0f) に当たる", hit.Point.z);
								}
								++blocked;
							}
						}
					}
				}
				Report(blocked == 0, enemy.Label + "の巡回路に壁・柱・箱・隠れ場所が掛からない",
					Format("地点 %.0f か所、当たったレイ %.0f 本", static_cast<double>(count), blocked) +
					(firstHit.empty() ? std::string() : "（" + firstHit + "）"));
			}

			// 隠れ場所の正面の立ち位置。前と左右に、体の幅だけの空きがあるか。
			int blockedFronts = 0;
			for (const HidingSpot* spot : m_targets.HidingSpots) {
				if (!spot) {
					continue;
				}
				const Engine::Vector3 front = spot->GetFrontPosition() + Engine::Vector3(0.0f, RayHeights[1], 0.0f);
				Engine::Vector3 forward = spot->GetFrontDirection();
				forward.y = 0.0f;
				forward.Normalize();
				const Engine::Vector3 side(forward.z, 0.0f, -forward.x);
				for (const Engine::Vector3& direction : { forward, side, -side }) {
					Engine::Collision::RaycastHit hit;
					if (colliders.Raycast(front, direction, BodyClearance, BlockingMask, hit)) {
						++blockedFronts;
						break;
					}
				}
			}
			Report(blockedFronts == 0, "隠れ場所の正面に立てる空きがある",
				Format("隠れ場所 %.0f か所、塞がっている所 %.0f か所",
					static_cast<double>(m_targets.HidingSpots.size()), blockedFronts));
		}

		void StageCheck::UpdateStartSafety(float deltaTime)
		{
			m_stepTime += deltaTime;
			bool chased = false;
			for (const EnemyRefs& enemy : m_targets.Enemies) {
				m_maximumVisibility = (std::max)(m_maximumVisibility, enemy.Vision->GetVisibility());
				chased = chased || enemy.Controller->IsInCombat();
			}
			if (m_stepTime >= StartSafetySeconds) {
				Report(m_maximumVisibility <= 0.0f && !chased, "開始直後は、止まっている主人公がどの鬼にも気づかれない",
					Format("開始から %.0f 秒、視認係数の最大 %.1f", StartSafetySeconds, m_maximumVisibility));
				BeginPatrolLap();
			}
		}

		void StageCheck::BeginPatrolLap()
		{
			// 主人公を見ないようにして、巡回だけをさせる。
			m_startArrived.clear();
			m_startBlocked.clear();
			for (const EnemyRefs& enemy : m_targets.Enemies) {
				enemy.Vision->SetTarget(nullptr);
				enemy.Vision->ResetVisibility();
				enemy.Controller->SetPatrolSpeed(enemy.Controller->GetPatrolSpeed() * PatrolSpeedMultiplier);
				m_startArrived.push_back(enemy.Controller->GetPatrolArrivedCount());
				m_startBlocked.push_back(enemy.Controller->GetPatrolBlockedCount());
			}
			m_step = Step::PatrolLap;
			m_stepTime = 0.0f;
		}

		void StageCheck::UpdatePatrolLap(float deltaTime)
		{
			m_stepTime += deltaTime;
			bool allDone = true;
			for (std::size_t i = 0; i < m_targets.Enemies.size(); ++i) {
				const EnemyRefs& enemy = m_targets.Enemies[i];
				const std::uint32_t arrived = enemy.Controller->GetPatrolArrivedCount() - m_startArrived[i];
				const std::uint32_t blocked = enemy.Controller->GetPatrolBlockedCount() - m_startBlocked[i];
				allDone = allDone && (arrived + blocked >= enemy.Waypoints.size());
			}
			if (!allDone && m_stepTime < PatrolLapTimeout) {
				return;
			}
			for (std::size_t i = 0; i < m_targets.Enemies.size(); ++i) {
				const EnemyRefs& enemy = m_targets.Enemies[i];
				const std::uint32_t arrived = enemy.Controller->GetPatrolArrivedCount() - m_startArrived[i];
				const std::uint32_t blocked = enemy.Controller->GetPatrolBlockedCount() - m_startBlocked[i];
				const bool stillPatrolling = enemy.Controller->GetState() == EnemyController::State::Patrol;
				Report(blocked == 0 && arrived >= enemy.Waypoints.size() && stillPatrolling,
					enemy.Label + "が巡回路を一周でき、壁に阻まれない",
					Format("地点 %.0f か所のうち着いた %.0f、阻まれた %.0f",
						static_cast<double>(enemy.Waypoints.size()), arrived, blocked) +
					Format("（速さ %.0f 倍で %.1f 秒）", PatrolSpeedMultiplier, m_stepTime) +
					(stillPatrolling ? "" : "、巡回以外の状態になった"));
			}
			FinishAll();
		}

		void StageCheck::CheckRegions()
		{
			const Engine::Navigation::NavMeshRegions& regions = Game::Manager::NavigationManager::Instance().GetRegions();
			const auto& rooms = regions.GetRooms();
			const auto& doorways = regions.GetDoorways();
			std::ofstream file(RegionsFileName, std::ios::binary | std::ios::trunc);
			if (file) {
				for (std::size_t index = 0; index < doorways.size(); ++index) {
					const auto& doorway = doorways[index];
					char line[160];
					std::snprintf(line, sizeof(line), "出入口 %zu: 中心 (%.0f, %.0f)・幅 %.0f・部屋 %d と %d\n",
						index, doorway.Center.x, doorway.Center.z, doorway.Width, doorway.RoomNegative, doorway.RoomPositive);
					file << line;
				}
				for (std::size_t index = 0; index < rooms.size(); ++index) {
					char line[160];
					std::snprintf(line, sizeof(line), "部屋 %zu（%c）: 広さ %.0f・中心 (%.0f, %.0f)・出入口 %zu・探す地点 %zu\n",
						index, static_cast<char>('A' + index % 26), rooms[index].Area, rooms[index].Center.x, rooms[index].Center.z,
						rooms[index].Doorways.size(), rooms[index].SearchPoints.size());
					file << line;
				}
				file << regions.DescribeGrid();
			}
			const int goalRoom = regions.FindRoom(m_targets.GoalCenter);
			const std::size_t goalDoorways = goalRoom >= 0 ? rooms[static_cast<std::size_t>(goalRoom)].Doorways.size() : 0;
			// 目標地点の部屋（保管庫）へは、1つの出入口からしか入れない作り。
			Report(rooms.size() >= 2 && goalDoorways == 1, "経路のメッシュから部屋と出入口を見分け、目標地点の部屋（保管庫）の出入口を1つと見分ける",
				Format("部屋 %.0f・出入口 %.0f（候補の行 %.0f）", static_cast<double>(rooms.size()), static_cast<double>(doorways.size()),
					static_cast<double>(regions.GetCandidateCount())) +
				Format("、目標地点の部屋の出入口 %.0f", static_cast<double>(goalDoorways)));
		}

		void StageCheck::CheckCoverPoints()
		{
			const auto& navigation = Game::Manager::NavigationManager::Instance();
			const auto& cover = navigation.GetCoverPoints();
			const auto& rooms = navigation.GetRegions().GetRooms();
			using CoverKind = Engine::Navigation::NavMeshCoverPoints::Kind;
			std::vector<std::size_t> lowPerRoom(rooms.size(), 0);
			std::vector<std::size_t> highPerRoom(rooms.size(), 0);
			std::size_t roomsWithCover = 0;
			for (const auto& point : cover.GetPoints()) {
				if (point.Room < 0 || static_cast<std::size_t>(point.Room) >= rooms.size()) {
					continue;
				}
				(point.CoverKind == CoverKind::Low ? lowPerRoom : highPerRoom)[static_cast<std::size_t>(point.Room)] += 1;
			}
			std::ofstream file(RegionsFileName, std::ios::binary | std::ios::app);
			for (std::size_t room = 0; room < rooms.size(); ++room) {
				if (lowPerRoom[room] + highPerRoom[room] > 0) {
					++roomsWithCover;
				}
				if (file) {
					char line[128];
					std::snprintf(line, sizeof(line), "物陰 部屋 %zu（%c）: 低い %zu・高い %zu\n", room,
						static_cast<char>('A' + room % 26), lowPerRoom[room], highPerRoom[room]);
					file << line;
				}
			}
			// 広い部屋（廊下などのつなぎ目を除く）には、物陰が1つ以上ある作り。
			Report(cover.CountKind(CoverKind::Low) > 0 && roomsWithCover >= rooms.size() / 2,
				"経路のメッシュから物陰の候補を作り、半分以上の部屋に物陰がある",
				Format("低い物陰 %.0f・高い物陰 %.0f", static_cast<double>(cover.CountKind(CoverKind::Low)),
					static_cast<double>(cover.CountKind(CoverKind::High))) +
				Format("、物陰のある部屋 %.0f / %.0f", static_cast<double>(roomsWithCover), static_cast<double>(rooms.size())));
		}

		void StageCheck::Report(bool passed, const std::string& name, const std::string& detail)
		{
			const std::string line = std::string(passed ? "[合格] " : "[不合格] ") + name + " : " + detail;
			m_results.push_back(line);
			if (passed) {
				Engine::LogInfo(line);
			}
			else {
				++m_failedCount;
				Engine::LogError(line);
			}
		}

		void StageCheck::FinishAll()
		{
			m_step = Step::Done;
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
				Engine::LogError("stagecheck_result.txt を書き込めませんでした。");
			}
			Engine::LogInfo(summary);
			// 通常の終了と同じ経路で閉じる（WM_CLOSE → WM_DESTROY → メッセージループの終了）。
			PostMessage(Engine::Application::GetWindowHandle(), WM_CLOSE, 0, 0);
		}
	} // namespace Component
} // namespace Game
