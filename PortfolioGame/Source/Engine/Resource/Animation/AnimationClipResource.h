//! @file AnimationClipResource.h
//! @brief 1本の動き（骨ごとのキー）を持つAnimationClipResource

#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

#include "../../Utility/CommonTypes.h"

namespace Engine {
	namespace Resource {
		//! 骨1本ぶんの動き。親から見た位置・回転・拡大率のキーを、時刻（秒）の昇順で持つ。
		//! @detail 成分ごとにキーの数が違ってよい。キーが1つも無い成分は、呼び出し側の値（バインド姿勢）を変えない。
		struct AnimationTrack {
			std::string BoneName;				//!< 動かす骨の名前
			std::vector<float> PositionTimes;	//!< 位置のキーの時刻（秒。昇順）
			std::vector<Vector3> Positions;		//!< 位置のキー（親から見た位置）
			std::vector<float> RotationTimes;	//!< 回転のキーの時刻（秒。昇順）
			std::vector<Quaternion> Rotations;	//!< 回転のキー（親から見た回転）
			std::vector<float> ScaleTimes;		//!< 拡大率のキーの時刻（秒。昇順）
			std::vector<Vector3> Scales;		//!< 拡大率のキー
		};

		//! 1本の動き（歩き・待機など）。モデルファイルの最初のアニメーションを、骨の名前ごとのキーとして持つ。
		//! @detail 読むのは、変換ツール（Tools/AssetConverter）がFBXから作った自前形式のファイル（→ Model/AssetBinaryFormat.h）。
		//! 骨は名前で対応させるので、同じ骨格（同じ骨の名前と長さ）のモデルで共有できる。
		//! 再生時刻や混ぜ具合など、個体ごとの状態は持たない（Animatorが持つ）。
		class AnimationClipResource {
		public:
			AnimationClipResource() = default;
			~AnimationClipResource() = default;

			AnimationClipResource(const AnimationClipResource&) = delete;
			AnimationClipResource& operator=(const AnimationClipResource&) = delete;

			//  変換後のモーションのファイルを読み込む。
			//! @param [in] filePath 元のファイル（FBX）のパス。実際に開くのは、それに .pganm を足した変換後のファイル
			//! @retval true  読み込めた
			//! @retval false 読み込めなかった。理由はGetLastErrorで分かる
			bool Load(const std::filesystem::path& filePath);
			//  読み込んだ動きを捨てる。
			void Unload() noexcept;

			//! 読み込み済みかを返す。
			//! @retval true  骨の動きを1つ以上持っている
			//! @retval false 読み込んでいない
			bool IsLoaded() const noexcept { return !m_tracks.empty(); }
			//! 元のファイル（FBX）のパスを返す。
			//! @return 元のファイルのパス
			const std::filesystem::path& GetFilePath() const noexcept { return m_filePath; }
			//! 最後に失敗した理由を返す。
			//! @return 失敗の理由。成功した後は空
			const std::string& GetLastError() const noexcept { return m_lastError; }

			//! 長さ（秒）を返す。
			//! @detail 繰り返す動きは、最後のキーが最初のキーと同じ姿勢になっている。
			//! @return 長さ（秒）
			float GetDuration() const noexcept { return m_duration; }
			//! 骨ごとの動きの一覧を返す。
			//! @return 骨ごとの動き
			const std::vector<AnimationTrack>& GetTracks() const noexcept { return m_tracks; }

			//! 取り除いた、1周で水平に進む量（モデルの単位）を返す。
			//! @detail 歩き・走りのように、再生すると体ごと前へ進んでいく動き（ルートモーション）は、変換ツールが進むぶんを取り除き、
			//! その場で動く形にしてある（位置はゲーム側のTransformが動かすため）。
			//! 「この動きが自然に見える速さ = 長さ ÷ GetDuration()」で、足が滑らない再生速度を決めるのに使う。
			//! @return 1周で水平に進む量。進まない動きは0
			const Vector3& GetRootTravel() const noexcept { return m_rootTravel; }
			//! 進むぶんを取り除いた骨の名前（腰）を返す。
			//! @return 骨の名前。進まない動きは空
			const std::string& GetRootTravelBone() const noexcept { return m_rootTravelBone; }

			//! 取り除いた、最初から最後までに回る角度を返す。
			//! @detail その場で向きを変える動き（旋回）は、変換ツールが腰の回るぶんを取り除き、向きを変えない形にしてある
			//! （向きはゲーム側のTransformが回すため）。
			//! @return 回る角度（ラジアン。Transformのヨーと同じく、+Xの側へ回ると正）。回らない動きは0
			float GetRootTurn() const noexcept { return m_rootTurn; }
			//  最初から角度angleだけ回った時刻（秒）を返す。
			//! @param [in] angle 回った角度（ラジアン。GetRootTurnと同じ向きで測る。0〜合計の外は端に丸める）
			//! @return その角度だけ回った時刻（秒）。回らない動きは0
			float FindTimeAtRootTurn(float angle) const noexcept;

			//  trackの、時刻timeでの位置・回転・拡大率を、キーの間を補間して求める。
			//! @param [in]     trackIndex  GetTracksの中の番号。範囲の外なら何もしない
			//! @param [in]     time        時刻（秒。0〜長さの外は端の値）
			//! @param [in,out] translation 位置。キーが無ければ渡した値のまま
			//! @param [in,out] rotation    回転。キーが無ければ渡した値のまま
			//! @param [in,out] scale       拡大率。キーが無ければ渡した値のまま
			void Sample(
				std::size_t trackIndex,
				float time,
				Vector3& translation,
				Quaternion& rotation,
				Vector3& scale) const noexcept;

		private:
			std::filesystem::path m_filePath;		//!< 元のファイル（FBX）のパス
			std::string m_lastError;				//!< 最後に失敗した理由
			std::vector<AnimationTrack> m_tracks;	//!< 骨ごとの動き
			float m_duration = 0.0f;				//!< 長さ（秒）
			Vector3 m_rootTravel = Vector3::Zero;	//!< 取り除いた、1周で水平に進む量（モデルの単位）
			std::string m_rootTravelBone;			//!< 進むぶんを取り除いた骨の名前（腰）
			//! 取り除いた、最初から最後までに腰が回る角度（ラジアン）。回らない動きは0
			float m_rootTurn = 0.0f;
			//! 取り除いた腰の回り方の時刻（秒。昇順）。回らない動きは空
			std::vector<float> m_rootTurnTimes;
			//! m_rootTurnTimesの各時刻までに、最初から回った角度（ラジアン）。回らない動きは空
			std::vector<float> m_rootTurnAngles;
		};
	} // namespace Resource
} // namespace Engine
