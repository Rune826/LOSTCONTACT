#include "CharacterFigure.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "../EnemyController/EnemyController.h"
#include "../PlayerController/PlayerController.h"
#include "../../../Engine/Component/ModelRenderer/ModelRenderer.h"
#include "../../../Engine/Component/Transform/Transform.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Utility/Debug.h"
#include "../../../Engine/Utility/DebugUI.h"

namespace Game {
	namespace Component {
		namespace {
			using Utility::HumanFigure::Joint;
			using Utility::HumanFigure::Role;

			// 企画書「見た目（初版の値）」：姿勢は約0.1秒で滑らかに混ぜる。
			constexpr float BlendSeconds = 0.1f;
			// これより速く動いていれば歩いているとみなす（units/s）。押し合いでわずかに動いた時は歩かない。
			constexpr float MovingSpeedThreshold = 8.0f;
			// 1フレームでこれより速く動いたら、置き直し（リトライや自己検証）とみなして歩く周期を進めない。
			constexpr float TeleportSpeed = 400.0f;
			// 歩く周期（左右1歩ずつ）で進む距離（ワールド単位）。脚の振り幅と合わせ、足が床を滑らないようにしてある。
			constexpr float WalkCycleLength = 70.0f;
			constexpr float RunCycleLength = 120.0f;
			constexpr float CrouchCycleLength = 46.0f;
			// カバー中に腰を落とす深さ（しゃがみを1とした割合）。
			constexpr float CoverCrouchDepth = 0.6f;
			// 眠っている間の体の暗さ。
			constexpr float SleepingColorScale = 0.45f;
			// 影は床（Y=0）と重ならないよう、少しだけ浮かせる。
			constexpr float ShadowLift = 0.6f;

			float Lerp(float a, float b, float t) noexcept
			{
				return a + (b - a) * t;
			}

			Engine::Vector3 Lerp(const Engine::Vector3& a, const Engine::Vector3& b, float t) noexcept
			{
				return a + (b - a) * t;
			}

			float Approach(float current, float target, float step) noexcept
			{
				return current < target
					? (std::min)(target, current + step)
					: (std::max)(target, current - step);
			}

			Engine::Vector3& At(Utility::HumanFigure::Pose& pose, Joint joint) noexcept
			{
				return pose.Rotations[static_cast<std::size_t>(joint)];
			}
		}

		CharacterFigure::CharacterFigure(
			std::vector<PartRenderer> parts,
			Engine::Component::ModelRenderer* shadow,
			const Palette& palette,
			float height) noexcept
			: m_parts(std::move(parts)),
			m_shadow(shadow),
			m_palette(palette),
			m_scale(height > 0.0f ? height / Utility::HumanFigure::ModelHeight : 1.0f)
		{
		}

		void CharacterFigure::Init()
		{
			Engine::GameObject* owner = GetOwner();
			m_transform = owner ? owner->GetComponent<Engine::Component::Transform>() : nullptr;
			if (!m_transform || m_parts.empty()) {
				Engine::LogError("CharacterFigureにはTransformと部位のModelRendererが必要です。");
				SetActive(false);
				return;
			}
			for (const PartRenderer& part : m_parts) {
				if (!part.Renderer) {
					Engine::LogError("CharacterFigureの部位にModelRendererがありません。");
					SetActive(false);
					return;
				}
			}
			// 生成直後の1フレーム目から、立った姿勢で描く。
			ApplyColors();
			Utility::HumanFigure::Pose pose;
			BuildPose(pose);
			ApplyPose(pose);
			// 見出しはInitの後で付くので、登録は常に行い、見出しが無ければ描かない。
			m_debugFunctionId = Engine::DebugUI::RegisterDebugFunction(
				[this]() {
					DrawDebugUI();
				});
		}

		void CharacterFigure::LateUpdate(float deltaTime)
		{
			if (!m_transform || !std::isfinite(deltaTime) || deltaTime <= 0.0f) {
				return;
			}
			// 押し戻し後に実際に動いた水平距離から、速さと歩く周期の進みを決める。
			const Engine::Vector3 position = m_transform->GetPosition();
			float distance = 0.0f;
			if (m_hasPreviousPosition) {
				distance = Engine::Vector3(position.x - m_previousPosition.x, 0.0f, position.z - m_previousPosition.z).Length();
				if (!std::isfinite(distance) || distance / deltaTime > TeleportSpeed) {
					distance = 0.0f;
				}
			}
			m_previousPosition = position;
			m_hasPreviousPosition = true;
			const float speed = distance / deltaTime;

			const MotionTargets targets = ReadTargets(speed);
			const float step = deltaTime / BlendSeconds;
			m_move = Approach(m_move, targets.Move, step);
			m_run = Approach(m_run, targets.Run, step);
			m_crouch = Approach(m_crouch, targets.Crouch, step);
			m_aim = Approach(m_aim, targets.Aim, step);
			m_sleep = Approach(m_sleep, targets.Sleep, step);
			m_cover = Approach(m_cover, targets.Cover, step);

			const float cycleLength = Lerp(Lerp(WalkCycleLength, RunCycleLength, m_run), CrouchCycleLength, m_crouch);
			m_gaitPhase = std::fmod(m_gaitPhase + distance / cycleLength * 2.0f * Engine::PI, 2.0f * Engine::PI);
			m_time += deltaTime;

			Utility::HumanFigure::Pose pose;
			BuildPose(pose);
			ApplyPose(pose);
			ApplyColors();
		}

