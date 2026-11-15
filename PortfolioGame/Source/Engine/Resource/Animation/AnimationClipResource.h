#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

#include "../../Utility/CommonTypes.h"

namespace Engine {
	namespace Resource {
		// 骨1本ぶんの動き。親から見た位置・回転・拡大率のキーを、時刻（秒）の昇順で持つ。
		// 成分ごとにキーの数が違ってよい。キーが1つも無い成分は、呼び出し側の値（バインド姿勢）を変えない。
		struct AnimationTrack {
			std::string BoneName;
			std::vector<float> PositionTimes;
			std::vector<Vector3> Positions;
			std::vector<float> RotationTimes;
			std::vector<Quaternion> Rotations;
			std::vector<float> ScaleTimes;
			std::vector<Vector3> Scales;
		};

		// 1本の動き（歩き・待機など）。モデルファイルの最初のアニメーションを、骨の名前ごとのキーとして持つ。
		// 読むのは、変換ツール（Tools/AssetConverter）がFBXから作った自前形式のファイル（→ Model/AssetBinaryFormat.h）。
		// 骨は名前で対応させるので、同じ骨格（同じ骨の名前と長さ）のモデルで共有できる。
		// 再生時刻や混ぜ具合など、個体ごとの状態は持たない（Animatorが持つ）。
		class AnimationClipResource {
		public:
			AnimationClipResource() = default;
			~AnimationClipResource() = default;

			AnimationClipResource(const AnimationClipResource&) = delete;
			AnimationClipResource& operator=(const AnimationClipResource&) = delete;

			// filePathは元のファイル（FBX）のパスで、実際に開くのは、それに .pganm を足した変換後のファイル。
			bool Load(const std::filesystem::path& filePath);
			void Unload() noexcept;

			bool IsLoaded() const noexcept { return !m_tracks.empty(); }
			const std::filesystem::path& GetFilePath() const noexcept { return m_filePath; }
			const std::string& GetLastError() const noexcept { return m_lastError; }

			// 長さ（秒）。繰り返す動きは、最後のキーが最初のキーと同じ姿勢になっている。
			float GetDuration() const noexcept { return m_duration; }
			const std::vector<AnimationTrack>& GetTracks() const noexcept { return m_tracks; }

			// 歩き・走りのように、再生すると体ごと前へ進んでいく動き（ルートモーション）は、変換ツールが進むぶんを取り除き、
			// その場で動く形にしてある（位置はゲーム側のTransformが動かすため）。取り除いた、1周で水平に進む量（モデルの単位）。
			// 進まない動きは0。「この動きが自然に見える速さ = 長さ ÷ GetDuration()」で、足が滑らない再生速度を決めるのに使う。
			const Vector3& GetRootTravel() const noexcept { return m_rootTravel; }
			// 進むぶんを取り除いた骨の名前（腰）。進まない動きは空。
			const std::string& GetRootTravelBone() const noexcept { return m_rootTravelBone; }

			// その場で向きを変える動き（旋回）は、変換ツールが腰の回るぶんを取り除き、向きを変えない形にしてある
			// （向きはゲーム側のTransformが回すため）。取り除いた、最初から最後までに回る角度（ラジアン。Transformのヨーと同じく、
			// +Xの側へ回ると正）。回らない動きは0。
			float GetRootTurn() const noexcept { return m_rootTurn; }
			// 最初から角度angle（GetRootTurnと同じ向きで測る。0〜合計の外は端に丸める）だけ回った時刻（秒）。回らない動きは0。
			// 体（Transform）が回った角度から再生位置を決めると、モーションの足運びが体の回り方に付いて来て、足が床を滑らない。
			float FindTimeAtRootTurn(float angle) const noexcept;

			// trackの、時刻time（秒。0〜長さの外は端の値）での位置・回転・拡大率を、キーの間を補間して求める。
			// キーが無い成分は引数の値を変えない。
			void Sample(
				std::size_t trackIndex,
				float time,
				Vector3& translation,
				Quaternion& rotation,
				Vector3& scale) const noexcept;

		private:
			std::filesystem::path m_filePath;
			std::string m_lastError;
			std::vector<AnimationTrack> m_tracks;
			float m_duration = 0.0f;
			Vector3 m_rootTravel = Vector3::Zero;
			std::string m_rootTravelBone;
			// 取り除いた腰の回り方。時刻（秒。昇順）と、その時刻までに最初から回った角度（ラジアン）。回らない動きは空。
			float m_rootTurn = 0.0f;
			std::vector<float> m_rootTurnTimes;
			std::vector<float> m_rootTurnAngles;
		};
	} // namespace Resource
} // namespace Engine
