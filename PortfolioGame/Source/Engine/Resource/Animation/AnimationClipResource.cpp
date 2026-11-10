#include "AnimationClipResource.h"

#include <algorithm>

#include <assimp/Importer.hpp>
#include <assimp/anim.h>
#include <assimp/config.h>
#include <assimp/postprocess.h>
#include <assimp/scene.h>

#include "../Model/AssimpConvert.h"

namespace Engine {
	namespace Resource {
		namespace {
			// ファイルに1秒あたりの刻み数が入っていない時の値（Assimpは0を返す）。
			constexpr double DefaultTicksPerSecond = 30.0;
			// 最初と最後のキーで、水平にこれより動いていれば「進んでいく動き」とみなす（モデルの単位）。
			// その場の動き（待機の体の揺れなど）は、最初と最後が同じ位置に戻るので当たらない。
			constexpr float RootTravelThreshold = 5.0f;

			// times（昇順）の中で、timeを挟む2つのキーの番号と、その間の割合（0〜1）を求める。
			// 範囲の外は端のキーに丸める。timesは空でないこと。
			void FindKeys(
				const std::vector<float>& times,
				float time,
				std::size_t& first,
				std::size_t& second,
				float& ratio) noexcept
			{
				if (times.size() == 1 || time <= times.front()) {
					first = second = 0;
					ratio = 0.0f;
					return;
				}
				if (time >= times.back()) {
					first = second = times.size() - 1;
					ratio = 0.0f;
					return;
				}
				// timeより後にある最初のキーを二分探索で見つける。
				const auto upper = std::upper_bound(times.begin(), times.end(), time);
				second = static_cast<std::size_t>(upper - times.begin());
				first = second - 1;
				const float span = times[second] - times[first];
				ratio = span > 0.0f ? (time - times[first]) / span : 0.0f;
			}
		}

		bool AnimationClipResource::Load(const std::filesystem::path& filePath)
		{
			Unload();
			m_filePath = filePath;

			const std::filesystem::path resolvedPath = AssimpConvert::ResolveAssetPath(filePath);
			if (resolvedPath.empty()) {
				m_lastError = "アニメーションのファイルが見つかりません: " + filePath.string();
				return false;
			}
			m_filePath = resolvedPath;

			Assimp::Importer importer;
			// スキンモデルの読み込みと同じ設定にして、骨の名前と座標系を一致させる。
			importer.SetPropertyBool(AI_CONFIG_IMPORT_FBX_PRESERVE_PIVOTS, false);
			const aiScene* scene = importer.ReadFile(m_filePath.string(), aiProcess_ConvertToLeftHanded);
			if (!scene || scene->mNumAnimations == 0 || !scene->mAnimations[0]) {
				m_lastError = "アニメーションを読み込めませんでした: " + m_filePath.string();
				if (!scene) {
					m_lastError += " / ";
					m_lastError += importer.GetErrorString();
				}
				return false;
			}

			const aiAnimation* animation = scene->mAnimations[0];
			const double ticksPerSecond =
				animation->mTicksPerSecond > 0.0 ? animation->mTicksPerSecond : DefaultTicksPerSecond;
			const auto toSeconds = [ticksPerSecond](double ticks) {
				return static_cast<float>(ticks / ticksPerSecond);
			};

			m_tracks.reserve(animation->mNumChannels);
			for (unsigned int channelIndex = 0; channelIndex < animation->mNumChannels; ++channelIndex) {
				const aiNodeAnim* channel = animation->mChannels[channelIndex];
				if (!channel) {
					continue;
				}

				AnimationTrack track;
				track.BoneName = channel->mNodeName.C_Str();
				track.PositionTimes.reserve(channel->mNumPositionKeys);
				track.Positions.reserve(channel->mNumPositionKeys);
				for (unsigned int keyIndex = 0; keyIndex < channel->mNumPositionKeys; ++keyIndex) {
					track.PositionTimes.push_back(toSeconds(channel->mPositionKeys[keyIndex].mTime));
					track.Positions.push_back(AssimpConvert::ToVector3(channel->mPositionKeys[keyIndex].mValue));
				}
				track.RotationTimes.reserve(channel->mNumRotationKeys);
				track.Rotations.reserve(channel->mNumRotationKeys);
				for (unsigned int keyIndex = 0; keyIndex < channel->mNumRotationKeys; ++keyIndex) {
					track.RotationTimes.push_back(toSeconds(channel->mRotationKeys[keyIndex].mTime));
					track.Rotations.push_back(AssimpConvert::ToQuaternion(channel->mRotationKeys[keyIndex].mValue));
				}
				track.ScaleTimes.reserve(channel->mNumScalingKeys);
				track.Scales.reserve(channel->mNumScalingKeys);
				for (unsigned int keyIndex = 0; keyIndex < channel->mNumScalingKeys; ++keyIndex) {
					track.ScaleTimes.push_back(toSeconds(channel->mScalingKeys[keyIndex].mTime));
					track.Scales.push_back(AssimpConvert::ToVector3(channel->mScalingKeys[keyIndex].mValue));
				}
				m_tracks.push_back(std::move(track));
			}

			if (m_tracks.empty()) {
				m_lastError = "アニメーションに骨の動きが1つもありません: " + m_filePath.string();
				return false;
			}

			m_duration = toSeconds(animation->mDuration);
			RemoveRootTravel();
			m_lastError.clear();
			return true;
		}