		void CharacterFigure::Uninit()
		{
			Engine::DebugUI::UnregisterDebugFunction(m_debugFunctionId);
			m_debugFunctionId = Engine::InvalidDebugFunctionId;
			m_parts.clear();
			m_shadow = nullptr;
			m_transform = nullptr;
			m_player = nullptr;
			m_enemy = nullptr;
		}

		void CharacterFigure::SetVisible(bool visible) noexcept
		{
			m_isVisible = visible;
			ApplyColors();
		}

		CharacterFigure::MotionTargets CharacterFigure::ReadTargets(float horizontalSpeed) const noexcept
		{
			MotionTargets targets;
			const bool moving = horizontalSpeed > MovingSpeedThreshold;
			if (m_player) {
				targets.Crouch = m_player->IsCrouching() ? 1.0f : 0.0f;
				targets.Run = m_player->IsRunning() ? 1.0f : 0.0f;
				targets.Aim = m_player->IsAiming() ? 1.0f : 0.0f;
				targets.Cover = m_player->IsInCover() ? 1.0f : 0.0f;
				targets.Move = moving ? 1.0f : 0.0f;
			}
			else if (m_enemy) {
				const bool sleeping = m_enemy->IsSleeping();
				targets.Sleep = sleeping ? 1.0f : 0.0f;
				targets.Run = m_enemy->GetState() == EnemyController::State::Chase ? 1.0f : 0.0f;
				targets.Move = moving && !sleeping ? 1.0f : 0.0f;
			}
			return targets;
		}

