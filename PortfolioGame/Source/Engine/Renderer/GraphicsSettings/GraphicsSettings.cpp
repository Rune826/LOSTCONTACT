//! @file GraphicsSettings.cpp
//! @brief GraphicsSettingsの実装（段階ごとの値・設定ファイルの読み書き）

#include "GraphicsSettings.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

#include <nlohmann/json.hpp>

#include "../../Utility/Debug/Debug.h"
#include "../../Utility/FrameRateLimit.h"

namespace Engine {
	namespace {
		//! 設定ファイルの場所（実行フォルダからの相対）。
		constexpr const char* SettingsFilePath = "Settings/Graphics.json";

		//----------------------------------------------------------------------------
		//! 影の地図の一辺を、使える大きさ（2のべき）のうち、value以上で一番小さい物へ収める。
		//! @detail minimumから2倍ずつ大きくし、value以上になるかmaximumに着いた所で止める（maximumは超えない）。
		//! @param [in] value   収める前の一辺
		//! @param [in] minimum 一番小さい一辺
		//! @param [in] maximum 一番大きい一辺
		//! @return 収めた一辺
		//----------------------------------------------------------------------------
		std::uint32_t SnapSize(std::uint32_t value, std::uint32_t minimum, std::uint32_t maximum) noexcept
		{
			std::uint32_t size = minimum;
			while (size < maximum && size < value) {
				size *= 2;
			}
			return size;
		}

		//----------------------------------------------------------------------------
		//! ならす数を、決まった値（1・4・9）のうち、指定を超えない一番大きい物へ収める。
		//! @param [in] value     収める前の数
		//! @param [in] allowNine trueなら9も使える（falseなら1・4だけ）
		//! @return 収めた数
		//----------------------------------------------------------------------------
		int SnapTaps(int value, bool allowNine) noexcept
		{
			if (allowNine && value >= 9) {
				return 9;
			}
			return value >= 4 ? 4 : 1;
		}

		//----------------------------------------------------------------------------
		//! 段階を、設定ファイルに書く文字列にする。
		//! @param [in] quality 段階
		//! @return 設定ファイルに書く文字列
		//----------------------------------------------------------------------------
		const char* QualityKey(GraphicsQuality quality) noexcept
		{
			switch (quality) {
			case GraphicsQuality::Low: return "low";
			case GraphicsQuality::Standard: return "standard";
			case GraphicsQuality::High: return "high";
			default: return "custom";
			}
		}

		//----------------------------------------------------------------------------
		//! アンチエイリアスの方式を、設定ファイルに書く文字列にする。
		//! @param [in] mode 方式
		//! @return 設定ファイルに書く文字列
		//----------------------------------------------------------------------------
		const char* AntiAliasingKey(AntiAliasingMode mode) noexcept
		{
			switch (mode) {
			case AntiAliasingMode::Fxaa: return "fxaa";
			case AntiAliasingMode::Msaa: return "msaa";
			default: return "off";
			}
		}

		//----------------------------------------------------------------------------
		//! テクスチャの品質を、設定ファイルに書く文字列にする。
		//! @param [in] quality テクスチャの品質
		//! @return 設定ファイルに書く文字列
		//----------------------------------------------------------------------------
		const char* TextureQualityKey(TextureQuality quality) noexcept
		{
			switch (quality) {
			case TextureQuality::Low: return "low";
			case TextureQuality::Medium: return "medium";
			default: return "high";
			}
		}

		//----------------------------------------------------------------------------
		//! 画面への出し方を、設定ファイルに書く文字列にする。
		//! @param [in] mode 画面への出し方
		//! @return 設定ファイルに書く文字列
		//----------------------------------------------------------------------------
		const char* DisplayModeKey(DisplayMode mode) noexcept
		{
			switch (mode) {
			case DisplayMode::Windowed: return "windowed";
			case DisplayMode::Fullscreen: return "fullscreen";
			default: return "borderless";
			}
		}

		//----------------------------------------------------------------------------
		//! MSAAの標本の数を、2・4・8のうち、指定を超えない一番大きい物へ収める（2より小さければ2）。
		//! @param [in] value 収める前の数
		//! @return 収めた数
		//----------------------------------------------------------------------------
		std::uint32_t SnapMsaaSamples(std::uint32_t value) noexcept
		{
			if (value >= 8) {
				return 8;
			}
			return value >= 4 ? 4 : 2;
		}
	}

