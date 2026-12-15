//! @file Animator.cpp
//! @brief Animatorコンポーネントの実装

#include "Animator.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "../SkinnedModelRenderer/SkinnedModelRenderer.h"
#include "../../GameObject/GameObject.h"
#include "../../Resource/Animation/AnimationClipResource.h"
#include "../../Resource/Model/SkinnedModelResource/SkinnedModelResource.h"
#include "../../Utility/Debug/Debug.h"

namespace Engine {
	namespace Component {
		namespace {
			//! これより小さい差（位置・拡大率はワールド単位、回転はラジアン）は、慣性補間で縮めずに捨てる。
			constexpr float InertialEpsilon = 1.0e-5f;
		}

		// -----------------------------------------------------------------------------
		// 慣性補間（切り替える直前の姿勢との差を、動いていた速さを引き継いで0まで縮める）
		// -----------------------------------------------------------------------------

		//----------------------------------------------------------------------------
		//! 始めの差と速さから、差の縮み方を決める。
		//! @detail 差が広がる向きの速さは捨て、差が縮む向きへ速く動いていた時は秒数を短くする（行き過ぎて見えないように）。
		//----------------------------------------------------------------------------
		void Animator::InertialCurve::Set(float x0, float v0, float blendSeconds) noexcept
		{
			Duration = 0.0f;
			if (!std::isfinite(x0) || !(x0 > InertialEpsilon) || !std::isfinite(blendSeconds) || !(blendSeconds > 0.0f)) {
				return;
			}
			// 差が広がる向きへ動いていた時は、その速さを捨てる（引き継ぐと、差がいったん広がってから戻り、行き過ぎて見える）。
			const float velocity = std::isfinite(v0) ? (std::min)(v0, 0.0f) : 0.0f;
			// 差が縮む向きへ速く動いていた時は、その速さのまま縮み切れる秒数で終える（秒数いっぱい掛けると、0を越えて行き過ぎる）。
			float duration = blendSeconds;
			if (velocity < 0.0f) {
				duration = (std::min)(duration, -5.0f * x0 / velocity);
			}
			// 始めの加速度は、差を0へ戻す向き（正）だけ使う。止まっていた時は x0 × (1 − 10s³ + 15s⁴ − 6s⁵) の形になる。
			const float duration2 = duration * duration;
			const float acceleration = (std::max)(0.0f, (-8.0f * velocity * duration - 20.0f * x0) / duration2);
			X0 = x0;
			V0 = velocity;
			A0 = acceleration;
			A = -(acceleration * duration2 + 6.0f * velocity * duration + 12.0f * x0) / (2.0f * duration2 * duration2 * duration);
			B = (3.0f * acceleration * duration2 + 16.0f * velocity * duration + 30.0f * x0) / (2.0f * duration2 * duration2);
			C = -(3.0f * acceleration * duration2 + 12.0f * velocity * duration + 20.0f * x0) / (2.0f * duration2 * duration);
			Duration = duration;
		}

		//----------------------------------------------------------------------------
		//! 切り替えてからtime秒の時の差を返す。
		//! @detail 負の時刻は0として扱う。
		//----------------------------------------------------------------------------
		float Animator::InertialCurve::Evaluate(float time) const noexcept
		{
			if (!(Duration > 0.0f) || time >= Duration) {
				return 0.0f;
			}
			const float t = (std::max)(time, 0.0f);
			return ((((A * t + B) * t + C) * t + A0 * 0.5f) * t + V0) * t + X0;
		}

		//----------------------------------------------------------------------------
		//! 切り替えを始める。
		//! @detail ここでは姿勢を覚えるだけ。差は、次にEvaluateLayerで新しいクリップの姿勢を作った時に求める。
		//----------------------------------------------------------------------------
		void Animator::BeginTransition(Layer& layer, const LocalPose& from, const LocalPose& fromPrevious, float deltaTime, float blendSeconds)
		{
			layer.TransitionFrom = from;
			layer.TransitionFromPrevious = fromPrevious;
			layer.TransitionDeltaTime = std::isfinite(deltaTime) ? (std::max)(deltaTime, 0.0f) : 0.0f;
			layer.FadeSeconds = blendSeconds;
			layer.FadeElapsed = 0.0f;
			layer.HasPendingTransition = true;
		}

