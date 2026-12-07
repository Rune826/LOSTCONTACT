#include "GameUI.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <utility>

#include "../Debug/Debug.h"
#include "../../../Library/Imgui/imgui_internal.h"

namespace Engine {
	namespace {
		// 大見出しと操作案内の字体（メイリオ）。
		constexpr const char* JapaneseFontPath = "C:\\Windows\\Fonts\\meiryo.ttc";
		// 倒れた時の見出しのホラー調の字体（SIL Open Font License。許諾文は同じ場所のNosifer-OFL.txt）。
		constexpr const char* HorrorFontPath = "Assets/Fonts/Nosifer-Regular.ttf";
		// 字の画像に作る大きさ。画面へはこれ以下に縮めて描く（拡大するとぼやける）。
		constexpr float HorrorFontSize = 176.0f;
		// メニュー（設定画面など）の字体（メイリオの太字）。無ければメイリオで作る。
		constexpr const char* MenuFontPath = "C:\\Windows\\Fonts\\meiryob.ttc";
		// 字の画像に作る大きさ。1080p で一番大きく描く字（設定画面の項目名）と同じにして、拡大して描かないようにする
		// （28px の操作案内のFontを拡大していた時は、線が細くぼやけて見えた）。これより小さい字は縮めて描く。
		constexpr float MenuFontSize = 36.0f;

		// 字体のファイルとして読めそうか（TrueType・OpenTypeの見出しがあり、表の一覧と、どの表もファイルの中に収まっているか）。
		// ImGuiは、字体でない中身を渡されると、Debugでは表明で止まり、Releaseでは文字の画像を組み立てられない。途中で切れた
		// ファイルは、表を読む時にファイルの外を読む。配った先でファイルが壊れていても代わりのFontで続けられるよう、渡す前に確かめる。
		bool IsUsableFontFile(const char* path)
		{
			std::ifstream file(path, std::ios::binary | std::ios::ate);
			if (!file) {
				return false;
			}
			const std::uint64_t size = static_cast<std::uint64_t>(file.tellg());
			constexpr std::uint64_t HeaderSize = 12;
			constexpr std::uint64_t RecordSize = 16;
			unsigned char header[HeaderSize];
			file.seekg(0);
			if (size < HeaderSize || !file.read(reinterpret_cast<char*>(header), HeaderSize)) {
				return false;
			}
			const auto readBig32 = [](const unsigned char* bytes) {
				return (static_cast<std::uint32_t>(bytes[0]) << 24) | (static_cast<std::uint32_t>(bytes[1]) << 16) |
					(static_cast<std::uint32_t>(bytes[2]) << 8) | static_cast<std::uint32_t>(bytes[3]);
			};
			// 0x00010000（TrueType）・'OTTO'（OpenType）・'true'（古いMacのTrueType）。
			const std::uint32_t tag = readBig32(header);
			if (tag != 0x00010000u && tag != 0x4F54544Fu && tag != 0x74727565u) {
				return false;
			}
			const std::uint64_t tableCount = (static_cast<std::uint64_t>(header[4]) << 8) | header[5];
			if (tableCount == 0 || HeaderSize + tableCount * RecordSize > size) {
				return false;
			}
			for (std::uint64_t index = 0; index < tableCount; ++index) {
				// 表の一覧の1件：名前・検査の値・ファイルの先頭からの位置・長さ（各4バイト）。
				unsigned char record[RecordSize];
				if (!file.read(reinterpret_cast<char*>(record), RecordSize)) {
					return false;
				}
				const std::uint64_t offset = readBig32(record + 8);
				const std::uint64_t length = readBig32(record + 12);
				if (offset > size || length > size - offset) {
					return false;
				}
			}
			return true;
		}
	}

	// -----------------------------------------------------------------------------
	// スタティックメンバ変数の初期化
	// -----------------------------------------------------------------------------
	std::vector<GameUI::FunctionEntry> GameUI::m_functions;
	GameUIFunctionId GameUI::m_nextFunctionId = 1;
	std::function<void()> GameUI::m_topLayer;
	ImFont* GameUI::m_titleFont = nullptr;
	ImFont* GameUI::m_instructionFont = nullptr;
	ImFont* GameUI::m_horrorFont = nullptr;
	ImFont* GameUI::m_menuFont = nullptr;