	//----------------------------------------------------------------------------
	//! 「標準」の値で作る。
	//----------------------------------------------------------------------------
	GraphicsSettings::GraphicsSettings()
		: m_data(MakePreset(GraphicsQuality::Standard))
	{
	}

	//----------------------------------------------------------------------------
	//! ただ1つの描画設定を返す。
	//! @detail 初めて呼んだ時に作る。
	//----------------------------------------------------------------------------
	GraphicsSettings& GraphicsSettings::Instance()
	{
		static GraphicsSettings instance;
		return instance;
	}

	//----------------------------------------------------------------------------
	//! 段階ごとの値を作る。
	//! @detail 「個別」を渡した時は、「高」と同じ値（構造体の初期値）を返す。
	//----------------------------------------------------------------------------
	GraphicsSettingsData GraphicsSettings::MakePreset(GraphicsQuality quality) noexcept
	{
		// 「高」は構造体の初期値そのまま（何も省かない）。
		GraphicsSettingsData data;
		switch (quality) {
		case GraphicsQuality::Low:
			// 弱いPC向け。影の地図を小さくし、縁のならしを減らし、人物の影は近くの明かりだけにする。
			data.ShadowMapSize = 2048;
			data.ShadowFilterTaps = 4;
			data.ShadowFilterFadeDistance = 400.0f;
			data.LocalShadowMapSize = 256;
			data.LocalShadowFilterTaps = 1;
			data.MovingShadowDistance = 500.0f;
			data.MovingShadowOnlyOnScreen = true;
			data.MinScreenPixels = 12.0f;
			data.ThinObjectsCastShadow = false;
			data.MaxLocalLights = 16;
			data.HdrCompactFormat = true;
			data.Texture = TextureQuality::Low;
			data.ReflectionProbeSize = 64;
			data.Anisotropy = 4;
			// 環境光の遮蔽（SSAO）は切る。内蔵GPU（Iris Xe・1920×1080）で、6点でも1フレームが 5.8 ms から 8.9 ms に延びた（2026-11-27）。
			// 入れ直した時のために、調べる点は少ない方にしておく。
			data.AmbientOcclusionEnabled = false;
			data.AmbientOcclusionSamples = 6;
			// 縁は、描く途中の画像を増やさないFXAAでならす（標本の数は使わないが、「標準」と同じ4にしておく）。
			data.AntiAliasing = AntiAliasingMode::Fxaa;
			data.MsaaSamples = 4;
			break;
		case GraphicsQuality::Standard:
			// 目に付く所は「高」と同じ。ほとんど視界に入らない所だけ省く。
			data.ShadowFilterFadeDistance = 900.0f;
			data.MovingShadowDistance = 1200.0f;
			data.MovingShadowOnlyOnScreen = true;
			data.MinScreenPixels = 4.0f;
			// 薄い物（ケーブルなど）の影は、近くで見ると消えたのが分かるので、「標準」では残す（「低」だけ省く）。
			// MSAAの標本は4（「高」は8）。縁のなめらかさだけは「高」と少し違う（利用者が決めた値。2026-11-17）。
			data.MsaaSamples = 4;
			// 異方性フィルタは8（「高」は16）。斜めに見た床の、かなり奥でだけ違う（利用者の指示で設定にした。2026-11-18）。
			data.Anisotropy = 8;
			// 環境光の遮蔽（SSAO）は、画面のどこでも目に付くので、「高」と同じ（入・12点）。
			break;
		default:
			break;
		}
		return data;
	}

	//----------------------------------------------------------------------------
	//! 段階の表示名を返す。
	//----------------------------------------------------------------------------
	const char* GraphicsSettings::GetQualityLabel(GraphicsQuality quality) noexcept
	{
		switch (quality) {
		case GraphicsQuality::Low: return "低";
		case GraphicsQuality::Standard: return "標準";
		case GraphicsQuality::High: return "高";
		default: return "個別";
		}
	}

	//----------------------------------------------------------------------------
	//! アンチエイリアスの方式の表示名を返す。
	//----------------------------------------------------------------------------
	const char* GraphicsSettings::GetAntiAliasingLabel(AntiAliasingMode mode) noexcept
	{
		switch (mode) {
		case AntiAliasingMode::Fxaa: return "FXAA";
		case AntiAliasingMode::Msaa: return "MSAA";
		default: return "なし";
		}
	}