		//----------------------------------------------------------------------------
		//! 新しいクリップの姿勢（layer.Pose）と、切り替える直前の姿勢から、骨ごとの差と縮み方を求める。
		//! @detail 覚えておいた姿勢の骨の数がlayer.Poseと合わない時は、差を全部0にする。
		//----------------------------------------------------------------------------
		void Animator::ComputeInertialOffsets(Layer& layer)
		{
			const std::size_t boneCount = layer.Pose.Rotations.size();
			layer.Inertial.assign(boneCount, InertialBone{});
			if (layer.TransitionFrom.Rotations.size() != boneCount || layer.TransitionFromPrevious.Rotations.size() != boneCount) {
				return;
			}
			const float deltaTime = layer.TransitionDeltaTime;
			const float blendSeconds = layer.FadeSeconds;
			// 位置・拡大率：差の向きを軸にして、その向きの長さを縮める。1フレーム前の差を同じ軸へ写して、差が変わっていた速さを求める。
			const auto setVector = [deltaTime, blendSeconds](const Vector3& from, const Vector3& fromPrevious, const Vector3& target,
				Vector3& outAxis, InertialCurve& outCurve) {
				const Vector3 offset = from - target;
				const float length = offset.Length();
				if (!(length > InertialEpsilon)) {
					return;
				}
				outAxis = offset / length;
				const float previous = (fromPrevious - target).Dot(outAxis);
				outCurve.Set(length, deltaTime > 0.0f ? (length - previous) / deltaTime : 0.0f, blendSeconds);
			};
			for (std::size_t bone = 0; bone < boneCount; ++bone) {
				InertialBone& inertial = layer.Inertial[bone];
				setVector(layer.TransitionFrom.Translations[bone], layer.TransitionFromPrevious.Translations[bone],
					layer.Pose.Translations[bone], inertial.TranslationAxis, inertial.Translation);
				setVector(layer.TransitionFrom.Scales[bone], layer.TransitionFromPrevious.Scales[bone],
					layer.Pose.Scales[bone], inertial.ScaleAxis, inertial.Scale);

				// 回転：新しいクリップの回転のあとに掛ける差の回転（新しい回転 → 差 ＝ 直前の回転）を、軸と角度にして角度を縮める。
				Quaternion inverseTarget;
				layer.Pose.Rotations[bone].Inverse(inverseTarget);
				Quaternion offset = inverseTarget * layer.TransitionFrom.Rotations[bone];
				offset.Normalize();
				if (offset.w < 0.0f) {
					offset = -offset;
				}
				const float angle = 2.0f * std::acos(std::clamp(offset.w, -1.0f, 1.0f));
				const float sinHalf = std::sqrt((std::max)(0.0f, 1.0f - offset.w * offset.w));
				if (!(angle > InertialEpsilon) || !(sinHalf > InertialEpsilon)) {
					continue;
				}
				inertial.RotationAxis = Vector3(offset.x, offset.y, offset.z) / sinHalf;
				Quaternion previous = inverseTarget * layer.TransitionFromPrevious.Rotations[bone];
				previous.Normalize();
				if (previous.Dot(offset) < 0.0f) {
					previous = -previous;
				}
				// 1フレーム前の差の、同じ軸まわりの角度。
				const float previousAngle =
					2.0f * std::atan2(Vector3(previous.x, previous.y, previous.z).Dot(inertial.RotationAxis), previous.w);
				inertial.Rotation.Set(angle, deltaTime > 0.0f ? (angle - previousAngle) / deltaTime : 0.0f, blendSeconds);
			}
		}

		//----------------------------------------------------------------------------
		//! layer.Poseに、縮めている途中の差を足す。
		//! @detail 切り替えてからの秒数（FadeElapsed）での差を、位置・拡大率は差の向きへ、回転は差の回転軸まわりに足す。
		//----------------------------------------------------------------------------
		void Animator::ApplyInertialOffsets(Layer& layer)
		{
			const std::size_t boneCount = (std::min)(layer.Pose.Rotations.size(), layer.Inertial.size());
			const float time = layer.FadeElapsed;
			for (std::size_t bone = 0; bone < boneCount; ++bone) {
				const InertialBone& inertial = layer.Inertial[bone];
				const float translation = inertial.Translation.Evaluate(time);
				if (translation != 0.0f) {
					layer.Pose.Translations[bone] += inertial.TranslationAxis * translation;
				}
				const float scale = inertial.Scale.Evaluate(time);
				if (scale != 0.0f) {
					layer.Pose.Scales[bone] += inertial.ScaleAxis * scale;
				}
				const float angle = inertial.Rotation.Evaluate(time);
				if (angle != 0.0f) {
					const float halfAngle = angle * 0.5f;
					const Vector3 axis = inertial.RotationAxis * std::sin(halfAngle);
					Quaternion rotation = layer.Pose.Rotations[bone] * Quaternion(axis.x, axis.y, axis.z, std::cos(halfAngle));
					rotation.Normalize();
					layer.Pose.Rotations[bone] = rotation;
				}
			}
		}

		//----------------------------------------------------------------------------
		//! 同じGameObjectのSkinnedModelRendererからモデルを受け取り、骨の数だけ行列とレイヤー0（全身）を用意する。
		//! @detail モデルを読み込めたSkinnedModelRendererが無ければ、エラーを出して何もしない（この後の操作も効かない）。
		//----------------------------------------------------------------------------
		void Animator::Init()
		{
			m_renderer = m_owner ? m_owner->GetComponent<SkinnedModelRenderer>() : nullptr;
			if (!m_renderer || !m_renderer->GetModel()) {
				LogError("Animatorは、モデルを読み込めたSkinnedModelRendererの後に追加してください。");
				return;
			}
			m_model = m_renderer->GetModel();

			const std::size_t boneCount = m_model->GetBones().size();
			m_modelMatrices.assign(boneCount, Matrix4x4::Identity);
			m_skinMatrices.assign(boneCount, Matrix4x4::Identity);
			ResizePose(m_finalPose);

			// レイヤー0は全身。
			Layer base;
			base.Mask.assign(boneCount, 1.0f);
			base.Weight = 1.0f;
			ResizePose(base.Pose);
			m_layers.push_back(std::move(base));
		}

		//----------------------------------------------------------------------------
		//! レイヤー・確かめ用の再生・骨の行列を捨て、SkinnedModelRendererへの参照を外す。
		//----------------------------------------------------------------------------
		void Animator::Uninit()
		{
			m_renderer = nullptr;
			m_model.reset();
			m_layers.clear();
			m_preview = {};
			m_isPreviewing = false;
			m_modelMatrices.clear();
			m_skinMatrices.clear();
		}

		//----------------------------------------------------------------------------
		//! 姿勢を骨の数にそろえ、バインド姿勢で埋める。
		//----------------------------------------------------------------------------
		void Animator::ResizePose(LocalPose& pose) const
		{
			// バインド姿勢で埋める。クリップにキーが無い骨は、この値のまま使われる。
			const std::vector<Resource::SkeletonBone>& bones = m_model->GetBones();
			pose.Translations.resize(bones.size());
			pose.Rotations.resize(bones.size());
			pose.Scales.resize(bones.size());
			for (std::size_t index = 0; index < bones.size(); ++index) {
				pose.Translations[index] = bones[index].BindTranslation;
				pose.Rotations[index] = bones[index].BindRotation;
				pose.Scales[index] = bones[index].BindScale;
			}
		}

