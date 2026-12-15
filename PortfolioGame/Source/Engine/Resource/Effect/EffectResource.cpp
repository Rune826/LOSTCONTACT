//! @file EffectResource.cpp
//! @brief EffectResourceの実装

#include "EffectResource.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>
#include <system_error>

#include <nlohmann/json.hpp>

#include "../Texture/TextureResource.h"
#include "../../Manager/TextureManager/TextureManager.h"
#include "../../Utility/ResourcePath/ResourcePath.h"

namespace Engine {
	namespace Resource {
		namespace {
			//! JSONの型の短い名前。
			using Json = nlohmann::json;
			//! JSONのmaxParticlesに許す上限。これを超える定義は読み込みを失敗にする。
			constexpr std::size_t MaximumParticleCount = 4096;

			//----------------------------------------------------------------------------
			//! 相対パスを実行フォルダーとプロジェクトのAssets配置の両方から解決する。
			//! @param [in] path 探すファイルのパス
			//! @return 見つけたファイルのパス（正規化した物）。見つからなければ空
			//----------------------------------------------------------------------------
			std::filesystem::path ResolvePath(const std::filesystem::path& path)
			{
				if (path.empty()) {
					return {};
				}

				std::error_code error;
				if (std::filesystem::exists(path, error)) {
					return std::filesystem::weakly_canonical(path, error);
				}

				if (path.is_relative()) {
					const std::filesystem::path projectPath =
						std::filesystem::current_path() / "PortfolioGame" / path;
					if (std::filesystem::exists(projectPath, error)) {
						return std::filesystem::weakly_canonical(projectPath, error);
					}
				}

				return {};
			}

			//----------------------------------------------------------------------------
			//! 粒子の画像を探す。
			//! @detail 元の画像が無くても、圧縮画像があればよい（配る時に、元の画像を入れなくても読めるように）。
			//! 実行フォルダーから見つからない相対パスは、プロジェクトのAssets配置からも探す。
			//! @param [in] path 探す画像のパス
			//! @return 見つけた画像のパス（正規化した物）。見つからなければ空
			//----------------------------------------------------------------------------
			std::filesystem::path ResolveTexturePath(const std::filesystem::path& path)
			{
				if (path.empty()) {
					return {};
				}

				std::error_code error;
				if (ExistsAsTexture(path)) {
					return std::filesystem::weakly_canonical(path, error);
				}

				if (path.is_relative()) {
					const std::filesystem::path projectPath =
						std::filesystem::current_path(error) / "PortfolioGame" / path;
					if (ExistsAsTexture(projectPath)) {
						return std::filesystem::weakly_canonical(projectPath, error);
					}
				}

				return {};
			}

			//----------------------------------------------------------------------------
			//! 値が有限かを調べる。
			//! @detail std::all_ofへ関数として渡すために、std::isfiniteを包んである。
			//! @param [in] value 調べる値
			//! @retval true  有限
			//! @retval false 無限大かNaN
			//----------------------------------------------------------------------------
			bool IsFinite(float value) noexcept
			{
				return std::isfinite(value);
			}

			//----------------------------------------------------------------------------
			//! JSONの `{ "min": 数, "max": 数 }` を、浮動小数点の範囲として読む。
			//! @param [in]  value 読むJSON
			//! @param [out] range 読んだ範囲
			//! @retval true  どちらも有限で、最小が最大以下
			//! @retval false 値が正しくない
			//----------------------------------------------------------------------------
			bool ReadFloatRange(const Json& value, EffectFloatRange& range)
			{
				range.Min = value.at("min").get<float>();
				range.Max = value.at("max").get<float>();
				return IsFinite(range.Min) && IsFinite(range.Max) && range.Min <= range.Max;
			}

