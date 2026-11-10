#include "CharacterFigure.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <tuple>
#include <type_traits>
#include <utility>

#include "../EnemyController/EnemyController.h"
#include "../PlayerController/PlayerController.h"
#include "../../../Engine/Component/ModelRenderer/ModelRenderer.h"
#include "../../../Engine/Component/Transform/Transform.h"
#include "../../../Engine/Editor/PropertyVisitor.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Utility/Debug.h"
#include "../../../Engine/Utility/DebugUI.h"

namespace Game {
	namespace Component {
		namespace {
			using Utility::HumanFigure::Joint;
			using Utility::HumanFigure::Role;

			// これより速く動いていれば歩いているとみなす（units/s）。押し合いでわずかに動いた時は歩かない。
			constexpr float MovingSpeedThreshold = 8.0f;
			// 1フレームでこれより速く動いたら、置き直し（リトライや自己検証）とみなして歩く周期を進めない。
			constexpr float TeleportSpeed = 400.0f;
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

			// 右腕の回転を左腕用に左右反転する（Y・Zの回転の向きが逆になる）。
			Engine::Vector3 MirrorArm(const Engine::Vector3& rotation) noexcept
			{
				return Engine::Vector3(rotation.x, -rotation.y, -rotation.z);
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
			BuildPose(MakeLivePoseInputs(), pose);
			ApplyPose(pose);
			UpdateCoverExtents();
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
			const float step = deltaTime / (std::max)(m_tuning.BlendSeconds, 0.001f);
			m_move = Approach(m_move, targets.Move, step);
			m_run = Approach(m_run, targets.Run, step);
			m_crouch = Approach(m_crouch, targets.Crouch, step);
			m_aim = Approach(m_aim, targets.Aim, step);
			m_sleep = Approach(m_sleep, targets.Sleep, step);
			m_cover = Approach(m_cover, targets.Cover, step);

			const float cycleLength = (std::max)(1.0f,
				Lerp(Lerp(m_tuning.WalkCycleLength, m_tuning.RunCycleLength, m_run), m_tuning.CrouchCycleLength, m_crouch));
			m_gaitPhase = std::fmod(m_gaitPhase + distance / cycleLength * 2.0f * Engine::PI, 2.0f * Engine::PI);
			m_time += deltaTime;

			Utility::HumanFigure::Pose pose;
			BuildPose(MakeLivePoseInputs(), pose);
			ApplyPose(pose);
			ApplyColors();
			if (m_isCoverExtentDirty) {
				UpdateCoverExtents();
			}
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

		CharacterFigure::PoseInputs CharacterFigure::MakeLivePoseInputs() const noexcept
		{
			PoseInputs inputs;
			inputs.Move = m_move;
			inputs.Run = m_run;
			inputs.Crouch = m_crouch;
			inputs.Aim = m_aim;
			inputs.Sleep = m_sleep;
			inputs.Cover = m_player ? m_cover : 0.0f;
			inputs.GaitPhase = m_gaitPhase;
			// 止まっている間はゆっくり呼吸する。
			inputs.Breathing = 0.025f * std::sin(m_time * 1.7f) * (1.0f - m_move);
			if (inputs.Cover > 0.0f && m_transform) {
				// 壁が体の右（+1）か左（-1）か。向きを変える途中（壁の外を向いている時）は0になり、左右が滑らかに入れ替わる。
				const Engine::Vector3 forward = Engine::Vector3::Transform(Engine::Vector3::UnitZ, m_transform->GetRotation());
				const Engine::Vector3 right(forward.z, 0.0f, -forward.x);
				inputs.WallSide = std::clamp((-m_player->GetCoverNormal()).Dot(right), -1.0f, 1.0f);
			}
			return inputs;
		}

		void CharacterFigure::BuildPose(const PoseInputs& inputs, Utility::HumanFigure::Pose& pose) const noexcept
		{
			const MotionTuning& t = m_tuning;
			const float s = std::sin(inputs.GaitPhase);
			const float c = std::cos(inputs.GaitPhase);
			const float run = inputs.Run;
			// カバー中（構えていない時）は、壁が高くても腰を落とした姿勢にする（低い物陰ではもともとしゃがんでいる）。
			const float coverLean = inputs.Cover * (1.0f - inputs.Aim);
			const float crouch = (std::max)(inputs.Crouch, t.CoverCrouchDepth * coverLean);
			const float move = inputs.Move;

			// 脚：ももを前後に振り、前へ運ぶ間だけひざを曲げる。しゃがむと、もも・ひざを大きく曲げた姿勢を基準にする。
			// カバー中も進む向きを向いて歩くので、脚の運びは同じ。
			const float thighAmplitude = move * Lerp(Lerp(t.WalkThighSwing, t.RunThighSwing, run), t.CrouchThighSwing, crouch);
			const float kneeAmplitude = move * Lerp(Lerp(t.WalkKneeSwing, t.RunKneeSwing, run), t.CrouchKneeSwing, crouch);
			const float baseThigh = t.CrouchThigh * crouch;
			const float baseKnee = t.CrouchKnee * crouch;
			At(pose, Joint::ThighL).x = baseThigh - thighAmplitude * s;
			At(pose, Joint::ThighR).x = baseThigh + thighAmplitude * s;
			At(pose, Joint::KneeL).x = baseKnee + kneeAmplitude * (std::max)(0.0f, c);
			At(pose, Joint::KneeR).x = baseKnee + kneeAmplitude * (std::max)(0.0f, -c);

			// 体：走ると前へ傾き、しゃがむと大きく前かがみになって顔だけ前を見る。止まっている間はゆっくり呼吸する。
			At(pose, Joint::Spine) = Engine::Vector3(t.StandSpine + t.RunLean * run * move + t.CrouchSpine * crouch + inputs.Breathing, 0.08f * move * s, 0.0f);
			At(pose, Joint::Head).x = t.CrouchHead * crouch - 0.1f * run * move;

			// 腕：脚と逆に振る。Aポーズの開きを少し閉じ、走ると肘を大きく曲げる。
			const float armAmplitude = move * Lerp(Lerp(t.WalkArmSwing, t.RunArmSwing, run), t.CrouchArmSwing, crouch);
			At(pose, Joint::ShoulderL) = Engine::Vector3(armAmplitude * s + t.CrouchShoulder * crouch, 0.0f, 0.15f);
			At(pose, Joint::ShoulderR) = Engine::Vector3(-armAmplitude * s + t.CrouchShoulder * crouch, 0.0f, -0.15f);
			const float elbow = -(0.15f + 0.3f * move + 1.1f * run * move) + t.CrouchElbow * crouch;
			At(pose, Joint::ElbowL).x = elbow;
			At(pose, Joint::ElbowR).x = elbow;

			// カバー：腰を落としたまま前かがみになり、壁の側へ体を寄りかからせて、壁側の手を顔の前で壁に付ける。
			// もう片方の腕は体の前へ下ろす。構え中はやめる。
			if (coverLean > 0.0f) {
				const float wallSide = inputs.WallSide;
				// Zを正に回すと上を向いた骨は左（-X）へ倒れるので、右へ寄りかかる時は負にする。
				At(pose, Joint::Spine).x += t.CoverSpineForward * coverLean;
				At(pose, Joint::Spine).z -= t.CoverSpineSide * wallSide * coverLean;
				At(pose, Joint::Head).x -= t.CoverHeadDown * coverLean;
				At(pose, Joint::Head).z += t.CoverHeadSide * wallSide * coverLean;
				// 右腕・左腕それぞれ、壁側なら壁に手を付ける形、反対側なら前へ下ろす形へ、壁の側の度合いで寄せる。
				const float rightWall = (std::max)(0.0f, wallSide) * coverLean;
				const float leftWall = (std::max)(0.0f, -wallSide) * coverLean;
				const Engine::Vector3 wallElbow(t.CoverWallElbow, 0.0f, 0.0f);
				const Engine::Vector3 freeElbow(t.CoverFreeElbow, 0.0f, 0.0f);
				At(pose, Joint::ShoulderR) = Lerp(At(pose, Joint::ShoulderR), t.CoverWallShoulder, rightWall);
				At(pose, Joint::ElbowR) = Lerp(At(pose, Joint::ElbowR), wallElbow, rightWall);
				At(pose, Joint::ShoulderL) = Lerp(At(pose, Joint::ShoulderL), MirrorArm(t.CoverFreeShoulder), rightWall);
				At(pose, Joint::ElbowL) = Lerp(At(pose, Joint::ElbowL), freeElbow, rightWall);
				At(pose, Joint::ShoulderL) = Lerp(At(pose, Joint::ShoulderL), MirrorArm(t.CoverWallShoulder), leftWall);
				At(pose, Joint::ElbowL) = Lerp(At(pose, Joint::ElbowL), wallElbow, leftWall);
				At(pose, Joint::ShoulderR) = Lerp(At(pose, Joint::ShoulderR), t.CoverFreeShoulder, leftWall);
				At(pose, Joint::ElbowR) = Lerp(At(pose, Joint::ElbowR), freeElbow, leftWall);
			}

			// 構え：右腕をまっすぐ前へ伸ばして銃を向け、左手を添える。脚の動きはそのまま。
			if (inputs.Aim > 0.0f) {
				At(pose, Joint::ShoulderR) = Lerp(At(pose, Joint::ShoulderR), Engine::Vector3(-1.5f, -0.2f, -0.31f), inputs.Aim);
				At(pose, Joint::ElbowR) = Lerp(At(pose, Joint::ElbowR), Engine::Vector3::Zero, inputs.Aim);
				At(pose, Joint::ShoulderL) = Lerp(At(pose, Joint::ShoulderL), Engine::Vector3(-1.4f, 0.55f, 0.31f), inputs.Aim);
				At(pose, Joint::ElbowL) = Lerp(At(pose, Joint::ElbowL), Engine::Vector3(-0.4f, 0.0f, 0.0f), inputs.Aim);
			}

			// 眠り：脚を前へ投げ出して座り込み、前へうなだれる。
			if (inputs.Sleep > 0.0f) {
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
					At(pose, joint) = Lerp(At(pose, joint), rotation, inputs.Sleep);
				}
			}

			// 足の裏は床と平行に保つ（もも・ひざの曲げを足首で打ち消す）。
			At(pose, Joint::ShoeL).x = -(At(pose, Joint::ThighL).x + At(pose, Joint::KneeL).x);
			At(pose, Joint::ShoeR).x = -(At(pose, Joint::ThighR).x + At(pose, Joint::KneeR).x);

			// 腰の高さは、低い方の足の裏が床に着く高さ。眠りでは床に座る高さへ下ろす。
			pose.HipHeight = Lerp(
				Utility::HumanFigure::ComputeGroundedHipHeight(pose),
				Utility::HumanFigure::SittingHipHeight,
				inputs.Sleep);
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

		void CharacterFigure::UpdateCoverExtents()
		{
			m_isCoverExtentDirty = false;
			for (int index = 0; index < static_cast<int>(m_coverExtents.size()); ++index) {
				// 止まっていて構えていない、カバーで落ち着いた姿勢。
				PoseInputs inputs;
				inputs.Cover = 1.0f;
				inputs.WallSide = (index & 1) ? 1.0f : -1.0f;
				inputs.Crouch = (index & 2) ? 1.0f : 0.0f;
				Utility::HumanFigure::Pose pose;
				BuildPose(inputs, pose);
				std::array<Engine::Matrix4x4, Utility::HumanFigure::JointCount> skin{};
				Utility::HumanFigure::ComputeSkinMatrices(pose, skin);
				// 体の前は+Z。腰の真下（Transformの位置）からの前後の一番遠い所。
				float front = 0.0f;
				float back = 0.0f;
				for (const PartRenderer& part : m_parts) {
					// 麻酔銃は構えた時だけ出るので数えない。
					if (part.ColorRole == Role::Weapon) {
						continue;
					}
					const Engine::Matrix4x4& matrix = skin[static_cast<std::size_t>(part.Bone)];
					for (const Engine::Vector3& point : part.Points) {
						const float z = Engine::Vector3::Transform(point, matrix).z;
						front = (std::max)(front, z);
						back = (std::max)(back, -z);
					}
				}
				m_coverExtents[static_cast<std::size_t>(index)] = { front * m_scale, back * m_scale };
			}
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
				if (sleepColored != m_isSleepColored || m_isPaletteDirty || !part.Renderer->HasDiffuseColorOverride()) {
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
			m_isPaletteDirty = false;
		}

		void CharacterFigure::Reflect(Engine::Editor::PropertyVisitor& visitor)
		{
			visitor.SetScope(Engine::Editor::PropertyScope::Kind);
			MotionTuning& t = m_tuning;
			bool changed = visitor.Float("blendSeconds", "姿勢を混ぜる秒数", t.BlendSeconds, { 0.01f, 0.5f, "%.2f" });
			if (visitor.BeginGroup("カバー")) {
				changed |= visitor.Float("coverCrouchDepth", "腰の深さ", t.CoverCrouchDepth, { 0.0f, 1.0f, "%.2f" });
				changed |= visitor.Float("coverSpineForward", "体の前かがみ", t.CoverSpineForward, { -0.5f, 1.0f, "%.2f" });
				changed |= visitor.Float("coverSpineSide", "壁への寄りかかり", t.CoverSpineSide, { -0.5f, 0.6f, "%.2f" });
				changed |= visitor.Float("coverHeadDown", "頭を起こす", t.CoverHeadDown, { -0.5f, 0.8f, "%.2f" });
				changed |= visitor.Float("coverHeadSide", "頭の傾き", t.CoverHeadSide, { -0.5f, 0.5f, "%.2f" });
				changed |= visitor.Vec3("coverWallShoulder", "壁側の肩", t.CoverWallShoulder, { -2.5f, 2.5f, "%.2f" });
				changed |= visitor.Float("coverWallElbow", "壁側のひじ", t.CoverWallElbow, { -2.5f, 0.0f, "%.2f" });
				changed |= visitor.Vec3("coverFreeShoulder", "反対側の肩", t.CoverFreeShoulder, { -2.5f, 2.5f, "%.2f" });
				changed |= visitor.Float("coverFreeElbow", "反対側のひじ", t.CoverFreeElbow, { -2.5f, 0.0f, "%.2f" });
				visitor.EndGroup();
			}
			if (visitor.BeginGroup("しゃがみ")) {
				changed |= visitor.Float("crouchThigh", "もも", t.CrouchThigh, { -2.0f, 0.0f, "%.2f" });
				changed |= visitor.Float("crouchKnee", "ひざ", t.CrouchKnee, { 0.0f, 2.8f, "%.2f" });
				changed |= visitor.Float("crouchSpine", "体の前かがみ", t.CrouchSpine, { -0.5f, 1.5f, "%.2f" });
				changed |= visitor.Float("crouchHead", "頭", t.CrouchHead, { -1.0f, 0.5f, "%.2f" });
				changed |= visitor.Float("crouchShoulder", "肩", t.CrouchShoulder, { -1.5f, 0.5f, "%.2f" });
				changed |= visitor.Float("crouchElbow", "ひじ", t.CrouchElbow, { -1.5f, 0.5f, "%.2f" });
				visitor.EndGroup();
			}
			if (visitor.BeginGroup("歩き・走り")) {
				changed |= visitor.Float("standSpine", "立ちの前傾", t.StandSpine, { -0.3f, 0.5f, "%.2f" });
				changed |= visitor.Float("runLean", "走りの前傾", t.RunLean, { 0.0f, 0.8f, "%.2f" });
				changed |= visitor.Float("walkCycleLength", "歩きの周期の距離", t.WalkCycleLength, { 10.0f, 200.0f, "%.0f" });
				changed |= visitor.Float("runCycleLength", "走りの周期の距離", t.RunCycleLength, { 10.0f, 300.0f, "%.0f" });
				changed |= visitor.Float("crouchCycleLength", "しゃがみの周期の距離", t.CrouchCycleLength, { 10.0f, 200.0f, "%.0f" });
				changed |= visitor.Float("walkThighSwing", "ももの振り（歩き）", t.WalkThighSwing, { 0.0f, 1.5f, "%.2f" });
				changed |= visitor.Float("runThighSwing", "ももの振り（走り）", t.RunThighSwing, { 0.0f, 1.5f, "%.2f" });
				changed |= visitor.Float("crouchThighSwing", "ももの振り（しゃがみ）", t.CrouchThighSwing, { 0.0f, 1.5f, "%.2f" });
				changed |= visitor.Float("walkKneeSwing", "ひざの振り（歩き）", t.WalkKneeSwing, { 0.0f, 2.5f, "%.2f" });
				changed |= visitor.Float("runKneeSwing", "ひざの振り（走り）", t.RunKneeSwing, { 0.0f, 2.5f, "%.2f" });
				changed |= visitor.Float("crouchKneeSwing", "ひざの振り（しゃがみ）", t.CrouchKneeSwing, { 0.0f, 2.5f, "%.2f" });
				changed |= visitor.Float("walkArmSwing", "腕の振り（歩き）", t.WalkArmSwing, { 0.0f, 1.5f, "%.2f" });
				changed |= visitor.Float("runArmSwing", "腕の振り（走り）", t.RunArmSwing, { 0.0f, 1.5f, "%.2f" });
				changed |= visitor.Float("crouchArmSwing", "腕の振り（しゃがみ）", t.CrouchArmSwing, { 0.0f, 1.5f, "%.2f" });
				visitor.EndGroup();
			}
			if (changed) {
				// 姿勢の値が変わったら、カバーで体が壁の陰に入る広がりを測り直す。
				m_isCoverExtentDirty = true;
			}

			if (visitor.BeginGroup("色")) {
				// 色分けの名前（JSONのキー）と表示名。並びはHumanFigure::Roleと同じ。
				struct RoleName {
					const char* Key;
					const char* Label;
				};
				static constexpr RoleName RoleNames[] = {
					{ "colorSkin", "頭" }, { "colorTorso", "胴" }, { "colorPelvis", "腰" }, { "colorArm", "腕" },
					{ "colorHand", "手" }, { "colorLeg", "脚" }, { "colorFoot", "靴" }, { "colorAccent", "ゴーグル" },
					{ "colorHorn", "角" }, { "colorEyes", "目" }, { "colorWeapon", "麻酔銃" }, { "colorFace", "顔" } };
				static_assert(std::size(RoleNames) == std::tuple_size_v<decltype(Palette::Colors)>);
				bool paletteChanged = false;
				for (std::size_t role = 0; role < std::size(RoleNames); ++role) {
					// この人型が持つ部位の色だけを出す（主人公に角の色は出さない）。
					const bool isUsed = std::any_of(m_parts.begin(), m_parts.end(), [role](const PartRenderer& part) {
						return static_cast<std::size_t>(part.ColorRole) == role;
					});
					if (isUsed) {
						paletteChanged |= visitor.ColorValue(RoleNames[role].Key, RoleNames[role].Label, m_palette.Colors[role]);
					}
				}
				visitor.EndGroup();
				if (paletteChanged) {
					m_isPaletteDirty = true;
					ApplyColors();
				}
			}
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
				if (m_player) {
					const CoverExtent high = GetCoverExtent(true, false);
					const CoverExtent low = GetCoverExtent(true, true);
					ImGui::Text("カバーの体の広がり 前 %.1f・後ろ %.1f（しゃがみ 前 %.1f・後ろ %.1f）", high.Front, high.Back, low.Front, low.Back);
				}
				Engine::DebugUI::EndDebugPanel();
			}
		}

	} // namespace Component
} // namespace Game