		//----------------------------------------------------------------------------
		//! レイヤーを足して番号を返す（最初からあるレイヤー0は全身）。
		//! @detail 足した直後の重みは0（SetLayerWeightで上げる）。
		//! keepModelOrientationをtrueにすると、下のレイヤーで腰が傾いても、上半身はクリップどおりの向きを保つ
		//! （しゃがんだ脚の上に、立って構えた上半身をまっすぐ載せる、など）。
		//! 骨が見つからない時は、エラーを出す。
		//----------------------------------------------------------------------------
		int Animator::AddLayer(const std::string& maskRootBone, bool keepModelOrientation)
		{
			if (!m_model) {
				return -1;
			}
			const int root = m_model->FindBone(maskRootBone);
			if (root < 0) {
				LogError("Animatorのレイヤーの基準にする骨がありません: " + maskRootBone);
				return -1;
			}

			// 親は必ず前にあるので、前から順に「自分が基準の骨か、親がこのレイヤーに入っているか」で決められる。
			const std::vector<Resource::SkeletonBone>& bones = m_model->GetBones();
			Layer layer;
			layer.Mask.assign(bones.size(), 0.0f);
			for (std::size_t index = 0; index < bones.size(); ++index) {
				const int parent = bones[index].Parent;
				if (static_cast<int>(index) == root || (parent >= 0 && layer.Mask[parent] > 0.0f)) {
					layer.Mask[index] = 1.0f;
				}
			}
			layer.Weight = 0.0f;
			layer.RootBone = root;
			layer.KeepsModelOrientation = keepModelOrientation;
			ResizePose(layer.Pose);
			m_layers.push_back(std::move(layer));
			return static_cast<int>(m_layers.size()) - 1;
		}

		//----------------------------------------------------------------------------
		//! レイヤーが下のレイヤーを上書きする強さ（0〜1）を設定する。レイヤー0は常に1。
		//----------------------------------------------------------------------------
		void Animator::SetLayerWeight(int layer, float weight) noexcept
		{
			// レイヤー0は土台なので、重みを変えさせない。
			if (layer <= 0 || !IsValidLayer(layer) || !std::isfinite(weight)) {
				return;
			}
			m_layers[layer].Weight = std::clamp(weight, 0.0f, 1.0f);
		}

		//----------------------------------------------------------------------------
		//! レイヤーが下のレイヤーを上書きする強さを返す。
		//----------------------------------------------------------------------------
		float Animator::GetLayerWeight(int layer) const noexcept
		{
			return IsValidLayer(layer) ? m_layers[layer].Weight : 0.0f;
		}

		//----------------------------------------------------------------------------
		//! クリップを再生する。同じクリップを再生中なら、速さと繰り返しだけを更新して続ける（Restartを除く）。
		//! @detail 前に姿勢を作ってあり、FadeSecondsが正なら、慣性補間で切り替える。そうでなければ即座に切り替える。
		//! KeepPhaseなら、前のクリップと同じ割合の位置から始める。
		//----------------------------------------------------------------------------
		void Animator::Play(
			std::shared_ptr<Resource::AnimationClipResource> clip,
			const PlayOptions& options,
			int layerIndex)
		{
			if (!m_model || !IsValidLayer(layerIndex) || !clip || !clip->IsLoaded()) {
				return;
			}
			Layer& layer = m_layers[layerIndex];
			const float speed = std::isfinite(options.Speed) ? options.Speed : 1.0f;

			// 毎フレーム同じクリップをPlayし続ける使い方でも、頭へ戻らないようにする。
			if (layer.Clip == clip && !options.Restart) {
				layer.Speed = speed;
				layer.Loop = options.Loop;
				return;
			}

			// 切り替える直前の姿勢（画面に出ている姿勢）と、その1フレーム前の姿勢を覚え、慣性補間で新しいクリップへ移る。
			// 途中で何度切り替えても、その時に見えている姿勢と動いていた速さから始まるので、姿勢も動きの速さも飛ばない。
			const bool canBlend = layer.HasPose && std::isfinite(options.FadeSeconds) && options.FadeSeconds > 0.0f;
			if (canBlend) {
				BeginTransition(layer, layer.Pose, layer.HasPreviousPose ? layer.PreviousPose : layer.Pose,
					layer.HasPreviousPose ? layer.PreviousDeltaTime : 0.0f, options.FadeSeconds);
			}
			else {
				layer.HasPendingTransition = false;
				layer.Inertial.clear();
				layer.FadeSeconds = 0.0f;
				layer.FadeElapsed = 0.0f;
			}

			float startTime = 0.0f;
			if (options.KeepPhase && layer.Clip && layer.Clip->GetDuration() > 0.0f) {
				startTime = (layer.Time / layer.Clip->GetDuration()) * clip->GetDuration();
			}

			// クリップのトラックを、名前でこのモデルの骨へ対応させる（再生のたびに名前を引かないよう、ここで1回だけ）。
			BindTracks(layer, *clip);

			layer.Clip = std::move(clip);
			layer.Time = startTime;
			layer.Speed = speed;
			layer.Loop = options.Loop;
			layer.IsFinished = false;
		}

		//----------------------------------------------------------------------------
		//! クリップのトラックを、名前でこのモデルの骨へ対応させる。
		//! @detail 再生のたびに名前を引かないよう、クリップを切り替える時に1回だけ呼ぶ。
		//----------------------------------------------------------------------------
		void Animator::BindTracks(Layer& layer, const Resource::AnimationClipResource& clip) const
		{
			const std::vector<Resource::AnimationTrack>& tracks = clip.GetTracks();
			layer.TrackBones.resize(tracks.size());
			for (std::size_t trackIndex = 0; trackIndex < tracks.size(); ++trackIndex) {
				layer.TrackBones[trackIndex] = m_model->FindBone(tracks[trackIndex].BoneName);
			}
		}