	void GameUI::AddFonts(ImFontAtlas& atlas, const ImFontConfig& baseConfig, const ImWchar* japaneseRanges,
		const char* titleCharacters, const char* horrorCharacters, const char* menuCharacters)
	{
		ImFontConfig cfg = baseConfig;
		m_titleFont = nullptr;
		m_instructionFont = nullptr;
		m_horrorFont = nullptr;
		m_menuFont = nullptr;
		std::error_code fontError;

		if (std::filesystem::exists(JapaneseFontPath, fontError)) {
			// 大見出しは、拡大描画ではなく専用サイズで鮮明に表示する。
			// 今まで：64pxでも日本語の全部の字（約3,000字）を作っていた。大見出しに出すのは数文字なのに、文字の画像の大半を占めていた。
			// 変更後：英数字・句読点・ひらがな・カタカナと、呼び出し側が渡した字だけを作る（同じ字の絵は、今までと1画素も変わらない）。
			static const ImWchar titleBaseRanges[] = {
				0x0020, 0x007E,		// 英数字と記号
				0x3000, 0x3002,		// 全角の空白・「、」「。」
				0x300C, 0x300D,		// 「」
				0x3041, 0x3096,		// ひらがな
				0x30A1, 0x30FC,		// カタカナと「・」「ー」
				0xFF01, 0xFF01,		// ！
				0xFF1F, 0xFF1F,		// ？
				0,
			};
			// 字の範囲は、文字の画像を組み立てるまでImGuiが参照するので、関数を出ても残る所へ置く。
			static ImVector<ImWchar> titleRanges;
			titleRanges.clear();
			ImFontGlyphRangesBuilder titleBuilder;
			titleBuilder.AddRanges(titleBaseRanges);
			if (titleCharacters) {
				titleBuilder.AddText(titleCharacters);
			}
			titleBuilder.BuildRanges(&titleRanges);
			m_titleFont = atlas.AddFontFromFileTTF(JapaneseFontPath, 64.0f, &cfg, titleRanges.Data);

			// 操作案内は大見出しより小さい専用Fontで、情報の優先度を見分けやすくする。
			m_instructionFont = atlas.AddFontFromFileTTF(JapaneseFontPath, 28.0f, &cfg, japaneseRanges);

			// メニューの太字。大見出しと同じく、英数字・ひらがな・カタカナと、渡された字だけを作る（字の画像を大きくしない）。
			// 解像度の「×」・視野角の「°」のため、Latin-1 の記号も入れる。
			static const ImWchar menuExtraRanges[] = { 0x00A0, 0x00FF, 0 };
			static ImVector<ImWchar> menuRanges;
			menuRanges.clear();
			ImFontGlyphRangesBuilder menuBuilder;
			menuBuilder.AddRanges(titleBaseRanges);
			menuBuilder.AddRanges(menuExtraRanges);
			if (menuCharacters) {
				menuBuilder.AddText(menuCharacters);
			}
			menuBuilder.BuildRanges(&menuRanges);
			const bool hasBoldFile = std::filesystem::exists(MenuFontPath, fontError);
			m_menuFont = atlas.AddFontFromFileTTF(hasBoldFile ? MenuFontPath : JapaneseFontPath, MenuFontSize, &cfg, menuRanges.Data);
			if (!hasBoldFile) {
				LogWarning("メイリオの太字（meiryob.ttc）が無いので、メニューの字はメイリオで表示します。");
			}
		}
		else {
			LogWarning("日本語フォント（meiryo.ttc）が無いので、ImGuiの既定フォントで表示します（日本語は表示できません）。");
		}
		// 倒れた時の見出しのホラー調の字体。出す字（英字）だけを作る（大きくても、字の画像はわずかで済む）。
		const bool hasHorrorFontFile = std::filesystem::exists(HorrorFontPath, fontError);
		if (horrorCharacters && hasHorrorFontFile && IsUsableFontFile(HorrorFontPath)) {
			// 字の範囲は、文字の画像を組み立てるまでImGuiが参照するので、関数を出ても残る所へ置く。
			static ImVector<ImWchar> horrorRanges;
			horrorRanges.clear();
			ImFontGlyphRangesBuilder horrorBuilder;
			horrorBuilder.AddText(horrorCharacters);
			horrorBuilder.BuildRanges(&horrorRanges);
			m_horrorFont = atlas.AddFontFromFileTTF(HorrorFontPath, HorrorFontSize, &cfg, horrorRanges.Data);
		}
		else if (horrorCharacters) {
			LogWarning(std::string("倒れた時の見出しの字体（") + HorrorFontPath +
				(hasHorrorFontFile ? "）が壊れているので、大見出しのFontで代わりに表示します。" : "）が無いので、大見出しのFontで代わりに表示します。"));
		}
	}

