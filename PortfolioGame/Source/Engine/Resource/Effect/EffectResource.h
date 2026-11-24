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

		// 粒子ごとに抽選する浮動小数点の最小値と最大値。
		struct EffectFloatRange {
			float Min = 0.0f;
			float Max = 0.0f;
		};

		// 粒子ごとに抽選する3次元ベクトルの範囲。
		struct EffectVector3Range {
			std::array<float, 3> Min{ 0.0f, 0.0f, 0.0f };
			std::array<float, 3> Max{ 0.0f, 0.0f, 0.0f };
		};

		// 粒子ごとに抽選するRGBA色の範囲。
		struct EffectColorRange {
			std::array<float, 4> Min{ 1.0f, 1.0f, 1.0f, 1.0f };
			std::array<float, 4> Max{ 1.0f, 1.0f, 1.0f, 1.0f };
		};

		enum class EffectEmissionMode {
			Burst,
			Continuous,
		};

		enum class EffectBlendMode {
			None = 0,
			Alpha = 1,
			Additive = 2,
			Subtractive = 3,
		};

		// JSONの既定値と、Emitter Componentから上書きできる粒子設定。
		struct EffectEmitterSettings {
			std::size_t MaxParticles = 128;
			std::size_t BurstCount = 16;
			float EmissionInterval = 0.05f;
			EffectEmissionMode EmissionMode = EffectEmissionMode::Burst;
			EffectBlendMode BlendMode = EffectBlendMode::Alpha;
			EffectFloatRange Lifetime{ 0.5f, 1.0f };
			// Ownerのローカル空間で発生位置を抽選する箱。全0ならTransformの位置1点から出る。
			// ローカル空間なので、モデルの境界値をそのまま渡せばOwnerの回転・Scaleに追従する。
			EffectVector3Range SpawnBox{};
			EffectVector3Range Velocity{
				{ -0.5f, 0.5f, -0.5f },
				{ 0.5f, 1.5f, 0.5f }
			};
			// 全粒子へ毎秒加えるワールド空間の加速度。重力や風に使う。
			std::array<float, 3> Acceleration{ 0.0f, 0.0f, 0.0f };
			EffectFloatRange StartSize{ 0.15f, 0.35f };
			EffectFloatRange EndSize{ 0.03f, 0.1f };
			EffectColorRange StartColor{};
			EffectColorRange EndColor{
				{ 0.8f, 0.9f, 1.0f, 0.0f },
				{ 1.0f, 1.0f, 1.0f, 0.0f }
			};
			// 速さの向きに板を伸ばす秒数（0なら伸ばさない）。板の長さは「速さ×この秒数」になる（火花の光の尾など）。
			float Stretch = 0.0f;
			// 色に掛ける明るさ（1を超えると、HDRの画像で光って見える）。
			float Intensity = 1.0f;
		};

		// Component単位で定義値を置き換える任意設定。未指定項目はJSON値を使う。
		struct EffectEmitterOverrides {
			std::optional<std::size_t> BurstCount;
			std::optional<float> EmissionInterval;
			std::optional<EffectFloatRange> Lifetime;
			std::optional<EffectVector3Range> SpawnBox;
			std::optional<EffectVector3Range> Velocity;
			std::optional<EffectFloatRange> StartSize;
			std::optional<EffectFloatRange> EndSize;
			std::optional<EffectColorRange> StartColor;
			std::optional<EffectColorRange> EndColor;
		};

		// JSONから読み込んだ一種類のEmitter設定と共有Textureを保持する。
		class EffectResource {
		public:
			EffectResource() = default;
			~EffectResource() = default;

			EffectResource(const EffectResource&) = delete;
			EffectResource& operator=(const EffectResource&) = delete;

			// バージョン付きJSONとTextureを読み込み、値を検証して保持する。
			bool Load(const std::filesystem::path& filePath);
			void Unload() noexcept;

			bool IsLoaded() const noexcept { return m_texture != nullptr; }
			const std::filesystem::path& GetFilePath() const noexcept { return m_filePath; }
			const std::string& GetLastError() const noexcept { return m_lastError; }
			const EffectEmitterSettings& GetSettings() const noexcept { return m_settings; }
			const std::shared_ptr<TextureResource>& GetTexture() const noexcept { return m_texture; }

		private:
			std::filesystem::path m_filePath;
			std::string m_lastError;
			EffectEmitterSettings m_settings;
			std::shared_ptr<TextureResource> m_texture;
		};
	} // namespace Resource
} // namespace Engine