	//----------------------------------------------------------------------------
	//! テクスチャの品質の表示名を返す。
	//----------------------------------------------------------------------------
	const char* GraphicsSettings::GetTextureQualityLabel(TextureQuality quality) noexcept
	{
		switch (quality) {
		case TextureQuality::Low: return "低";
		case TextureQuality::Medium: return "中";
		default: return "高";
		}
	}

	//----------------------------------------------------------------------------
	//! 画面への出し方を変える。
	//! @detail 変えると、次のフレームの初めに Game が窓と画面の独占を合わせる。
	//----------------------------------------------------------------------------
	void GraphicsSettings::SetDisplayMode(DisplayMode mode) noexcept
	{
		if (mode == DisplayMode::Windowed || mode == DisplayMode::Borderless || mode == DisplayMode::Fullscreen) {
			m_displayMode = mode;
		}
	}

	//----------------------------------------------------------------------------
	//! 窓の時のクライアント領域の大きさを決める。
	//! @detail 0×0なら自動（1280×720 × 表示倍率）。範囲の外の大きさも自動にする。
	//----------------------------------------------------------------------------
	void GraphicsSettings::SetWindowSize(std::uint32_t width, std::uint32_t height) noexcept
	{
		// 0（自動）か、窓の最小（640×360）から 8K までの大きさ。範囲の外なら自動にする。
		constexpr std::uint32_t MinimumWidth = 640;
		constexpr std::uint32_t MinimumHeight = 360;
		constexpr std::uint32_t MaximumSize = 7680;
		if (width < MinimumWidth || height < MinimumHeight || width > MaximumSize || height > MaximumSize) {
			width = 0;
			height = 0;
		}
		m_windowWidth = width;
		m_windowHeight = height;
	}

	//----------------------------------------------------------------------------
	//! コマを進める速さを決める。
	//! @detail 垂直同期が入なら画面のリフレッシュレートに合わせ、切なら上限（毎秒のコマ。0なら上限なし）まで進める。
	//! 上限は FrameRateLimit が受け付ける範囲へ収める。
	//----------------------------------------------------------------------------
	void GraphicsSettings::SetFrameRate(bool vsyncEnabled, int frameRateCap) noexcept
	{
		m_isVSyncEnabled = vsyncEnabled;
		// 0（上限なし）か、FrameRateLimit が受け付ける範囲。
		m_frameRateCap = frameRateCap <= 0 ? 0 : (std::clamp)(frameRateCap, FrameRateLimit::MinimumFps, FrameRateLimit::MaximumFps);
	}

	//----------------------------------------------------------------------------
	//! コマを進める速さを、FrameRateLimit へ渡す。
	//! @detail 起動引数 `--fps`・`--perf` の時は、呼ぶ側が渡さない。
	//----------------------------------------------------------------------------
	void GraphicsSettings::ApplyFrameRateLimit() const noexcept
	{
		if (m_isVSyncEnabled) {
			FrameRateLimit::SetMatchDisplay();
		}
		else if (m_frameRateCap > 0) {
			FrameRateLimit::SetFixed(m_frameRateCap);
		}
		else {
			FrameRateLimit::SetUnlimited();
		}
	}

	//----------------------------------------------------------------------------
	//! 画面への出し方の表示名を返す。
	//----------------------------------------------------------------------------
	const char* GraphicsSettings::GetDisplayModeLabel(DisplayMode mode) noexcept
	{
		switch (mode) {
		case DisplayMode::Windowed: return "窓";
		case DisplayMode::Fullscreen: return "フルスクリーン";
		default: return "仮想フルスクリーン";
		}
	}

	//----------------------------------------------------------------------------
	//! 設定ファイルの場所を返す。
	//----------------------------------------------------------------------------
	const char* GraphicsSettings::GetFilePath() noexcept
	{
		return SettingsFilePath;
	}

