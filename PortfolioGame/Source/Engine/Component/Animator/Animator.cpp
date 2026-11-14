#include "Animator.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "../SkinnedModelRenderer/SkinnedModelRenderer.h"
#include "../../GameObject/GameObject.h"
#include "../../Resource/Animation/AnimationClipResource.h"
#include "../../Resource/Model/SkinnedModelResource.h"
#include "../../Utility/Debug.h"
#include "../../Utility/Easing.h"

namespace Engine {
	namespace Component {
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
			ResizePose(base.FadeFrom);
			m_layers.push_back(std::move(base));

			SetupMirror();
		}

		namespace {
			// 骨の名前の「Left」と「Right」を入れ替える（左右を入れ替えて当てる骨を探す）。
			std::string SwapLeftRight(const std::string& name)
			{
				std::string result;
				result.reserve(name.size());
				for (std::size_t index = 0; index < name.size();) {
					if (name.compare(index, 4, "Left") == 0) {
						result += "Right";
						index += 4;
					}
					else if (name.compare(index, 5, "Right") == 0) {
						result += "Left";
						index += 5;
					}
					else {
						result += name[index++];
					}
				}
				return result;
			}

			// モデルの座標の左右（X）を反転する行列。回転行列Rを Sx × R × Sx にすると、左右を映した回転になる（右手系・左手系は変わらない）。
			const Matrix4x4 MirrorX = Matrix4x4::CreateScale(-1.0f, 1.0f, 1.0f);
		}

		void Animator::SetupMirror()
		{
			// 骨ごとに、名前のLeftとRightを入れ替えた反対側の骨と、左右を映した時の向きの直し（バインド姿勢から求める）を用意する。
			// 直しは「この骨のバインド姿勢のモデルの向き ＝ 直し × 反対側の骨のバインド姿勢を左右に映した向き」となる回転（骨の向きの付け方は左右で違うことがあるため）。
			const std::vector<Resource::SkeletonBone>& bones = m_model->GetBones();
			const std::size_t boneCount = bones.size();
			std::vector<Matrix4x4> bindModel(boneCount, Matrix4x4::Identity);
			for (std::size_t bone = 0; bone < boneCount; ++bone) {
				const Matrix4x4 local = Matrix4x4::CreateFromQuaternion(bones[bone].BindRotation);
				const int parent = bones[bone].Parent;
				bindModel[bone] = parent >= 0 ? local * bindModel[static_cast<std::size_t>(parent)] : local;
			}
			m_mirrorBones.assign(boneCount, -1);
			m_mirrorCorrections.assign(boneCount, Matrix4x4::Identity);
			for (std::size_t bone = 0; bone < boneCount; ++bone) {
				const std::string& name = bones[bone].Name;
				if (name.find("Left") == std::string::npos && name.find("Right") == std::string::npos) {
					continue;
				}
				const int other = m_model->FindBone(SwapLeftRight(name));
				if (other < 0) {
					continue;
				}
				m_mirrorBones[bone] = other;
				m_mirrorCorrections[bone] = bindModel[bone] * (MirrorX * bindModel[static_cast<std::size_t>(other)] * MirrorX).Transpose();
			}
		}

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

