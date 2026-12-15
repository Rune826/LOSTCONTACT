//! @file EffectResource.h
//! @brief JSONで定義した粒子の設定と画像を持つEffectResource

#pragma once

#include <array>
#include <cstddef>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>

namespace Engine {
	namespace Resource {
		class TextureResource;

		//! 粒子ごとに抽選する浮動小数点の最小値と最大値。
		struct EffectFloatRange {
			float Min = 0.0f;	//!< 最小値
			float Max = 0.0f;	//!< 最大値
		};

		//! 粒子ごとに抽選する3次元ベクトルの範囲。
		struct EffectVector3Range {
			std::array<float, 3> Min{ 0.0f, 0.0f, 0.0f };	//!< 最小値（X・Y・Z）
			std::array<float, 3> Max{ 0.0f, 0.0f, 0.0f };	//!< 最大値（X・Y・Z）
		};

		//! 粒子ごとに抽選するRGBA色の範囲。
		struct EffectColorRange {
			std::array<float, 4> Min{ 1.0f, 1.0f, 1.0f, 1.0f };	//!< 最小値（R・G・B・A）
			std::array<float, 4> Max{ 1.0f, 1.0f, 1.0f, 1.0f };	//!< 最大値（R・G・B・A）
		};

		//! 粒子の出し方。
		enum class EffectEmissionMode {
			Burst,		//!< 再生した時に、BurstCount個を1度だけ出す。
			Continuous,	//!< 止めるまで、EmissionIntervalごとにBurstCount個ずつ出し続ける。
		};

		//! 粒子を描く時の色の混ぜ方。
		//! @detail 値は、そのままRenderer::SetBlendStateへ渡す番号。
		enum class EffectBlendMode {
			None = 0,			//!< 混ぜない（JSONでは "none"）。
			Alpha = 1,			//!< 不透明度で混ぜる（JSONでは "alpha"）。
			Additive = 2,		//!< 色を足す（JSONでは "additive"）。
			Subtractive = 3,	//!< 色を引く（JSONでは "subtractive"）。
		};

		//! JSONの既定値と、Emitter Componentから上書きできる粒子設定。
		struct EffectEmitterSettings {
			std::size_t MaxParticles = 128;									//!< 同時に出せる粒子の数の上限
			std::size_t BurstCount = 16;									//!< 1度に出す粒子の数
			float EmissionInterval = 0.05f;									//!< Continuousで出す間隔（秒）
			EffectEmissionMode EmissionMode = EffectEmissionMode::Burst;	//!< 出し方
			EffectBlendMode BlendMode = EffectBlendMode::Alpha;				//!< 色の混ぜ方
			EffectFloatRange Lifetime{ 0.5f, 1.0f };						//!< 粒子の寿命（秒）
			//! Ownerのローカル空間で発生位置を抽選する箱。全0ならTransformの位置1点から出る。
			//! @detail ローカル空間なので、モデルの境界値をそのまま渡せばOwnerの回転・Scaleに追従する。
			EffectVector3Range SpawnBox{};
			//! 出た時の速度
			EffectVector3Range Velocity{
				{ -0.5f, 0.5f, -0.5f },
				{ 0.5f, 1.5f, 0.5f }
			};
			//! 全粒子へ毎秒加えるワールド空間の加速度。重力や風に使う。
			std::array<float, 3> Acceleration{ 0.0f, 0.0f, 0.0f };
			EffectFloatRange StartSize{ 0.15f, 0.35f };	//!< 出た時の大きさ
			EffectFloatRange EndSize{ 0.03f, 0.1f };	//!< 寿命が尽きる時の大きさ
			EffectColorRange StartColor{};				//!< 出た時の色
			//! 寿命が尽きる時の色
			EffectColorRange EndColor{
				{ 0.8f, 0.9f, 1.0f, 0.0f },
				{ 1.0f, 1.0f, 1.0f, 0.0f }
			};
			//! 速さの向きに板を伸ばす秒数（0なら伸ばさない）。
			//! @detail 板の長さは「速さ×この秒数」になる（火花の光の尾など）。
			float Stretch = 0.0f;
			//! 色に掛ける明るさ（1を超えると、HDRの画像で光って見える）。
			float Intensity = 1.0f;
		};

		//! Component単位で定義値を置き換える任意設定。未指定項目はJSON値を使う。
		struct EffectEmitterOverrides {
			std::optional<std::size_t> BurstCount;				//!< 1度に出す粒子の数
			std::optional<float> EmissionInterval;				//!< Continuousで出す間隔（秒）
			std::optional<EffectFloatRange> Lifetime;			//!< 粒子の寿命（秒）
			std::optional<EffectVector3Range> SpawnBox;			//!< 発生位置を抽選する箱（Ownerのローカル空間）
			std::optional<EffectVector3Range> Velocity;			//!< 出た時の速度
			std::optional<EffectFloatRange> StartSize;			//!< 出た時の大きさ
			std::optional<EffectFloatRange> EndSize;			//!< 寿命が尽きる時の大きさ
			std::optional<EffectColorRange> StartColor;			//!< 出た時の色
			std::optional<EffectColorRange> EndColor;			//!< 寿命が尽きる時の色
		};

		//! JSONから読み込んだ一種類のEmitter設定と共有Textureを保持する。
		class EffectResource {
		public:
			EffectResource() = default;
			~EffectResource() = default;

			EffectResource(const EffectResource&) = delete;
			EffectResource& operator=(const EffectResource&) = delete;

			//  バージョン付きJSONとTextureを読み込み、値を検証して保持する。
			//! @param [in] filePath エフェクト定義のJSONのパス
			//! @retval true  読み込めた
			//! @retval false 読み込めなかった。理由はGetLastErrorで分かる
			bool Load(const std::filesystem::path& filePath);
			//  画像を手放し、設定を既定値へ戻す。
			void Unload() noexcept;

			//! 読み込み済みかを返す。
			//! @retval true  画像まで読み込めている
			//! @retval false 読み込んでいない
			bool IsLoaded() const noexcept { return m_texture != nullptr; }
			//! 定義ファイルのパスを返す。
			//! @return 見つけた定義ファイルのパス
			const std::filesystem::path& GetFilePath() const noexcept { return m_filePath; }
			//! 最後に失敗した理由を返す。
			//! @return 失敗の理由。成功した後は空
			const std::string& GetLastError() const noexcept { return m_lastError; }
			//! JSONから読んだ粒子設定を返す。
			//! @return 粒子設定
			const EffectEmitterSettings& GetSettings() const noexcept { return m_settings; }
			//! 粒子の画像を返す。
			//! @return 粒子の画像（TextureManagerと共有）。読み込んでいなければ空
			const std::shared_ptr<TextureResource>& GetTexture() const noexcept { return m_texture; }

		private:
			std::filesystem::path m_filePath;				//!< 定義ファイルのパス
			std::string m_lastError;						//!< 最後に失敗した理由
			EffectEmitterSettings m_settings;				//!< JSONから読んだ粒子設定
			std::shared_ptr<TextureResource> m_texture;		//!< 粒子の画像（TextureManagerと共有）
		};
	} // namespace Resource
} // namespace Engine