	//----------------------------------------------------------------------------
	//! 範囲の外の値を収める。
	//! @detail 大きさ・数は使える値へ、距離・画素数・明かりの数は範囲へ、知らない方式・品質は決まった値へ直す。
	//----------------------------------------------------------------------------
	GraphicsSettingsData GraphicsSettings::Sanitize(GraphicsSettingsData data) noexcept
	{
		data.ShadowMapSize = SnapSize(data.ShadowMapSize, 1024, 4096);
		data.ShadowFilterTaps = SnapTaps(data.ShadowFilterTaps, true);
		data.ShadowFilterFadeDistance = (std::max)(data.ShadowFilterFadeDistance, 0.0f);
		data.LocalShadowMapSize = SnapSize(data.LocalShadowMapSize, 256, 1024);
		data.LocalShadowFilterTaps = SnapTaps(data.LocalShadowFilterTaps, false);
		data.MovingShadowDistance = (std::max)(data.MovingShadowDistance, 0.0f);
		data.MinScreenPixels = std::clamp(data.MinScreenPixels, 0.0f, 64.0f);
		data.MaxLocalLights = std::clamp(data.MaxLocalLights, 1, 32);
		data.ReflectionProbeSize = SnapSize(data.ReflectionProbeSize, 64, 256);
		if (data.AntiAliasing != AntiAliasingMode::Off && data.AntiAliasing != AntiAliasingMode::Fxaa &&
			data.AntiAliasing != AntiAliasingMode::Msaa) {
			data.AntiAliasing = AntiAliasingMode::Off;
		}
		data.MsaaSamples = SnapMsaaSamples(data.MsaaSamples);
		if (data.Texture != TextureQuality::Low && data.Texture != TextureQuality::Medium && data.Texture != TextureQuality::High) {
			data.Texture = TextureQuality::High;
		}
		// 6・8・12・16のうち、指定を超えない一番大きい物（6より小さければ6）。
		data.AmbientOcclusionSamples = data.AmbientOcclusionSamples >= 16 ? 16 : data.AmbientOcclusionSamples >= 12 ? 12 :
			data.AmbientOcclusionSamples >= 8 ? 8 : 6;
		// 1〜16の2のべきのうち、指定を超えない一番大きい物（0は1）。
		data.Anisotropy = data.Anisotropy >= 16 ? 16 : data.Anisotropy >= 8 ? 8 : data.Anisotropy >= 4 ? 4 : data.Anisotropy >= 2 ? 2 : 1;
		return data;
	}

	//----------------------------------------------------------------------------
	//! 段階を選ぶ（その段階の値へ全部そろえる）。
	//! @detail Customを渡した時は、今の値のまま「個別」にする（版は増やさない）。値か段階が変わった時だけ版を増やす。
	//----------------------------------------------------------------------------
	void GraphicsSettings::SetQuality(GraphicsQuality quality)
	{
		if (quality == GraphicsQuality::Custom) {
			m_quality = GraphicsQuality::Custom;
			return;
		}
		const GraphicsSettingsData preset = MakePreset(quality);
		if (m_quality == quality && m_data == preset) {
			return;
		}
		m_quality = quality;
		m_data = preset;
		++m_version;
	}

	//----------------------------------------------------------------------------
	//! 値を1項目ずつ変えた時に呼ぶ。範囲の外の値は収める。
	//! @detail 収めた値がどれかの段階と同じならその段階、どれとも違えば「個別」になる。値か段階が変わった時だけ版を増やす。
	//----------------------------------------------------------------------------
	void GraphicsSettings::Set(const GraphicsSettingsData& data)
	{
		const GraphicsSettingsData sanitized = Sanitize(data);
		// どれかの段階と同じ値なら、その段階として扱う。
		GraphicsQuality quality = GraphicsQuality::Custom;
		for (const GraphicsQuality candidate : { GraphicsQuality::High, GraphicsQuality::Standard, GraphicsQuality::Low }) {
			if (sanitized == MakePreset(candidate)) {
				quality = candidate;
				break;
			}
		}
		if (sanitized == m_data && quality == m_quality) {
			return;
		}
		m_data = sanitized;
		m_quality = quality;
		++m_version;
	}