		//----------------------------------------------------------------------------
		//! レイヤーの再生の速さを変える。
		//----------------------------------------------------------------------------
		void Animator::SetSpeed(float speed, int layer) noexcept
		{
			if (IsValidLayer(layer) && std::isfinite(speed)) {
				m_layers[layer].Speed = speed;
			}
		}

		//----------------------------------------------------------------------------
		//! 再生位置を秒で決める。
		//! @detail 別のレイヤーの再生位置に合わせる時に使う（しゃがみ歩きの脚に、歩きの腕の振りを合わせる、など）。
		//! クリップが無ければ何もしない。繰り返さないクリップを最後に合わせると、最後まで再生された扱いになる。
		//----------------------------------------------------------------------------
		void Animator::SetTime(float seconds, int layer) noexcept
		{
			if (!IsValidLayer(layer) || !m_layers[layer].Clip || !std::isfinite(seconds)) {
				return;
			}
			Layer& target = m_layers[layer];
			const float duration = target.Clip->GetDuration();
			if (duration <= 0.0f) {
				target.Time = 0.0f;
			}
			else if (target.Loop) {
				target.Time = std::fmod(seconds, duration);
				if (target.Time < 0.0f) {
					target.Time += duration;
				}
			}
			else {
				target.Time = std::clamp(seconds, 0.0f, duration);
			}
			target.IsFinished = !target.Loop && duration > 0.0f && target.Time >= duration;
		}

		//----------------------------------------------------------------------------
		//! レイヤーが再生しているクリップを返す。
		//----------------------------------------------------------------------------
		const std::shared_ptr<Resource::AnimationClipResource>& Animator::GetClip(int layer) const noexcept
		{
			static const std::shared_ptr<Resource::AnimationClipResource> noClip;
			return IsValidLayer(layer) ? m_layers[layer].Clip : noClip;
		}

		//----------------------------------------------------------------------------
		//! 再生位置の割合を返す。
		//----------------------------------------------------------------------------
		float Animator::GetNormalizedTime(int layer) const noexcept
		{
			if (!IsValidLayer(layer) || !m_layers[layer].Clip) {
				return 0.0f;
			}
			const float duration = m_layers[layer].Clip->GetDuration();
			return duration > 0.0f ? std::clamp(m_layers[layer].Time / duration, 0.0f, 1.0f) : 0.0f;
		}

		//----------------------------------------------------------------------------
		//! 繰り返さないクリップが最後まで再生されたかを返す。
		//----------------------------------------------------------------------------
		bool Animator::IsFinished(int layer) const noexcept
		{
			return IsValidLayer(layer) && m_layers[layer].IsFinished;
		}

		//----------------------------------------------------------------------------
		//! 骨の番号を名前で探す。
		//----------------------------------------------------------------------------
		int Animator::FindBone(const std::string& name) const noexcept
		{
			return m_model ? m_model->FindBone(name) : -1;
		}

		//----------------------------------------------------------------------------
		//! 直前に作った姿勢での、骨の行列を返す。
		//! @detail 手に物を持たせる・頭の高さを測る時に使う。
		//----------------------------------------------------------------------------
		const Matrix4x4& Animator::GetBoneModelMatrix(int bone) const noexcept
		{
			if (bone < 0 || static_cast<std::size_t>(bone) >= m_modelMatrices.size()) {
				return Matrix4x4::Identity;
			}
			return m_modelMatrices[bone];
		}

		//----------------------------------------------------------------------------
		//! 各レイヤーの再生位置と切り替えの経過時間を進め、姿勢を作り直してSkinnedModelRendererへ渡す。
		//! @detail 押し戻し後の状態で決めた動きを映すため、LateUpdateで行う。確かめ用の再生は、ここで終える。
		//----------------------------------------------------------------------------
		void Animator::LateUpdate(float deltaTime)
		{
			if (!m_model) {
				return;
			}
			// ゲームが進んだら、確かめ用の再生は終える（元のレイヤーの姿勢へ戻る）。
			m_isPreviewing = false;
			m_preview.Clip.reset();

			// 各レイヤーの再生時刻と、切り替えの経過時間を進める。
			for (Layer& layer : m_layers) {
				// 前のフレームの姿勢を、1フレーム前の姿勢として取っておく（切り替えた時に、動いていた速さを求める）。
				// 姿勢はこの後に作り直すので、入れ替えるだけでよい。
				layer.HasPreviousPose = layer.HasPose;
				if (layer.HasPose) {
					std::swap(layer.PreviousPose, layer.Pose);
				}
				layer.PreviousDeltaTime = deltaTime;
				if (!layer.Clip) {
					continue;
				}
				const float duration = layer.Clip->GetDuration();
				layer.Time += deltaTime * layer.Speed;
				if (duration <= 0.0f) {
					layer.Time = 0.0f;
				}
				else if (layer.Loop) {
					// 逆再生（速さが負）でも0〜長さの中へ戻す。
					layer.Time = std::fmod(layer.Time, duration);
					if (layer.Time < 0.0f) {
						layer.Time += duration;
					}
				}
				else if (layer.Time >= duration) {
					layer.Time = duration;
					layer.IsFinished = true;
				}
				else if (layer.Time < 0.0f) {
					layer.Time = 0.0f;
				}

				if (layer.FadeElapsed < layer.FadeSeconds) {
					layer.FadeElapsed += deltaTime;
				}
			}

			Evaluate();
		}