	void GameUI::FillMissingFonts(ImFont* defaultFont) noexcept
	{
		if (!m_titleFont) {
			m_titleFont = defaultFont;
		}
		if (!m_instructionFont) {
			m_instructionFont = defaultFont;
		}
		if (!m_menuFont) {
			m_menuFont = m_instructionFont;
		}
	}

	GameUIFunctionId GameUI::Register(std::function<void()> function)
	{
		if (!function) {
			return InvalidGameUIFunctionId;
		}

		// 0は無効IDとして予約し、過去のIDを再利用しない。
		if (m_nextFunctionId == InvalidGameUIFunctionId) {
			return InvalidGameUIFunctionId;
		}

		const GameUIFunctionId id = m_nextFunctionId++;
		m_functions.push_back({ id, std::move(function), true });
		return id;
	}

	void GameUI::Unregister(GameUIFunctionId id) noexcept
	{
		if (id == InvalidGameUIFunctionId) {
			return;
		}

		for (FunctionEntry& entry : m_functions) {
			if (entry.Id == id) {
				// Render中でも安全なよう、その場では要素を消さず無効化だけ行う。
				entry.IsActive = false;
				entry.Function = {};
				return;
			}
		}
	}

	void GameUI::Render()
	{
		// このフレーム開始時点の登録数だけを処理し、描画中の追加は次フレームへ回す。
		const std::size_t functionCount = m_functions.size();
		for (std::size_t index = 0; index < functionCount; ++index) {
			if (!m_functions[index].IsActive || !m_functions[index].Function) {
				continue;
			}

			// Callback中にvectorが再配置されても参照を保持しないよう関数を複製する。
			std::function<void()> function = m_functions[index].Function;
			function();
		}
		// 一番上に重ねる物は、登録した関数の後に描く（同じ前面の描画リストへ描いても、後から描く方が上になる）。
		if (m_topLayer) {
			m_topLayer();
		}
		RemoveInactiveFunctions();
	}

	void GameUI::SkipFrame()
	{
		RemoveInactiveFunctions();
	}

	void GameUI::Clear() noexcept
	{
		// Sceneより先に終了しても、破棄済みComponentを次回参照しないよう登録を消す。
		m_functions.clear();
		m_topLayer = {};
		m_titleFont = nullptr;
		m_instructionFont = nullptr;
		m_horrorFont = nullptr;
		m_menuFont = nullptr;
	}

	int GameUI::CountMissingGlyphs(const ImFont* font, const char* text) noexcept
	{
		if (!font || !text) {
			return 0;
		}
		int missing = 0;
		const char* end = text + std::strlen(text);
		while (text < end) {
			unsigned int character = 0;
			const int length = ImTextCharFromUtf8(&character, text, end);
			if (length <= 0) {
				break;
			}
			text += length;
			// 改行は字として描かない。
			if (character == '\n' || character == '\r') {
				continue;
			}
			if (!font->FindGlyphNoFallback(static_cast<ImWchar>(character))) {
				++missing;
			}
		}
		return missing;
	}

	void GameUI::RemoveInactiveFunctions()
	{
		m_functions.erase(
			std::remove_if(
				m_functions.begin(),
				m_functions.end(),
				[](const FunctionEntry& entry) {
					return !entry.IsActive;
				}),
			m_functions.end());
	}
} // namespace Engine