			//----------------------------------------------------------------------------
			//! JSONの `{ "min": [数…], "max": [数…] }` を、成分ごとの範囲として読む。
			//! @detail 値が正しくない時は、minimumとmaximumを書き換えない。
			//! @tparam Size 成分の数（ベクトルは3、色は4）
			//! @param [in]  value              読むJSON
			//! @param [out] minimum            読んだ最小値
			//! @param [out] maximum            読んだ最大値
			//! @param [in]  requireNonNegative trueなら、最小値が負の成分を正しくないとする
			//! @param [in]  requireUnitRange   trueなら、最大値が1を超える成分を正しくないとする
			//! @retval true  全部の成分が有限で、最小が最大以下（と、求めた条件を満たす）
			//! @retval false 値が正しくない
			//----------------------------------------------------------------------------
			template <std::size_t Size>
			bool ReadArrayRange(
				const Json& value,
				std::array<float, Size>& minimum,
				std::array<float, Size>& maximum,
				bool requireNonNegative = false,
				bool requireUnitRange = false)
			{
				const auto sourceMinimum = value.at("min").get<std::array<float, Size>>();
				const auto sourceMaximum = value.at("max").get<std::array<float, Size>>();
				for (std::size_t index = 0; index < Size; ++index) {
					if (!IsFinite(sourceMinimum[index]) || !IsFinite(sourceMaximum[index]) ||
						sourceMinimum[index] > sourceMaximum[index] ||
						(requireNonNegative && sourceMinimum[index] < 0.0f) ||
						(requireUnitRange && sourceMaximum[index] > 1.0f)) {
						return false;
					}
				}

				minimum = sourceMinimum;
				maximum = sourceMaximum;
				return true;
			}

			//----------------------------------------------------------------------------
			//! JSONの混ぜ方の名前を、EffectBlendModeへ直す。
			//! @param [in]  name      混ぜ方の名前（"alpha"・"additive"・"subtractive"・"none"）
			//! @param [out] blendMode 直した混ぜ方
			//! @retval true  知っている名前だった
			//! @retval false 知らない名前で、blendModeは書き換えていない
			//----------------------------------------------------------------------------
			bool ReadBlendMode(const std::string& name, EffectBlendMode& blendMode)
			{
				if (name == "alpha") {
					blendMode = EffectBlendMode::Alpha;
				}
				else if (name == "additive") {
					blendMode = EffectBlendMode::Additive;
				}
				else if (name == "subtractive") {
					blendMode = EffectBlendMode::Subtractive;
				}
				else if (name == "none") {
					blendMode = EffectBlendMode::None;
				}
				else {
					return false;
				}
				return true;
			}

			//----------------------------------------------------------------------------
			//! エフェクト定義のJSON全体から粒子設定を読み、値を検証する。
			//! @detail versionが1でない時は失敗にする。必須の項目が無い時は、JSONの例外がそのまま投げられる。
			//! @param [in]  root     エフェクト定義のJSON全体
			//! @param [out] settings 読んだ粒子設定。失敗した時は途中まで書き換わっている事がある
			//! @retval true  読めて、値が正しかった
			//! @retval false 未対応のバージョンか、値が正しくない
			//----------------------------------------------------------------------------
			bool ReadSettings(const Json& root, EffectEmitterSettings& settings)
			{
				if (root.at("version").get<int>() != 1) {
					return false;
				}

				const Json& emission = root.at("emission");
				settings.MaxParticles = emission.at("maxParticles").get<std::size_t>();
				settings.BurstCount = emission.at("burstCount").get<std::size_t>();
				settings.EmissionInterval = emission.at("intervalSeconds").get<float>();
				const std::string emissionMode = emission.at("mode").get<std::string>();
				if (emissionMode == "burst") {
					settings.EmissionMode = EffectEmissionMode::Burst;
				}
				else if (emissionMode == "continuous") {
					settings.EmissionMode = EffectEmissionMode::Continuous;
				}
				else {
					return false;
				}

				const std::string blendMode = root.at("blend").get<std::string>();
				if (!ReadBlendMode(blendMode, settings.BlendMode)) {
					return false;
				}

				const Json& particle = root.at("particle");
				if (!ReadFloatRange(particle.at("lifetimeSeconds"), settings.Lifetime) ||
					!ReadArrayRange(
						particle.at("velocity"),
						settings.Velocity.Min,
						settings.Velocity.Max) ||
					!ReadFloatRange(particle.at("startSize"), settings.StartSize) ||
					!ReadFloatRange(particle.at("endSize"), settings.EndSize) ||
					!ReadArrayRange(
						particle.at("startColor"),
						settings.StartColor.Min,
						settings.StartColor.Max,
						true,
						true) ||
					!ReadArrayRange(
						particle.at("endColor"),
						settings.EndColor.Min,
						settings.EndColor.Max,
						true,
						true)) {
					return false;
				}

				// 発生範囲と加速度は後から足した項目なので省略可能にし、既存の定義をそのまま読めるようにする。
				if (const auto spawnBox = particle.find("spawnBox"); spawnBox != particle.end() &&
					!ReadArrayRange(*spawnBox, settings.SpawnBox.Min, settings.SpawnBox.Max)) {
					return false;
				}
				if (const auto stretch = particle.find("stretch"); stretch != particle.end()) {
					settings.Stretch = stretch->get<float>();
					if (!IsFinite(settings.Stretch) || settings.Stretch < 0.0f) {
						return false;
					}
				}
				if (const auto intensity = particle.find("intensity"); intensity != particle.end()) {
					settings.Intensity = intensity->get<float>();
					if (!IsFinite(settings.Intensity) || settings.Intensity < 0.0f) {
						return false;
					}
				}
				if (const auto acceleration = particle.find("acceleration"); acceleration != particle.end()) {
					settings.Acceleration = acceleration->get<std::array<float, 3>>();
					if (!std::all_of(settings.Acceleration.begin(), settings.Acceleration.end(), IsFinite)) {
						return false;
					}
				}

				if (settings.MaxParticles == 0 || settings.MaxParticles > MaximumParticleCount ||
					(settings.EmissionMode == EffectEmissionMode::Burst && settings.BurstCount == 0) ||
					!IsFinite(settings.EmissionInterval) || settings.EmissionInterval <= 0.0f ||
					settings.Lifetime.Min <= 0.0f ||
					settings.StartSize.Min < 0.0f || settings.EndSize.Min < 0.0f) {
					return false;
				}
				return true;
			}
		} // namespace