		//----------------------------------------------------------------------------
		//! レイヤーの今の再生位置で姿勢を作り、切り替えの途中なら差を足す。
		//----------------------------------------------------------------------------
		void Animator::EvaluateLayer(Layer& layer)
		{
			// バインド姿勢から始め、クリップにキーがある骨だけを上書きする。
			ResizePose(layer.Pose);
			const std::size_t trackCount = layer.TrackBones.size();
			for (std::size_t trackIndex = 0; trackIndex < trackCount; ++trackIndex) {
				const int bone = layer.TrackBones[trackIndex];
				if (bone < 0) {
					continue;
				}
				layer.Clip->Sample(
					trackIndex,
					layer.Time,
					layer.Pose.Translations[bone],
					layer.Pose.Rotations[bone],
					layer.Pose.Scales[bone]);
			}

			// 切り替えた後、初めて姿勢を作る時に、新しいクリップの姿勢と切り替える直前の姿勢の差を求める。
			if (layer.HasPendingTransition) {
				layer.HasPendingTransition = false;
				ComputeInertialOffsets(layer);
				// 覚えておいた姿勢は、差を求めたら要らない。
				layer.TransitionFrom = {};
				layer.TransitionFromPrevious = {};
			}
			// 切り替えの途中なら、新しいクリップの姿勢に、縮めている途中の差を足す。
			if (layer.FadeSeconds > 0.0f && layer.FadeElapsed < layer.FadeSeconds) {
				ApplyInertialOffsets(layer);
			}
			layer.HasPose = true;
		}

		//----------------------------------------------------------------------------
		//! 時間を進めずに、今の状態で姿勢を作り直してSkinnedModelRendererへ渡す。
		//! @detail Playの直後、次のLateUpdateを待たずに姿勢を反映したい時に呼ぶ。
		//! ReachWithLimb・RotateBoneAroundUp・RotateBoneAroundAxisで直した骨の行列は、ここで消える。
		//----------------------------------------------------------------------------
		void Animator::Evaluate()
		{
			if (!m_model || !m_renderer || m_layers.empty()) {
				return;
			}
			const std::vector<Resource::SkeletonBone>& bones = m_model->GetBones();
			const std::size_t boneCount = bones.size();

			// レイヤー0（全身）の姿勢を土台にし、上のレイヤーを、効く骨にだけ重みで重ねる。
			// 確かめ用の再生中は、元のレイヤーを飛ばして、確かめ用のクリップだけで全身の姿勢を作る。
			const bool isPreviewing = m_isPreviewing && m_preview.Clip;
			if (isPreviewing) {
				EvaluateLayer(m_preview);
				m_finalPose = m_preview.Pose;
			}
			else {
				ResizePose(m_finalPose);
			}
			for (std::size_t layerIndex = 0; !isPreviewing && layerIndex < m_layers.size(); ++layerIndex) {
				Layer& layer = m_layers[layerIndex];
				if (!layer.Clip) {
					continue;
				}
				// 重みが0のレイヤーは最終姿勢に効かないので、姿勢を作らない（使っていない間の構え・腕の上書きなどの計算を省く）。
				// 作らなかった姿勢は古くなるので、持っていない扱いにする（この間にPlayで切り替えても、古い姿勢から混ぜない）。
				if (layerIndex > 0 && layer.Weight <= 0.0f) {
					layer.HasPose = false;
					layer.HasPendingTransition = false;
					layer.Inertial.clear();
					continue;
				}
				EvaluateLayer(layer);
				if (layerIndex == 0) {
					m_finalPose = layer.Pose;
					continue;
				}
				for (std::size_t bone = 0; bone < boneCount; ++bone) {
					const float weight = layer.Weight * layer.Mask[bone];
					if (weight <= 0.0f) {
						continue;
					}
					m_finalPose.Translations[bone] =
						Vector3::Lerp(m_finalPose.Translations[bone], layer.Pose.Translations[bone], weight);
					// 上書きし始める骨は、指定があれば、モデルの座標での向きをクリップどおりにする
					// （下のレイヤーで親＝腰が傾いていても、上半身が一緒に傾かない）。親は必ず前にあるので、親の最終姿勢はもう決まっている。
					const Quaternion layerRotation =
						layer.KeepsModelOrientation && static_cast<int>(bone) == layer.RootBone
						? MakeRotationKeepingModelOrientation(layer, static_cast<int>(bone))
						: layer.Pose.Rotations[bone];
					m_finalPose.Rotations[bone] =
						Quaternion::Slerp(m_finalPose.Rotations[bone], layerRotation, weight);
					m_finalPose.Scales[bone] =
						Vector3::Lerp(m_finalPose.Scales[bone], layer.Pose.Scales[bone], weight);
				}
			}

			// 親から見た姿勢を、根から順に掛けてモデルの座標の行列にする（親は必ず前にあるので、1回の走査で済む）。
			// 行ベクトルの流儀なので「自分 × 親」の順。スキン行列は、頂点を骨の座標へ移すOffsetを先に掛ける。
			for (std::size_t bone = 0; bone < boneCount; ++bone) {
				const Matrix4x4 local =
					Matrix4x4::CreateScale(m_finalPose.Scales[bone]) *
					Matrix4x4::CreateFromQuaternion(m_finalPose.Rotations[bone]) *
					Matrix4x4::CreateTranslation(m_finalPose.Translations[bone]);
				const int parent = bones[bone].Parent;
				m_modelMatrices[bone] = parent >= 0 ? local * m_modelMatrices[parent] : local;
				m_skinMatrices[bone] = bones[bone].Offset * m_modelMatrices[bone];
			}
			m_renderer->SetSkinMatrices(m_skinMatrices);
		}