		int Animator::AddLayer(const std::string& maskRootBone, bool keepModelOrientation, bool mirror)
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
			layer.Mirror = mirror;
			ResizePose(layer.Pose);
			ResizePose(layer.FadeFrom);
			m_layers.push_back(std::move(layer));
			return static_cast<int>(m_layers.size()) - 1;
		}

		void Animator::SetLayerWeight(int layer, float weight) noexcept
		{
			// レイヤー0は土台なので、重みを変えさせない。
			if (layer <= 0 || !IsValidLayer(layer) || !std::isfinite(weight)) {
				return;
			}
			m_layers[layer].Weight = std::clamp(weight, 0.0f, 1.0f);
		}

		float Animator::GetLayerWeight(int layer) const noexcept
		{
			return IsValidLayer(layer) ? m_layers[layer].Weight : 0.0f;
		}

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

			// 切り替える直前の姿勢を覚え、そこから新しいクリップへ混ぜる。
			// 途中で何度切り替えても、その時に見えている姿勢から始まるので、姿勢が飛ばない。
			const bool canFade = layer.HasPose && options.FadeSeconds > 0.0f;
			if (canFade) {
				layer.FadeFrom = layer.Pose;
				layer.FadeSeconds = options.FadeSeconds;
				layer.FadeElapsed = 0.0f;
			}
			else {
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

		void Animator::BindTracks(Layer& layer, const Resource::AnimationClipResource& clip) const
		{
			const std::vector<Resource::AnimationTrack>& tracks = clip.GetTracks();
			layer.TrackBones.resize(tracks.size());
			for (std::size_t trackIndex = 0; trackIndex < tracks.size(); ++trackIndex) {
				layer.TrackBones[trackIndex] = m_model->FindBone(tracks[trackIndex].BoneName);
			}
		}

		void Animator::SetSpeed(float speed, int layer) noexcept
		{
			if (IsValidLayer(layer) && std::isfinite(speed)) {
				m_layers[layer].Speed = speed;
			}
		}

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

		const std::shared_ptr<Resource::AnimationClipResource>& Animator::GetClip(int layer) const noexcept
		{
			static const std::shared_ptr<Resource::AnimationClipResource> noClip;
			return IsValidLayer(layer) ? m_layers[layer].Clip : noClip;
		}

		float Animator::GetNormalizedTime(int layer) const noexcept
		{
			if (!IsValidLayer(layer) || !m_layers[layer].Clip) {
				return 0.0f;
			}
			const float duration = m_layers[layer].Clip->GetDuration();
			return duration > 0.0f ? std::clamp(m_layers[layer].Time / duration, 0.0f, 1.0f) : 0.0f;
		}

		bool Animator::IsFinished(int layer) const noexcept
		{
			return IsValidLayer(layer) && m_layers[layer].IsFinished;
		}

		int Animator::FindBone(const std::string& name) const noexcept
		{
			return m_model ? m_model->FindBone(name) : -1;
		}

		const Matrix4x4& Animator::GetBoneModelMatrix(int bone) const noexcept
		{
			if (bone < 0 || static_cast<std::size_t>(bone) >= m_modelMatrices.size()) {
				return Matrix4x4::Identity;
			}
			return m_modelMatrices[bone];
		}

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

			// 切り替えの途中なら、切り替える直前の姿勢から今のクリップの姿勢へ寄せる。
			if (layer.FadeSeconds > 0.0f && layer.FadeElapsed < layer.FadeSeconds) {
				const float ratio = Easing::SmoothStep(layer.FadeElapsed / layer.FadeSeconds);
				const std::size_t boneCount = layer.Pose.Rotations.size();
				for (std::size_t bone = 0; bone < boneCount; ++bone) {
					layer.Pose.Translations[bone] =
						Vector3::Lerp(layer.FadeFrom.Translations[bone], layer.Pose.Translations[bone], ratio);
					layer.Pose.Rotations[bone] =
						Quaternion::Slerp(layer.FadeFrom.Rotations[bone], layer.Pose.Rotations[bone], ratio);
					layer.Pose.Scales[bone] =
						Vector3::Lerp(layer.FadeFrom.Scales[bone], layer.Pose.Scales[bone], ratio);
				}
			}
			layer.HasPose = true;
		}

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
					continue;
				}
				EvaluateLayer(layer);
				if (layerIndex == 0) {
					m_finalPose = layer.Pose;
					continue;
				}
				if (layer.Mirror) {
					ApplyMirrorLayer(layer);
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

		void Animator::ApplyMirrorLayer(const Layer& layer)
		{
			// 左右を映すレイヤー：クリップの姿勢（そのまま取り出した物）で、反対側の骨のモデルの座標での向きを求め、
			// 体の左右（モデルのX）で映して、この骨のモデルの座標での向きにする。骨盤から見た向きではなく、モデルの座標で映すので、
			// 骨盤が傾く動き（片膝を引き寄せる這う動きなど）でも、反対側の脚が床の上なら、映した脚も床の上に来る。
			// 骨の長さ（位置）は、今の最終姿勢のまま変えない。
			const std::vector<Resource::SkeletonBone>& bones = m_model->GetBones();
			const std::size_t boneCount = bones.size();
			std::vector<Matrix4x4> layerModel(boneCount, Matrix4x4::Identity);
			std::vector<Matrix4x4> finalModel(boneCount, Matrix4x4::Identity);
			for (std::size_t bone = 0; bone < boneCount; ++bone) {
				const int parent = bones[bone].Parent;
				const Matrix4x4 layerLocal = Matrix4x4::CreateFromQuaternion(layer.Pose.Rotations[bone]);
				const Matrix4x4 finalLocal = Matrix4x4::CreateFromQuaternion(m_finalPose.Rotations[bone]);
				layerModel[bone] = parent >= 0 ? layerLocal * layerModel[static_cast<std::size_t>(parent)] : layerLocal;
				finalModel[bone] = parent >= 0 ? finalLocal * finalModel[static_cast<std::size_t>(parent)] : finalLocal;
			}
			for (std::size_t bone = 0; bone < boneCount; ++bone) {
				const float weight = layer.Weight * layer.Mask[bone];
				const int other = m_mirrorBones.empty() ? -1 : m_mirrorBones[bone];
				const int parent = bones[bone].Parent;
				if (weight > 0.0f && other >= 0 && parent >= 0) {
					// この骨のモデルの座標での向き ＝ 直し × 反対側の骨の向きを左右に映した物。親（最終姿勢）から見た回転へ直す。
					const Matrix4x4 wanted = m_mirrorCorrections[bone] * (MirrorX * layerModel[static_cast<std::size_t>(other)] * MirrorX);
					Quaternion local = Quaternion::CreateFromRotationMatrix(wanted * finalModel[static_cast<std::size_t>(parent)].Transpose());
					local.Normalize();
					m_finalPose.Rotations[bone] = Quaternion::Slerp(m_finalPose.Rotations[bone], local, weight);
				}
				// 子が、直した後の親の向きを使えるよう、最終姿勢のモデルの向きを作り直す。
				const Matrix4x4 finalLocal = Matrix4x4::CreateFromQuaternion(m_finalPose.Rotations[bone]);
				finalModel[bone] = parent >= 0 ? finalLocal * finalModel[static_cast<std::size_t>(parent)] : finalLocal;
			}
		}

		// -----------------------------------------------------------------------------
		// 2ボーンIK（腕や脚を、目標へ届かせる）
		// -----------------------------------------------------------------------------
		namespace {
			// 向きfromを向きtoへ回す、一番小さい回転（行ベクトルの流儀：from × 行列 = to）。どちらも長さ1であること。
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

		void Animator::TurnBone(int bone, const Vector3& from, const Vector3& to, float weight)
		{
			if (!m_model || !m_renderer || !(weight > 0.0f) || bone < 0 ||
				static_cast<std::size_t>(bone) >= m_modelMatrices.size() ||
				from.LengthSquared() <= 1.0e-8f || to.LengthSquared() <= 1.0e-8f) {
				return;
			}
			Vector3 fromDirection = from;
			Vector3 toDirection = Vector3::Lerp(from, to, (std::min)(weight, 1.0f));
			if (toDirection.LengthSquared() <= 1.0e-8f) {
				return;
			}
			fromDirection.Normalize();
			toDirection.Normalize();
			RotateSubtree(bone, m_modelMatrices[static_cast<std::size_t>(bone)].Translation(), MakeRotationBetween(fromDirection, toDirection));
			m_renderer->SetSkinMatrices(m_skinMatrices);
		}

		void Animator::SetBoneModelRotation(int bone, const Quaternion& rotation, float weight)
		{
			if (!m_model || !m_renderer || !(weight > 0.0f) || bone < 0 ||
				static_cast<std::size_t>(bone) >= m_modelMatrices.size()) {
				return;
			}
			// 今の骨の、モデルの座標での向き（拡大率を除く）。
			Matrix4x4 current = m_modelMatrices[static_cast<std::size_t>(bone)];
			Vector3 scale;
			Quaternion currentRotation;
			Vector3 position;
			if (!current.Decompose(scale, currentRotation, position)) {
				return;
			}
			currentRotation.Normalize();
			Quaternion goal = Quaternion::Slerp(currentRotation, rotation, (std::min)(weight, 1.0f));
			goal.Normalize();
			// 今の向き × 回す量 = 目標の向き（行ベクトルの流儀）。回転行列の逆は転置。
			const Matrix4x4 turn = Matrix4x4::CreateFromQuaternion(currentRotation).Transpose() * Matrix4x4::CreateFromQuaternion(goal);
			RotateSubtree(bone, position, turn);
			m_renderer->SetSkinMatrices(m_skinMatrices);
		}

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
		void Animator::SetPreviewFadeSeconds(float seconds) noexcept
		{
			if (std::isfinite(seconds)) {
				m_previewFadeSeconds = (std::max)(seconds, 0.0f);
			}
		}

		void Animator::BeginPreview(std::shared_ptr<Resource::AnimationClipResource> clip)
		{
			if (!m_model || !m_renderer || !clip || !clip->IsLoaded()) {
				return;
			}
			// 今見えている姿勢（元のレイヤーの姿勢か、前に確かめていたクリップの姿勢）から混ぜて始める。
			m_preview.FadeFrom = m_finalPose;
			m_preview.FadeSeconds = m_previewFadeSeconds;
			m_preview.FadeElapsed = 0.0f;
			ResizePose(m_preview.Pose);
			BindTracks(m_preview, *clip);
			m_preview.Clip = std::move(clip);
			m_preview.Time = 0.0f;
			m_preview.IsFinished = false;
			m_isPreviewing = true;
			Evaluate();
		}

		void Animator::EndPreview()
		{
			if (!m_isPreviewing) {
				return;
			}
			m_isPreviewing = false;
			m_preview.Clip.reset();
			Evaluate();
		}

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
