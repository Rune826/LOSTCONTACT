//! @file GameUI.cpp
//! @brief GameUIの実装

#include "GameUI.h"

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <string>
#include <system_error>
#include <utility>

#include "../Debug/Debug.h"
#include "../../../Library/Imgui/imgui_internal.h"

namespace Engine {
	namespace {
		//! 操作案内の字体（メイリオ）。
		constexpr const char* JapaneseFontPath = "C:\\Windows\\Fonts\\meiryo.ttc";
		//! メニュー（設定画面など）の字体（メイリオの太字）。無ければメイリオで作る。
		constexpr const char* MenuFontPath = "C:\\Windows\\Fonts\\meiryob.ttc";
		//! メニューの字の画像に作る大きさ。これより小さい字は縮めて描く。
		//! @detail 1080p で一番大きく描く字（設定画面の項目名）と同じにして、拡大して描かないようにする
		//! （28px の操作案内のFontを拡大していた時は、線が細くぼやけて見えた）。
		constexpr float MenuFontSize = 36.0f;
	}

	// -----------------------------------------------------------------------------
	// スタティックメンバ変数の初期化
	// -----------------------------------------------------------------------------
	std::vector<GameUI::FunctionEntry> GameUI::m_functions;
	GameUIFunctionId GameUI::m_nextFunctionId = 1;
	std::function<void()> GameUI::m_topLayer;
	ImFont* GameUI::m_instructionFont = nullptr;
	ImFont* GameUI::m_menuFont = nullptr;

	//----------------------------------------------------------------------------
	//! ゲームUIの字体を、文字の画像（ImFontAtlas）へ足す。
	//! @detail ImGuiSystem::Initが、文字の画像を組み立てる前に呼ぶ。
	//! メニューのFontは、英数字・ひらがな・カタカナと、menuCharactersで渡した字だけを持つ（日本語の全部の字を持つと、
	//! 文字の画像の大半を、使わない字が占める）。字体のファイルが無い時は、警告を出して作らない（FillMissingFontsで埋める）。
	//----------------------------------------------------------------------------
	void GameUI::AddFonts(ImFontAtlas& atlas, const ImFontConfig& baseConfig, const ImWchar* japaneseRanges,
		const char* menuCharacters)
	{
		ImFontConfig cfg = baseConfig;
		m_instructionFont = nullptr;
		m_menuFont = nullptr;
		std::error_code fontError;

		if (std::filesystem::exists(JapaneseFontPath, fontError)) {
			// 操作案内は28pxの専用Fontで、日本語の全部の字を持つ。
			m_instructionFont = atlas.AddFontFromFileTTF(JapaneseFontPath, 28.0f, &cfg, japaneseRanges);

			// メニューの字に作る、英数字・句読点・ひらがな・カタカナの範囲（漢字は渡された字だけ）。
			static const ImWchar baseRanges[] = {
				0x0020, 0x007E,		// 英数字と記号
				0x3000, 0x3002,		// 全角の空白・「、」「。」
				0x300C, 0x300D,		// 「」
				0x3041, 0x3096,		// ひらがな
				0x30A1, 0x30FC,		// カタカナと「・」「ー」
				0xFF01, 0xFF01,		// ！
				0xFF1F, 0xFF1F,		// ？
				0,
			};
			// メニューの太字。英数字・ひらがな・カタカナと、渡された字だけを作る（字の画像を大きくしない）。
			// 解像度の「×」・視野角の「°」のため、Latin-1 の記号も入れる。
			static const ImWchar menuExtraRanges[] = { 0x00A0, 0x00FF, 0 };
			// 字の範囲は、文字の画像を組み立てるまでImGuiが参照するので、関数を出ても残る所へ置く。
			static ImVector<ImWchar> menuRanges;
			menuRanges.clear();
			ImFontGlyphRangesBuilder menuBuilder;
			menuBuilder.AddRanges(baseRanges);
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
	}

	//----------------------------------------------------------------------------
	//! 読めなかった字体を、既定Fontで埋める。
	//! @detail ImGuiSystem::Initが、既定Fontを決めた後に呼ぶ。メニューのFontは、操作案内のFontで埋める。
	//----------------------------------------------------------------------------
	void GameUI::FillMissingFonts(ImFont* defaultFont) noexcept
	{
		if (!m_instructionFont) {
			m_instructionFont = defaultFont;
		}
		if (!m_menuFont) {
			m_menuFont = m_instructionFont;
		}
	}

	//----------------------------------------------------------------------------
	//! ゲーム画面へ重ねて描く関数を登録し、解除に使う一意なIDを返す。
	//----------------------------------------------------------------------------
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

	//----------------------------------------------------------------------------
	//! 登録済みの関数を解除する。
	//! @detail 描画中の解除でも走査を壊さない。ImGuiSystemの終了後に呼ばれても何もしない。
	//----------------------------------------------------------------------------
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

	//----------------------------------------------------------------------------
	//! 登録された関数を、登録順に呼ぶ。
	//! @detail ImGuiのフレームの中でImGuiSystemが呼ぶ。描画中に足された登録は次のフレームから描く。
	//! 最後に、一番上に重ねる関数を呼び、解除された登録を消す。
	//----------------------------------------------------------------------------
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

	//----------------------------------------------------------------------------
	//! 描かないフレームに呼ぶ。Sceneの作り直しで解除された登録を溜めない。
	//----------------------------------------------------------------------------
	void GameUI::SkipFrame()
	{
		RemoveInactiveFunctions();
	}

	//----------------------------------------------------------------------------
	//! 登録と字体を全部手放す（ImGuiSystemの終了時）。
	//----------------------------------------------------------------------------
	void GameUI::Clear() noexcept
	{
		// Sceneより先に終了しても、破棄済みComponentを次回参照しないよう登録を消す。
		m_functions.clear();
		m_topLayer = {};
		m_instructionFont = nullptr;
		m_menuFont = nullptr;
	}

	//----------------------------------------------------------------------------
	//! text（UTF-8）の字のうち、fontが持っていない字の数を返す。
	//! @detail メニューのFontは字を絞っているので、出す文言が全部入っているかを、これで確かめる。
	//----------------------------------------------------------------------------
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

	//----------------------------------------------------------------------------
	//! 解除の印が付いた登録を消す。
	//----------------------------------------------------------------------------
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