		// -----------------------------------------------------------------------------
		// 2ボーンIK（腕や脚を、目標へ届かせる）
		// -----------------------------------------------------------------------------
		namespace {
			//----------------------------------------------------------------------------
			//! 向きfromを向きtoへ回す、一番小さい回転を返す。
			//! @param [in] from 回す前の向き（長さ1）
			//! @param [in] to   回した後の向き（長さ1）
			//! @return 回転の行列（行ベクトルの流儀：from × 行列 = to）
			//----------------------------------------------------------------------------
			Matrix4x4 MakeRotationBetween(const Vector3& from, const Vector3& to)
			{
				const float cosAngle = std::clamp(from.Dot(to), -1.0f, 1.0f);
				Vector3 axis = from.Cross(to);
				if (axis.LengthSquared() <= 1.0e-10f) {
					// 同じ向き（回さない）か、真逆（どの軸で回しても同じなので、fromと直交する軸を1つ選ぶ）。
					if (cosAngle > 0.0f) {
						return Matrix4x4::Identity;
					}
					axis = from.Cross(std::abs(from.y) < 0.9f ? Vector3::UnitY : Vector3::UnitX);
				}
				axis.Normalize();
				const float angle = std::acos(cosAngle);
				// 回す向き（右ねじ・左ねじ）は、行列の作り方の決まりに左右されるので、実際に回して、toへ近づく方を選ぶ。
				const Matrix4x4 rotation = Matrix4x4::CreateFromAxisAngle(axis, angle);
				const Matrix4x4 reversed = Matrix4x4::CreateFromAxisAngle(axis, -angle);
				return Vector3::TransformNormal(from, rotation).Dot(to) >= Vector3::TransformNormal(from, reversed).Dot(to)
					? rotation : reversed;
			}
		} // namespace

		//----------------------------------------------------------------------------
		//! rootBoneと、その先の全部の骨（子・孫…）を、モデルの座標の点pivotを中心にrotationだけ回す。
		//! @detail 骨の行列とスキン行列を直すだけで、SkinnedModelRendererへは渡さない（呼ぶ側が渡す）。
		//----------------------------------------------------------------------------
		void Animator::RotateSubtree(int rootBone, const Vector3& pivot, const Matrix4x4& rotation)
		{
			const std::vector<Resource::SkeletonBone>& bones = m_model->GetBones();
			// 点pivotを中心に回す：pivotを原点へ移す → 回す → 元へ戻す。
			const Matrix4x4 around = Matrix4x4::CreateTranslation(-pivot) * rotation * Matrix4x4::CreateTranslation(pivot);
			// 親は必ず前にあるので、rootBoneから後ろを1回なぞれば、先の骨を全部たどれる。
			std::vector<char> isInSubtree(bones.size(), 0);
			isInSubtree[static_cast<std::size_t>(rootBone)] = 1;
			for (std::size_t bone = static_cast<std::size_t>(rootBone); bone < bones.size(); ++bone) {
				const int parent = bones[bone].Parent;
				if (parent >= 0 && isInSubtree[static_cast<std::size_t>(parent)]) {
					isInSubtree[bone] = 1;
				}
				if (isInSubtree[bone]) {
					m_modelMatrices[bone] = m_modelMatrices[bone] * around;
					m_skinMatrices[bone] = bones[bone].Offset * m_modelMatrices[bone];
				}
			}
		}