		void AnimationClipResource::RemoveRootTravel()
		{
			// 最初と最後のキーの間で、水平に一番大きく進む骨を探す（人型なら腰）。
			AnimationTrack* rootTrack = nullptr;
			Vector3 travel = Vector3::Zero;
			float longest = RootTravelThreshold;
			for (AnimationTrack& track : m_tracks) {
				if (track.Positions.size() < 2) {
					continue;
				}
				Vector3 difference = track.Positions.back() - track.Positions.front();
				difference.y = 0.0f;
				const float length = difference.Length();
				if (length > longest) {
					longest = length;
					travel = difference;
					rootTrack = &track;
				}
			}
			if (!rootTrack) {
				return;
			}

			// 時刻に比例して進むぶんだけを引く。歩く時の左右の揺れや上下動は残り、最後のキーが最初のキーの位置へ戻るので、
			// 繰り返しても継ぎ目で飛ばない。
			const float startTime = rootTrack->PositionTimes.front();
			const float span = rootTrack->PositionTimes.back() - startTime;
			if (span <= 0.0f) {
				return;
			}
			for (std::size_t keyIndex = 0; keyIndex < rootTrack->Positions.size(); ++keyIndex) {
				const float ratio = (rootTrack->PositionTimes[keyIndex] - startTime) / span;
				rootTrack->Positions[keyIndex] -= travel * ratio;
			}
			m_rootTravel = travel;
			m_rootTravelBone = rootTrack->BoneName;
		}

		void AnimationClipResource::Unload() noexcept
		{
			m_tracks.clear();
			m_duration = 0.0f;
			m_rootTravel = Vector3::Zero;
			m_rootTravelBone.clear();
		}

		void AnimationClipResource::Sample(
			std::size_t trackIndex,
			float time,
			Vector3& translation,
			Quaternion& rotation,
			Vector3& scale) const noexcept
		{
			if (trackIndex >= m_tracks.size()) {
				return;
			}
			const AnimationTrack& track = m_tracks[trackIndex];
			std::size_t first = 0;
			std::size_t second = 0;
			float ratio = 0.0f;

			if (!track.Positions.empty()) {
				FindKeys(track.PositionTimes, time, first, second, ratio);
				translation = Vector3::Lerp(track.Positions[first], track.Positions[second], ratio);
			}
			if (!track.Rotations.empty()) {
				FindKeys(track.RotationTimes, time, first, second, ratio);
				// Slerpは近い側の向きを通って補間する（符号が逆のクォータニオンでも遠回りしない）。
				rotation = Quaternion::Slerp(track.Rotations[first], track.Rotations[second], ratio);
			}
			if (!track.Scales.empty()) {
				FindKeys(track.ScaleTimes, time, first, second, ratio);
				scale = Vector3::Lerp(track.Scales[first], track.Scales[second], ratio);
			}
		}
	} // namespace Resource
} // namespace Engine
