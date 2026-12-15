//! @file AnimationClipResource.cpp
//! @brief AnimationClipResourceの実装

#include "AnimationClipResource.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../Model/AssetBinaryFormat.h"
#include "../Model/AssetBinaryLoader/AssetBinaryLoader.h"

namespace Engine {
	namespace Resource {
		namespace {
			//----------------------------------------------------------------------------
			//! times（昇順）の中で、timeを挟む2つのキーの番号と、その間の割合（0〜1）を求める。
			//! @detail 範囲の外は端のキーに丸める。timesは空でないこと。
			//! @param [in]  times  キーの時刻（秒。昇順。空でないこと）
			//! @param [in]  time   探す時刻（秒）
			//! @param [out] first  前のキーの番号
			//! @param [out] second 後のキーの番号
			//! @param [out] ratio  前のキーから後のキーまでの割合（0〜1）
			//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 変換後のモーションのファイルを読み込む。
		//! @detail 今まで：ここでAssimpを呼び、FBXを解析して、キーを秒へ直し、前へ進むぶんを取り除いていた（起動のたびに行っていた）。
		//! 変更後：そこまでを変換ツール（Tools/AssetConverter）がビルドの時に済ませる。ここでは、キーの並びを読むだけ。
		//! 中身が途中で足りない・骨の動きが1つも無い時は失敗にし、理由をm_lastErrorへ入れる。
		//----------------------------------------------------------------------------
		bool AnimationClipResource::Load(const std::filesystem::path& filePath)
		{
			Unload();
			m_filePath = filePath;

			AssetBinary::BinaryReader reader;
			std::filesystem::path sourcePath;
			if (!OpenConvertedAsset(
				filePath,
				AssetBinary::AnimationClipExtension,
				AssetBinary::AnimationClipMagic,
				reader,
				sourcePath,
				m_lastError)) {
				return false;
			}
			m_filePath = sourcePath;

			// 中身が途中で足りなくなった時（壊れたファイル）は、読んだ分を捨てて失敗にする。
			const auto failBroken = [this]() {
				m_lastError = MakeBrokenAssetError(m_filePath, AssetBinary::AnimationClipExtension);
				Unload();
				return false;
			};

			// キーの値は、Vector3・Quaternionと同じ並び（float 3つ・float 4つ）で入っている。
			static_assert(sizeof(Vector3) == sizeof(float) * 3, "位置・拡大率のキーは、floatを3つ並べた物として読む");
			static_assert(sizeof(Quaternion) == sizeof(float) * 4, "回転のキーは、floatを4つ（x y z w）並べた物として読む");
			// キーの数、時刻（秒）、値の順に読む。
			const auto readKeys = [&reader](std::vector<float>& times, auto& values) {
				std::uint32_t keyCount = 0;
				return reader.Read(keyCount) && reader.ReadArray(times, keyCount) && reader.ReadArray(values, keyCount);
			};

			AssetBinary::ClipRecord clip;
			std::string rootTravelBone;
			std::uint32_t trackCount = 0;
			if (!reader.Read(clip) || !reader.ReadString(rootTravelBone) ||
				!readKeys(m_rootTurnTimes, m_rootTurnAngles) || !reader.Read(trackCount)) {
				return failBroken();
			}

			for (std::uint32_t trackIndex = 0; trackIndex < trackCount; ++trackIndex) {
				AnimationTrack track;
				if (!reader.ReadString(track.BoneName) ||
					!readKeys(track.PositionTimes, track.Positions) ||
					!readKeys(track.RotationTimes, track.Rotations) ||
					!readKeys(track.ScaleTimes, track.Scales)) {
					return failBroken();
				}
				m_tracks.push_back(std::move(track));
			}

			if (m_tracks.empty()) {
				m_lastError = "アニメーションに骨の動きが1つもありません: " + m_filePath.string();
				return false;
			}

			// 歩き・走りの「前へ進むぶん」は、変換ツールが取り除いてある。取り除いた量と骨の名前だけを受け取る。
			m_duration = clip.Duration;
			m_rootTravel = Vector3(clip.RootTravel[0], clip.RootTravel[1], clip.RootTravel[2]);
			m_rootTravelBone = std::move(rootTravelBone);
			// その場で向きを変える動きの、腰が回るぶんも、変換ツールが取り除いてある。回り方（時刻ごとの回った角度）と合計を受け取る。
			// 回り方が無い（回らない動き）時は、合計も0として扱う。
			m_rootTurn = m_rootTurnTimes.size() >= 2 ? clip.RootTurn : 0.0f;
			if (m_rootTurn == 0.0f) {
				m_rootTurnTimes.clear();
				m_rootTurnAngles.clear();
			}
			m_lastError.clear();
			return true;
		}

		//----------------------------------------------------------------------------
		//! 読み込んだ動きを捨てる。
		//! @detail 骨ごとの動き・長さ・取り除いた進む量と回る角度を空へ戻す。ファイルのパスと失敗の理由は残す。
		//----------------------------------------------------------------------------
		void AnimationClipResource::Unload() noexcept
		{
			m_tracks.clear();
			m_duration = 0.0f;
			m_rootTravel = Vector3::Zero;
			m_rootTravelBone.clear();
			m_rootTurn = 0.0f;
			m_rootTurnTimes.clear();
			m_rootTurnAngles.clear();
		}

		//----------------------------------------------------------------------------
		//! 最初から角度angleだけ回った時刻（秒）を返す。
		//! @detail 体（Transform）が回った角度から再生位置を決めると、モーションの足運びが体の回り方に付いて来て、足が床を滑らない。
		//! 回り方を持っていない・angleが有限でない時は0を返す。
		//----------------------------------------------------------------------------
		float AnimationClipResource::FindTimeAtRootTurn(float angle) const noexcept
		{
			if (m_rootTurnTimes.size() < 2 || m_rootTurn == 0.0f || !std::isfinite(angle)) {
				return 0.0f;
			}
			// 回る向きを正にそろえて、合計の範囲に収める。
			const float direction = m_rootTurn < 0.0f ? -1.0f : 1.0f;
			const float wanted = std::clamp(angle * direction, 0.0f, std::abs(m_rootTurn));
			// 最初にその角度へ届いたキーの間を、割合で補う（行きつ戻りつする素材でも、角度が増えるほど時刻が進む）。
			for (std::size_t key = 1; key < m_rootTurnAngles.size(); ++key) {
				const float from = m_rootTurnAngles[key - 1] * direction;
				const float to = m_rootTurnAngles[key] * direction;
				if (to < wanted || to <= from) {
					continue;
				}
				const float ratio = std::clamp((wanted - from) / (to - from), 0.0f, 1.0f);
				return m_rootTurnTimes[key - 1] + (m_rootTurnTimes[key] - m_rootTurnTimes[key - 1]) * ratio;
			}
			return m_rootTurnTimes.back();
		}

		//----------------------------------------------------------------------------
		//! trackの、時刻timeでの位置・回転・拡大率を、キーの間を補間して求める。
		//! @detail 位置と拡大率は線形補間、回転は球面線形補間（Slerp）。キーが無い成分は引数の値を変えない。
		//----------------------------------------------------------------------------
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