		//----------------------------------------------------------------------------
		//! 腕や脚（つながった2本の骨）を曲げて、その先の骨（手や足）の原点を、モデルの座標のtargetへ届かせる（2ボーンIK）。
		//! @detail upperBone → middleBone → endBone は、親子で直接つながっている事（上腕 → 前腕 → 手）。そうでなければ何もしない。
		//! 肘（middleBone）の曲げる向きは、今の姿勢の曲がり方を保つ。届かない距離なら、伸ばし切った所で止まる。
		//! 先の骨（手）の向きは、モデルの座標で見て変えない（腕を回しても、手の向きはモーションのまま）。
		//!
		//! 直前に作った姿勢（LateUpdate・Evaluateの結果の、骨の行列）を直接直して、SkinnedModelRendererへ渡し直す。
		//! クリップの姿勢そのものは変えないので、次に姿勢を作り直すと消える。効かせたい間は、姿勢を作った後に毎回呼ぶ。
		//! 手に持った物へ、もう片方の手を添える時に使う（物の位置は、利き手の骨の行列から決まるので、姿勢を作った後でないと分からない）。
		//----------------------------------------------------------------------------
		void Animator::ReachWithLimb(int upperBone, int middleBone, int endBone, const Vector3& target, float weight)
		{
			if (!m_model || !m_renderer || !(weight > 0.0f)) {
				return;
			}
			const std::vector<Resource::SkeletonBone>& bones = m_model->GetBones();
			const int boneCount = static_cast<int>(bones.size());
			if (upperBone < 0 || middleBone < 0 || endBone < 0 || upperBone >= boneCount || middleBone >= boneCount || endBone >= boneCount ||
				bones[static_cast<std::size_t>(endBone)].Parent != middleBone || bones[static_cast<std::size_t>(middleBone)].Parent != upperBone ||
				m_modelMatrices.size() != bones.size()) {
				return;
			}
			constexpr float Epsilon = 1.0e-4f;
			const Vector3 shoulder = m_modelMatrices[static_cast<std::size_t>(upperBone)].Translation();
			const Vector3 elbow = m_modelMatrices[static_cast<std::size_t>(middleBone)].Translation();
			const Vector3 hand = m_modelMatrices[static_cast<std::size_t>(endBone)].Translation();
			const float upperLength = Vector3::Distance(shoulder, elbow);
			const float lowerLength = Vector3::Distance(elbow, hand);
			if (upperLength <= Epsilon || lowerLength <= Epsilon) {
				return;
			}
			// 届かせる先。重みが1未満なら、今の手の位置との間。
			const Vector3 goal = Vector3::Lerp(hand, target, (std::min)(weight, 1.0f));
			// 肩から先までの距離は、腕を伸ばし切った長さと、畳み切った長さの間に収める（伸ばし切ると肘の向きが決まらないので、少し手前まで）。
			const float reach = std::clamp(Vector3::Distance(shoulder, goal),
				std::abs(upperLength - lowerLength) + Epsilon, (upperLength + lowerLength) * 0.999f);

			// 手順1：肘の角度を変えて、肩から手までの距離をreachにする（三角形の3辺から、肘の内側の角度が決まる）。
			Vector3 toShoulder = shoulder - elbow;
			Vector3 toHand = hand - elbow;
			toShoulder.Normalize();
			toHand.Normalize();
			const float wantedCos = std::clamp(
				(upperLength * upperLength + lowerLength * lowerLength - reach * reach) / (2.0f * upperLength * lowerLength), -1.0f, 1.0f);
			const float currentAngle = std::acos(std::clamp(toShoulder.Dot(toHand), -1.0f, 1.0f));
			const float wantedAngle = std::acos(wantedCos);
			// 曲げる軸は、今の「肩・肘・手」が作る面に垂直な向き（＝今の肘の曲がり方を保つ）。腕がまっすぐで決まらない時は、上向きとの外積で代える。
			Vector3 bendAxis = toShoulder.Cross(toHand);
			if (bendAxis.LengthSquared() <= 1.0e-8f) {
				bendAxis = toShoulder.Cross(std::abs(toShoulder.y) < 0.9f ? Vector3::UnitY : Vector3::UnitX);
			}
			bendAxis.Normalize();
			Matrix4x4 total = Matrix4x4::Identity;
			if (std::abs(wantedAngle - currentAngle) > Epsilon) {
				// 回す向きは実際に回して、肩から手までの距離がreachへ近い方を選ぶ。
				const Matrix4x4 bend = Matrix4x4::CreateFromAxisAngle(bendAxis, wantedAngle - currentAngle);
				const Matrix4x4 reversed = Matrix4x4::CreateFromAxisAngle(bendAxis, currentAngle - wantedAngle);
				const float bendError = std::abs(Vector3::Distance(shoulder, elbow + Vector3::TransformNormal(hand - elbow, bend)) - reach);
				const float reversedError = std::abs(Vector3::Distance(shoulder, elbow + Vector3::TransformNormal(hand - elbow, reversed)) - reach);
				const Matrix4x4& chosen = bendError <= reversedError ? bend : reversed;
				RotateSubtree(middleBone, elbow, chosen);
				total = chosen;
			}

			// 手順2：腕全体を肩で回して、手を届かせる先の方向へ向ける。
			Vector3 fromDirection = m_modelMatrices[static_cast<std::size_t>(endBone)].Translation() - shoulder;
			Vector3 toDirection = goal - shoulder;
			if (fromDirection.LengthSquared() > Epsilon * Epsilon && toDirection.LengthSquared() > Epsilon * Epsilon) {
				fromDirection.Normalize();
				toDirection.Normalize();
				const Matrix4x4 swing = MakeRotationBetween(fromDirection, toDirection);
				RotateSubtree(upperBone, shoulder, swing);
				total = total * swing;
			}

			// 手順3：腕を回した分だけ手も回ってしまうので、手（と指）の向きを元へ戻す。回転の逆は転置。
			RotateSubtree(endBone, m_modelMatrices[static_cast<std::size_t>(endBone)].Translation(), total.Transpose());

			m_renderer->SetSkinMatrices(m_skinMatrices);
		}

		//----------------------------------------------------------------------------
		//! boneと、その先の全部の骨を、boneの位置を通るモデルの上向き（+Y）の軸まわりにradiansだけ回す（ねじる）。
		//! @detail 向きはTransformのヨーと同じ（モデルの前が-Zでも、ワールドで+Zから+Xへ回すと正）。
		//! ReachWithLimbと同じく、直前に作った姿勢（骨の行列）を直接直してSkinnedModelRendererへ渡し直すので、次に姿勢を作り直すと消える。
		//! 効かせたい間は、姿勢を作った後に毎回呼ぶ。脚はそのままに、上半身・首・頭だけを横へ向ける時に使う。
		//----------------------------------------------------------------------------
		void Animator::RotateBoneAroundUp(int bone, float radians)
		{
			// 行ベクトルの流儀なので、+Y軸まわりの回転は+Zを+Xの側へ回す（Transformのヨーと同じ向き）。
			// モデルの前は-Zだが、ModelOffsetのY軸まわりの半回転と、Y軸まわりの回転は入れ替えても同じなので、ワールドでも同じ向きに回る。
			RotateBoneAroundAxis(bone, Vector3::UnitY, radians);
		}

		//----------------------------------------------------------------------------
		//! boneと、その先の全部の骨を、boneの位置を通るaxisの軸まわりにradiansだけ回す。
		//! @detail RotateBoneAroundUpと同じく、直前に作った姿勢を直接直すので、効かせたい間は、姿勢を作った後に毎回呼ぶ。
		//! 上半身を前後へ曲げる（狙う上下に合わせる）時などに使う。axisは長さ1にそろえてから使う。
		//! 角度が0・有限でない時、axisの長さがほぼ0の時、骨の番号が範囲外の時は何もしない。
		//----------------------------------------------------------------------------
		void Animator::RotateBoneAroundAxis(int bone, const Vector3& axis, float radians)
		{
			if (!m_model || !m_renderer || !std::isfinite(radians) || radians == 0.0f ||
				!std::isfinite(axis.x) || !std::isfinite(axis.y) || !std::isfinite(axis.z) || axis.LengthSquared() <= 1.0e-8f) {
				return;
			}
			const std::size_t boneCount = m_model->GetBones().size();
			if (bone < 0 || static_cast<std::size_t>(bone) >= boneCount || m_modelMatrices.size() != boneCount) {
				return;
			}
			Vector3 unitAxis = axis;
			unitAxis.Normalize();
			RotateSubtree(bone, m_modelMatrices[static_cast<std::size_t>(bone)].Translation(), Matrix4x4::CreateFromAxisAngle(unitAxis, radians));
			m_renderer->SetSkinMatrices(m_skinMatrices);
		}