		void CharacterFigure::BuildPose(Utility::HumanFigure::Pose& pose) const noexcept
		{
			const float s = std::sin(m_gaitPhase);
			const float c = std::cos(m_gaitPhase);
			const float run = m_run;
			// カバー中（構えていない時）は、壁が高くても腰を落とした姿勢にする（低い物陰ではもともとしゃがんでいる）。
			const float coverLean = m_cover * (1.0f - m_aim);
			const float crouch = (std::max)(m_crouch, CoverCrouchDepth * coverLean);
			const float move = m_move;

			// 脚：ももを前後に振り、前へ運ぶ間だけひざを曲げる。しゃがむと、もも・ひざを大きく曲げた姿勢を基準にする。
			// カバー中も進む向きを向いて歩くので、脚の運びは同じ。
			const float thighAmplitude = move * Lerp(Lerp(0.42f, 0.75f, run), 0.32f, crouch);
			const float kneeAmplitude = move * Lerp(Lerp(0.6f, 1.3f, run), 0.45f, crouch);
			const float baseThigh = -1.35f * crouch;
			const float baseKnee = 2.4f * crouch;
			At(pose, Joint::ThighL).x = baseThigh - thighAmplitude * s;
			At(pose, Joint::ThighR).x = baseThigh + thighAmplitude * s;
			At(pose, Joint::KneeL).x = baseKnee + kneeAmplitude * (std::max)(0.0f, c);
			At(pose, Joint::KneeR).x = baseKnee + kneeAmplitude * (std::max)(0.0f, -c);

			// 体：走ると前へ傾き、しゃがむと大きく前かがみになって顔だけ前を見る。止まっている間はゆっくり呼吸する。
			const float breathing = 0.025f * std::sin(m_time * 1.7f) * (1.0f - move);
			At(pose, Joint::Spine) = Engine::Vector3(0.03f + 0.17f * run * move + 0.82f * crouch + breathing, 0.08f * move * s, 0.0f);
			At(pose, Joint::Head).x = -0.35f * crouch - 0.1f * run * move;

			// 腕：脚と逆に振る。Aポーズの開きを少し閉じ、走ると肘を大きく曲げる。
			const float armAmplitude = move * Lerp(Lerp(0.35f, 0.75f, run), 0.2f, crouch);
			At(pose, Joint::ShoulderL) = Engine::Vector3(armAmplitude * s - 0.35f * crouch, 0.0f, 0.15f);
			At(pose, Joint::ShoulderR) = Engine::Vector3(-armAmplitude * s - 0.35f * crouch, 0.0f, -0.15f);
			const float elbow = -(0.15f + 0.3f * move + 1.1f * run * move) - 0.5f * crouch;
			At(pose, Joint::ElbowL).x = elbow;
			At(pose, Joint::ElbowR).x = elbow;

			// カバー：腰を落としたまま前かがみになり、壁の側へ体を寄りかからせて、壁側の手を顔の前で壁に付ける。
			// もう片方の腕は体の前へ下ろす。構え中はやめる。
			if (coverLean > 0.0f && m_player && m_transform) {
				// 壁が体の右（+1）か左（-1）か。向きを変える途中（壁の外を向いている時）は0になり、左右が滑らかに入れ替わる。
				const Engine::Vector3 forward = Engine::Vector3::Transform(Engine::Vector3::UnitZ, m_transform->GetRotation());
				const Engine::Vector3 right(forward.z, 0.0f, -forward.x);
				const float wallSide = std::clamp((-m_player->GetCoverNormal()).Dot(right), -1.0f, 1.0f);
				// Zを正に回すと上を向いた骨は左（-X）へ倒れるので、右へ寄りかかる時は負にする。
				At(pose, Joint::Spine).x += 0.15f * coverLean;
				At(pose, Joint::Spine).z -= 0.18f * wallSide * coverLean;
				At(pose, Joint::Head).x -= 0.12f * coverLean;
				At(pose, Joint::Head).z += 0.1f * wallSide * coverLean;
				// 右腕・左腕それぞれ、壁側なら壁に手を付ける形、反対側なら前へ下ろす形へ、壁の側の度合いで寄せる。
				const float rightWall = (std::max)(0.0f, wallSide) * coverLean;
				const float leftWall = (std::max)(0.0f, -wallSide) * coverLean;
				At(pose, Joint::ShoulderR) = Lerp(At(pose, Joint::ShoulderR), Engine::Vector3(-0.95f, 0.0f, 0.3f), rightWall);
				At(pose, Joint::ElbowR) = Lerp(At(pose, Joint::ElbowR), Engine::Vector3(-1.3f, 0.0f, 0.0f), rightWall);
				At(pose, Joint::ShoulderL) = Lerp(At(pose, Joint::ShoulderL), Engine::Vector3(-0.35f, 0.0f, 0.05f), rightWall);
				At(pose, Joint::ElbowL) = Lerp(At(pose, Joint::ElbowL), Engine::Vector3(-0.7f, 0.0f, 0.0f), rightWall);
				At(pose, Joint::ShoulderL) = Lerp(At(pose, Joint::ShoulderL), Engine::Vector3(-0.95f, 0.0f, -0.3f), leftWall);
				At(pose, Joint::ElbowL) = Lerp(At(pose, Joint::ElbowL), Engine::Vector3(-1.3f, 0.0f, 0.0f), leftWall);
				At(pose, Joint::ShoulderR) = Lerp(At(pose, Joint::ShoulderR), Engine::Vector3(-0.35f, 0.0f, -0.05f), leftWall);
				At(pose, Joint::ElbowR) = Lerp(At(pose, Joint::ElbowR), Engine::Vector3(-0.7f, 0.0f, 0.0f), leftWall);
			}

			// 構え：右腕をまっすぐ前へ伸ばして銃を向け、左手を添える。脚の動きはそのまま。
			if (m_aim > 0.0f) {
				At(pose, Joint::ShoulderR) = Lerp(At(pose, Joint::ShoulderR), Engine::Vector3(-1.5f, -0.2f, -0.31f), m_aim);
				At(pose, Joint::ElbowR) = Lerp(At(pose, Joint::ElbowR), Engine::Vector3::Zero, m_aim);
				At(pose, Joint::ShoulderL) = Lerp(At(pose, Joint::ShoulderL), Engine::Vector3(-1.4f, 0.55f, 0.31f), m_aim);
				At(pose, Joint::ElbowL) = Lerp(At(pose, Joint::ElbowL), Engine::Vector3(-0.4f, 0.0f, 0.0f), m_aim);
			}

			// 眠り：脚を前へ投げ出して座り込み、前へうなだれる。
			if (m_sleep > 0.0f) {
				const std::pair<Joint, Engine::Vector3> sleeping[] = {
					{ Joint::ThighL, Engine::Vector3(-1.45f, 0.0f, 0.0f) },
					{ Joint::ThighR, Engine::Vector3(-1.45f, 0.0f, 0.0f) },
					{ Joint::KneeL, Engine::Vector3(0.15f, 0.0f, 0.0f) },
					{ Joint::KneeR, Engine::Vector3(0.15f, 0.0f, 0.0f) },
					{ Joint::Spine, Engine::Vector3(0.55f, 0.0f, 0.0f) },
					{ Joint::Head, Engine::Vector3(0.55f, 0.0f, 0.0f) },
					{ Joint::ShoulderL, Engine::Vector3(0.25f, 0.0f, 0.15f) },
					{ Joint::ShoulderR, Engine::Vector3(0.25f, 0.0f, -0.15f) },
					{ Joint::ElbowL, Engine::Vector3(-0.4f, 0.0f, 0.0f) },
					{ Joint::ElbowR, Engine::Vector3(-0.4f, 0.0f, 0.0f) },
				};
				for (const auto& [joint, rotation] : sleeping) {
					At(pose, joint) = Lerp(At(pose, joint), rotation, m_sleep);
				}
			}

			// 足の裏は床と平行に保つ（もも・ひざの曲げを足首で打ち消す）。
			At(pose, Joint::ShoeL).x = -(At(pose, Joint::ThighL).x + At(pose, Joint::KneeL).x);
			At(pose, Joint::ShoeR).x = -(At(pose, Joint::ThighR).x + At(pose, Joint::KneeR).x);

			// 腰の高さは、低い方の足の裏が床に着く高さ。眠りでは床に座る高さへ下ろす。
			pose.HipHeight = Lerp(
				Utility::HumanFigure::ComputeGroundedHipHeight(pose),
				Utility::HumanFigure::SittingHipHeight,
				m_sleep);
		}