		//----------------------------------------------------------------------------
		//! バージョン付きJSONとTextureを読み込み、値を検証して保持する。
		//! @detail 画像は、まず定義ファイルの隣を基準に探し、無ければ実行フォルダーとプロジェクトのAssets配置から探す。
		//! 画像はTextureManagerから受け取るので、同じ画像を使う別のエフェクトと共有する。
		//! 失敗した時は、理由をm_lastErrorへ入れ、設定と画像を捨てる。
		//----------------------------------------------------------------------------
		bool EffectResource::Load(const std::filesystem::path& filePath)
		{
			Unload();
			m_filePath = ResolvePath(filePath);
			if (m_filePath.empty()) {
				m_lastError = "エフェクト定義ファイルが見つかりません: " + filePath.string();
				return false;
			}

			Json definition;
			try {
				std::ifstream input(m_filePath);
				if (!input) {
					m_lastError = "エフェクト定義ファイルを開けませんでした: " + m_filePath.string();
					return false;
				}
				input >> definition;

				if (!definition.is_object() || !ReadSettings(definition, m_settings)) {
					m_lastError = "エフェクト定義の値が不正、または未対応のバージョンです: " + m_filePath.string();
					Unload();
					return false;
				}

				const std::filesystem::path textureRelativePath =
					std::filesystem::path(definition.at("texture").get<std::string>());
				std::filesystem::path texturePath = m_filePath.parent_path() / textureRelativePath;
				if (!ExistsAsTexture(texturePath)) {
					texturePath = ResolveTexturePath(textureRelativePath);
				}
				if (texturePath.empty()) {
					m_lastError = "エフェクト用Textureが見つかりません: " + textureRelativePath.string();
					Unload();
					return false;
				}

				m_texture = Manager::TextureManager::Instance().Load(texturePath);
				if (!m_texture) {
					m_lastError = "エフェクト用Textureを読み込めませんでした: " +
						Manager::TextureManager::Instance().GetLastError();
					Unload();
					return false;
				}
			}
			catch (const Json::exception& exception) {
				m_lastError = "エフェクトJSONの解析に失敗しました: ";
				m_lastError += exception.what();
				Unload();
				return false;
			}
			catch (const std::exception& exception) {
				m_lastError = "エフェクト定義の読み込みに失敗しました: ";
				m_lastError += exception.what();
				Unload();
				return false;
			}

			m_lastError.clear();
			return true;
		}

		//----------------------------------------------------------------------------
		//! 画像を手放し、設定を既定値へ戻す。
		//! @detail ファイルのパスと失敗の理由は残す。
		//----------------------------------------------------------------------------
		void EffectResource::Unload() noexcept
		{
			m_texture.reset();
			m_settings = {};
		}
	} // namespace Resource
} // namespace Engine