	//----------------------------------------------------------------------------
	//! 設定ファイルを読む。
	//! @detail 設定ファイルは実行フォルダの `Settings/Graphics.json`。素材（Assets）とは分ける（遊ぶ人ごとの設定なので）。
	//! 読めない・無い時は「標準」のままfalse。知らない項目は読み飛ばし、無い項目は段階の値を使う。
	//----------------------------------------------------------------------------
	bool GraphicsSettings::Load()
	{
		std::ifstream file(SettingsFilePath, std::ios::binary);
		if (!file) {
			return false;
		}
		std::stringstream buffer;
		buffer << file.rdbuf();
		std::string text = buffer.str();
		// 先頭のBOMは読み飛ばす。
		if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF &&
			static_cast<unsigned char>(text[1]) == 0xBB && static_cast<unsigned char>(text[2]) == 0xBF) {
			text.erase(0, 3);
		}
		const nlohmann::json root = nlohmann::json::parse(text, nullptr, false);
		if (!root.is_object()) {
			LogError(std::string(SettingsFilePath) + " を読めませんでした（JSONの形が正しくありません）。描画設定は「標準」のままにします。");
			return false;
		}
		// 段階を土台にして、書いてある項目だけを上書きする。
		GraphicsQuality quality = GraphicsQuality::Standard;
		// 文字列でない値（手で書き換えて数にした、など）は読み飛ばす。型を確かめずに読むと、例外で起動できなくなる。
		const auto qualityValue = root.find("quality");
		const std::string qualityText = qualityValue != root.end() && qualityValue->is_string()
			? qualityValue->get<std::string>() : std::string("standard");
		for (const GraphicsQuality candidate : { GraphicsQuality::Low, GraphicsQuality::Standard, GraphicsQuality::High }) {
			if (qualityText == QualityKey(candidate)) {
				quality = candidate;
			}
		}
		GraphicsSettingsData data = MakePreset(quality);
		// 画面への出し方。書いていない・知らない文字列なら、初期値（仮想フルスクリーン）。
		DisplayMode displayMode = DisplayMode::Borderless;
		const auto displayValue = root.find("displayMode");
		if (displayValue != root.end() && displayValue->is_string()) {
			const std::string text = displayValue->get<std::string>();
			for (const DisplayMode mode : { DisplayMode::Windowed, DisplayMode::Borderless, DisplayMode::Fullscreen }) {
				if (text == DisplayModeKey(mode)) {
					displayMode = mode;
				}
			}
		}
		m_displayMode = displayMode;
		// 窓の大きさ。"1600x900" の形。書いていない・"auto"・読めない値なら自動。
		std::uint32_t windowWidth = 0;
		std::uint32_t windowHeight = 0;
		const auto windowSize = root.find("windowSize");
		if (windowSize != root.end() && windowSize->is_string()) {
			unsigned int width = 0;
			unsigned int height = 0;
			if (sscanf_s(windowSize->get<std::string>().c_str(), "%ux%u", &width, &height) == 2) {
				windowWidth = width;
				windowHeight = height;
			}
		}
		SetWindowSize(windowWidth, windowHeight);
		// コマを進める速さ。書いていない・型の違う値なら、初めの値（垂直同期・上限なし）。
		bool vsyncEnabled = true;
		int frameRateCap = 0;
		const auto vsyncValue = root.find("vsync");
		if (vsyncValue != root.end() && vsyncValue->is_boolean()) {
			vsyncEnabled = vsyncValue->get<bool>();
		}
		const auto capValue = root.find("frameRateCap");
		if (capValue != root.end() && capValue->is_number_integer()) {
			frameRateCap = capValue->get<int>();
		}
		SetFrameRate(vsyncEnabled, frameRateCap);
		const auto values = root.find("values");
		if (values != root.end() && values->is_object()) {
			const auto readUnsigned = [&](const char* key, std::uint32_t& target) {
				const auto found = values->find(key);
				if (found != values->end() && found->is_number_unsigned()) {
					target = found->get<std::uint32_t>();
				}
			};
			const auto readInt = [&](const char* key, int& target) {
				const auto found = values->find(key);
				if (found != values->end() && found->is_number_integer()) {
					target = found->get<int>();
				}
			};
			const auto readFloat = [&](const char* key, float& target) {
				const auto found = values->find(key);
				if (found != values->end() && found->is_number()) {
					target = found->get<float>();
				}
			};
			const auto readBool = [&](const char* key, bool& target) {
				const auto found = values->find(key);
				if (found != values->end() && found->is_boolean()) {
					target = found->get<bool>();
				}
			};
			readUnsigned("shadowMapSize", data.ShadowMapSize);
			readInt("shadowFilterTaps", data.ShadowFilterTaps);
			readFloat("shadowFilterFadeDistance", data.ShadowFilterFadeDistance);
			readBool("localShadowsEnabled", data.LocalShadowsEnabled);
			readUnsigned("localShadowMapSize", data.LocalShadowMapSize);
			readInt("localShadowFilterTaps", data.LocalShadowFilterTaps);
			readFloat("movingShadowDistance", data.MovingShadowDistance);
			readBool("movingShadowOnlyOnScreen", data.MovingShadowOnlyOnScreen);
			readFloat("minScreenPixels", data.MinScreenPixels);
			readBool("thinObjectsCastShadow", data.ThinObjectsCastShadow);
			readInt("maxLocalLights", data.MaxLocalLights);
			readBool("hdrCompactFormat", data.HdrCompactFormat);
			// テクスチャの品質は文字列で書く。無い時は、前の形（法線の画像の入り切り normalMapsEnabled）を読み、切なら「低」にする。
			const auto textureQuality = values->find("textureQuality");
			if (textureQuality != values->end() && textureQuality->is_string()) {
				const std::string text = textureQuality->get<std::string>();
				for (const TextureQuality quality : { TextureQuality::Low, TextureQuality::Medium, TextureQuality::High }) {
					if (text == TextureQualityKey(quality)) {
						data.Texture = quality;
					}
				}
			}
			else {
				bool normalMapsEnabled = data.AreNormalMapsEnabled();
				readBool("normalMapsEnabled", normalMapsEnabled);
				if (!normalMapsEnabled) {
					data.Texture = TextureQuality::Low;
				}
			}
			readUnsigned("anisotropy", data.Anisotropy);
			readBool("reflectionProbesEnabled", data.ReflectionProbesEnabled);
			readUnsigned("reflectionProbeSize", data.ReflectionProbeSize);
			// 方式は文字列で書く。知らない文字列・文字列でない値は読み飛ばす（段階の値のまま）。
			const auto antiAliasing = values->find("antiAliasing");
			if (antiAliasing != values->end() && antiAliasing->is_string()) {
				const std::string text = antiAliasing->get<std::string>();
				for (const AntiAliasingMode mode : { AntiAliasingMode::Off, AntiAliasingMode::Fxaa, AntiAliasingMode::Msaa }) {
					if (text == AntiAliasingKey(mode)) {
						data.AntiAliasing = mode;
					}
				}
			}
			readUnsigned("msaaSamples", data.MsaaSamples);
			readBool("ambientOcclusionEnabled", data.AmbientOcclusionEnabled);
			readInt("ambientOcclusionSamples", data.AmbientOcclusionSamples);
			readBool("bloomEnabled", data.BloomEnabled);
		}
		Set(data);
		return true;
	}

	//----------------------------------------------------------------------------
	//! 設定ファイルへ書く。
	//! @detail 段階・画面への出し方・窓の大きさ・コマを進める速さと、全部の値を書く。フォルダが無ければ作る。
	//----------------------------------------------------------------------------
	bool GraphicsSettings::Save() const
	{
		nlohmann::ordered_json values;
		values["shadowMapSize"] = m_data.ShadowMapSize;
		values["shadowFilterTaps"] = m_data.ShadowFilterTaps;
		values["shadowFilterFadeDistance"] = m_data.ShadowFilterFadeDistance;
		values["localShadowsEnabled"] = m_data.LocalShadowsEnabled;
		values["localShadowMapSize"] = m_data.LocalShadowMapSize;
		values["localShadowFilterTaps"] = m_data.LocalShadowFilterTaps;
		values["movingShadowDistance"] = m_data.MovingShadowDistance;
		values["movingShadowOnlyOnScreen"] = m_data.MovingShadowOnlyOnScreen;
		values["minScreenPixels"] = m_data.MinScreenPixels;
		values["thinObjectsCastShadow"] = m_data.ThinObjectsCastShadow;
		values["maxLocalLights"] = m_data.MaxLocalLights;
		values["hdrCompactFormat"] = m_data.HdrCompactFormat;
		values["textureQuality"] = TextureQualityKey(m_data.Texture);
		values["anisotropy"] = m_data.Anisotropy;
		values["reflectionProbesEnabled"] = m_data.ReflectionProbesEnabled;
		values["reflectionProbeSize"] = m_data.ReflectionProbeSize;
		values["antiAliasing"] = AntiAliasingKey(m_data.AntiAliasing);
		values["msaaSamples"] = m_data.MsaaSamples;
		values["ambientOcclusionEnabled"] = m_data.AmbientOcclusionEnabled;
		values["ambientOcclusionSamples"] = m_data.AmbientOcclusionSamples;
		values["bloomEnabled"] = m_data.BloomEnabled;
		nlohmann::ordered_json root;
		root["version"] = 1;
		root["displayMode"] = DisplayModeKey(m_displayMode);
		root["windowSize"] = m_windowWidth > 0 && m_windowHeight > 0
			? std::to_string(m_windowWidth) + "x" + std::to_string(m_windowHeight) : std::string("auto");
		root["vsync"] = m_isVSyncEnabled;
		root["frameRateCap"] = m_frameRateCap;
		// 「個別」の時は、近い段階を土台として書かず、全部の値を書く（読む時は「標準」を土台に、全項目を上書きする）。
		root["quality"] = m_quality == GraphicsQuality::Custom ? "standard" : QualityKey(m_quality);
		root["values"] = values;

		std::error_code error;
		std::filesystem::create_directories(std::filesystem::path(SettingsFilePath).parent_path(), error);
		std::ofstream file(SettingsFilePath, std::ios::binary | std::ios::trunc);
		if (!file) {
			LogError(std::string(SettingsFilePath) + " へ書き込めませんでした。");
			return false;
		}
		file << root.dump(1, '\t') << "\n";
		return static_cast<bool>(file);
	}

	//----------------------------------------------------------------------------
	//! 今の値の説明を作る。
	//! @detail `--perf` の結果ファイルへ、測った時の条件として書く。
	//----------------------------------------------------------------------------
	std::string GraphicsSettings::Describe() const
	{
		// アンチエイリアスは「MSAA 4x」のように、標本の数も書く（FXAA・なしは、方式の名前だけ）。
		char antiAliasing[32];
		if (m_data.AntiAliasing == AntiAliasingMode::Msaa) {
			std::snprintf(antiAliasing, sizeof(antiAliasing), "MSAA %ux", m_data.MsaaSamples);
		}
		else {
			std::snprintf(antiAliasing, sizeof(antiAliasing), "%s", GetAntiAliasingLabel(m_data.AntiAliasing));
		}
		char occlusion[48];
		if (m_data.AmbientOcclusionEnabled) {
			std::snprintf(occlusion, sizeof(occlusion), "あり（%d 点）", m_data.AmbientOcclusionSamples);
		}
		else {
			std::snprintf(occlusion, sizeof(occlusion), "なし");
		}
		char buffer[1280];
		std::snprintf(buffer, sizeof(buffer),
			"描画設定「%s」: 影の地図 %u（ならす数 %d、%.0f より遠くは1）/ 照明の影 %s・地図 %u（ならす数 %d）/ "
			"人物の影を描き足す明かり：距離 %.0f まで・%s / %.0f 画素より小さい物は描かない / 薄い物の影 %s / 明かりの上限 %d / 描く途中の画像 %s / テクスチャの品質 %s（法線の画像 %s）/ 異方性 %ux / 反射のプローブ %s（一辺 %u）/ アンチエイリアス %s / 環境光の遮蔽（SSAO） %s / 光のにじみ（ブルーム） %s",
			GetQualityLabel(m_quality), m_data.ShadowMapSize, m_data.ShadowFilterTaps,
			static_cast<double>(m_data.ShadowFilterFadeDistance),
			m_data.LocalShadowsEnabled ? "あり" : "なし", m_data.LocalShadowMapSize, m_data.LocalShadowFilterTaps,
			static_cast<double>(m_data.MovingShadowDistance),
			m_data.MovingShadowOnlyOnScreen ? "画面に映る物だけ" : "全部",
			static_cast<double>(m_data.MinScreenPixels),
			m_data.ThinObjectsCastShadow ? "あり" : "なし", m_data.MaxLocalLights,
			m_data.HdrCompactFormat ? "R11G11B10" : "R16G16B16A16",
			GetTextureQualityLabel(m_data.Texture), m_data.AreNormalMapsEnabled() ? "あり" : "なし", m_data.Anisotropy,
			m_data.ReflectionProbesEnabled ? "あり" : "なし", m_data.ReflectionProbeSize, antiAliasing, occlusion,
			m_data.BloomEnabled ? "あり" : "なし");
		return buffer;
	}
} // namespace Engine