		void CharacterFigure::ApplyPose(const Utility::HumanFigure::Pose& pose)
		{
			std::array<Engine::Matrix4x4, Utility::HumanFigure::JointCount> skin{};
			Utility::HumanFigure::ComputeSkinMatrices(pose, skin);
			const Engine::Matrix4x4 scale = Engine::Matrix4x4::CreateScale(m_scale);
			for (const PartRenderer& part : m_parts) {
				part.Renderer->SetPoseOffset(skin[static_cast<std::size_t>(part.Bone)] * scale);
			}
			if (m_shadow) {
				m_shadow->SetPoseOffset(Engine::Matrix4x4::CreateTranslation(0.0f, ShadowLift, 0.0f));
			}
			// 自己検証が見た目の背丈と足の着き方を確かめられるよう、頭の上と足の裏の高さを残す。
			m_headTopHeight = Engine::Vector3::Transform(
				Utility::HumanFigure::GetHeadTopPoint(), skin[static_cast<std::size_t>(Joint::Head)]).y * m_scale;
			m_lowestSoleHeight = (std::min)(
				Engine::Vector3::Transform(Utility::HumanFigure::GetSolePoint(true), skin[static_cast<std::size_t>(Joint::ShoeL)]).y,
				Engine::Vector3::Transform(Utility::HumanFigure::GetSolePoint(false), skin[static_cast<std::size_t>(Joint::ShoeR)]).y) * m_scale;
		}

		void CharacterFigure::ApplyColors()
		{
			const bool sleepColored = m_sleep >= 0.5f;
			const bool weaponShown = m_aim >= 0.5f;
			for (const PartRenderer& part : m_parts) {
				bool shown = m_isVisible;
				if (part.ColorRole == Role::Eyes) {
					shown = shown && !sleepColored;
				}
				else if (part.ColorRole == Role::Weapon) {
					shown = shown && weaponShown;
				}
				part.Renderer->SetActive(shown);
				if (sleepColored != m_isSleepColored || !part.Renderer->HasDiffuseColorOverride()) {
					Engine::Color color = m_palette.Get(part.ColorRole);
					if (sleepColored) {
						color = Engine::Color(color.x * SleepingColorScale, color.y * SleepingColorScale, color.z * SleepingColorScale, color.w);
					}
					part.Renderer->SetDiffuseColorOverride(color);
				}
			}
			if (m_shadow) {
				m_shadow->SetActive(m_isVisible);
			}
			m_isSleepColored = sleepColored;
			m_isWeaponShown = weaponShown;
		}

		void CharacterFigure::DrawDebugUI()
		{
			if (m_debugLabel.empty()) {
				return;
			}
			if (Engine::DebugUI::BeginDebugPanel(m_debugLabel.c_str(), "見た目")) {
				ImGui::Text("歩き %.2f / 走り %.2f / しゃがみ %.2f", m_move, m_run, m_crouch);
				ImGui::Text("構え %.2f / 眠り %.2f / カバー %.2f / 周期 %.0f度", m_aim, m_sleep, m_cover, DirectX::XMConvertToDegrees(m_gaitPhase));
				ImGui::Text("頭の上 %.1f / 足の裏 %.1f", m_headTopHeight, m_lowestSoleHeight);
				Engine::DebugUI::EndDebugPanel();
			}
		}
	} // namespace Component
} // namespace Game