		//----------------------------------------------------------------------------
		//! レイヤーの姿勢でのboneの「モデルの座標での向き」を、今の最終姿勢（boneより根の側）の上で再現する、親から見た回転を返す。
		//! @detail boneより根の側の最終姿勢は、もう決まっている事（Evaluateは親から順に重ねる）。
		//----------------------------------------------------------------------------
		Quaternion Animator::MakeRotationKeepingModelOrientation(const Layer& layer, int bone) const
		{
			// 行ベクトルの流儀なので、モデルの座標での向き = 自分 × 親 × 親の親 …（回転だけを見る）。
			const std::vector<Resource::SkeletonBone>& bones = m_model->GetBones();
			Matrix4x4 layerModel = Matrix4x4::CreateFromQuaternion(layer.Pose.Rotations[bone]);
			Matrix4x4 parentModel = Matrix4x4::Identity;
			for (int ancestor = bones[bone].Parent; ancestor >= 0; ancestor = bones[ancestor].Parent) {
				layerModel = layerModel * Matrix4x4::CreateFromQuaternion(layer.Pose.Rotations[ancestor]);
				parentModel = parentModel * Matrix4x4::CreateFromQuaternion(m_finalPose.Rotations[ancestor]);
			}
			// 自分 × 親（最終姿勢）= レイヤーでのモデルの向き、となる自分を求める。回転行列の逆は転置。
			Quaternion rotation = Quaternion::CreateFromRotationMatrix(layerModel * parentModel.Transpose());
			rotation.Normalize();
			return rotation;
		}

		// -----------------------------------------------------------------------------
		// 確かめ用の再生（シーンエディタ）
		// -----------------------------------------------------------------------------

		//----------------------------------------------------------------------------
		//! 確かめ用の再生を始める時に移る秒数を設定する。
		//----------------------------------------------------------------------------
		void Animator::SetPreviewFadeSeconds(float seconds) noexcept
		{
			if (std::isfinite(seconds)) {
				m_previewFadeSeconds = (std::max)(seconds, 0.0f);
			}
		}

		//----------------------------------------------------------------------------
		//! 確かめ用の再生を始める。このクリップだけで全身の姿勢を作る。
		//! @detail 元のレイヤー（再生位置・重み）には触らない。終えると元のレイヤーの姿勢へ戻る。
		//! ゲームが進むと（LateUpdateが呼ばれると）自動で終わる。
		//! 始めた時は、今見えている姿勢から、SetPreviewFadeSecondsの秒数の慣性補間で移る（止まっていたとみなす）。
		//----------------------------------------------------------------------------
		void Animator::BeginPreview(std::shared_ptr<Resource::AnimationClipResource> clip)
		{
			if (!m_model || !m_renderer || !clip || !clip->IsLoaded()) {
				return;
			}
			// 今見えている姿勢（元のレイヤーの姿勢か、前に確かめていたクリップの姿勢）から、止まっていたとみなして慣性補間で移る。
			if (m_previewFadeSeconds > 0.0f) {
				BeginTransition(m_preview, m_finalPose, m_finalPose, 0.0f, m_previewFadeSeconds);
			}
			else {
				m_preview.HasPendingTransition = false;
				m_preview.Inertial.clear();
				m_preview.FadeSeconds = 0.0f;
				m_preview.FadeElapsed = 0.0f;
			}
			ResizePose(m_preview.Pose);
			BindTracks(m_preview, *clip);
			m_preview.Clip = std::move(clip);
			m_preview.Time = 0.0f;
			m_preview.IsFinished = false;
			m_isPreviewing = true;
			Evaluate();
		}

		//----------------------------------------------------------------------------
		//! 確かめ用の再生を終え、元のレイヤーの姿勢へ戻す。
		//----------------------------------------------------------------------------
		void Animator::EndPreview()
		{
			if (!m_isPreviewing) {
				return;
			}
			m_isPreviewing = false;
			m_preview.Clip.reset();
			Evaluate();
		}

		//----------------------------------------------------------------------------
		//! 確かめ用の再生位置を秒で決める（移っている途中なら、移り終えた姿勢にする）。
		//----------------------------------------------------------------------------
		void Animator::SetPreviewTime(float seconds)
		{
			if (!m_isPreviewing || !m_preview.Clip || !std::isfinite(seconds)) {
				return;
			}
			m_preview.Time = std::clamp(seconds, 0.0f, (std::max)(m_preview.Clip->GetDuration(), 0.0f));
			m_preview.FadeElapsed = m_preview.FadeSeconds;
			m_preview.IsFinished = false;
			Evaluate();
		}

		//----------------------------------------------------------------------------
		//! 確かめ用の再生をdeltaTime秒だけ進める。
		//! @detail 負の秒数なら戻す。移っている途中の慣性補間は、秒数の絶対値だけ進める。
		//----------------------------------------------------------------------------
		void Animator::AdvancePreview(float deltaTime, bool loop)
		{
			if (!m_isPreviewing || !m_preview.Clip || !std::isfinite(deltaTime)) {
				return;
			}
			const float duration = m_preview.Clip->GetDuration();
			m_preview.Time += deltaTime;
			if (duration <= 0.0f) {
				m_preview.Time = 0.0f;
			}
			else if (loop) {
				m_preview.Time = std::fmod(m_preview.Time, duration);
				if (m_preview.Time < 0.0f) {
					m_preview.Time += duration;
				}
			}
			else {
				m_preview.Time = std::clamp(m_preview.Time, 0.0f, duration);
				m_preview.IsFinished = m_preview.Time >= duration;
			}
			if (m_preview.FadeElapsed < m_preview.FadeSeconds) {
				m_preview.FadeElapsed += std::abs(deltaTime);
			}
			Evaluate();
		}
	} // namespace Component
} // namespace Engine
