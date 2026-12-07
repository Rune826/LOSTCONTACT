#pragma once

#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

#include "../../../Library/Imgui/imgui.h"

namespace Engine {
	// 0は登録失敗・未登録を表し、有効なIDには使用しない。
	using GameUIFunctionId = std::uint64_t;
	inline constexpr GameUIFunctionId InvalidGameUIFunctionId = 0;

	// ゲームUI（ゲーム画面へ重ねて描く物。タイトル画面・照準・隠れる案内・警備兵の頭上の印・結果の表示など）の登録と描画、
	// その字体を受け持つ。Releaseでも描く。デバッグ用の表示（シーンエディタ）はDebugUIが受け持つ。
	// ImGuiの初期化と1フレームの流れはImGuiSystemが持ち、その中から呼ばれる。
	class GameUI {
		struct FunctionEntry {
			GameUIFunctionId Id = InvalidGameUIFunctionId;
			std::function<void()> Function;
			bool IsActive = false;
		};

		static std::vector<FunctionEntry> m_functions;
		static GameUIFunctionId m_nextFunctionId;
		static std::function<void()> m_topLayer;
		static ImFont* m_titleFont;
		static ImFont* m_instructionFont;
		static ImFont* m_horrorFont;
		static ImFont* m_menuFont;

		// 解除の印が付いた登録を消す。
		static void RemoveInactiveFunctions();
	public:
		// ゲームUIの字体を、文字の画像（ImFontAtlas）へ足す。ImGuiSystem::Initが、文字の画像を組み立てる前に呼ぶ。
		// baseConfigは字の作り方（拡大の細かさ）、japaneseRangesは操作案内に作る日本語の字の範囲（関数を出ても残る所に置いた物）。
		// titleCharactersは、大見出し（64px）に使う文字（UTF-8。同じ字が何度あってもよい）。
		// 大見出しのFontは、英数字・ひらがな・カタカナと、ここで渡した字だけを持つ（日本語の全部の字を64pxで持つと、
		// 文字の画像の大半を、使わない字が占める）。漢字を大見出しに使う時は、ここへ渡す文字に入れる。
		// horrorCharactersは、倒れた時の見出し（ホラー調の字体。Assets/Fonts/Nosifer-Regular.ttf）に使う文字（英字）。
		// menuCharactersは、設定画面などのメニューの字（太字）に使う文字（UTF-8）。英数字・ひらがな・カタカナと、ここで渡した字だけを持つ。
		static void AddFonts(ImFontAtlas& atlas, const ImFontConfig& baseConfig, const ImWchar* japaneseRanges,
			const char* titleCharacters, const char* horrorCharacters, const char* menuCharacters);

		// 読めなかった字体を、既定Fontで埋める。ImGuiSystem::Initが、既定Fontを決めた後に呼ぶ。
		static void FillMissingFonts(ImFont* defaultFont) noexcept;

		// ゲーム画面へ重ねて描く関数を登録し、解除に使う一意なIDを返す。
		// Debugビルドでシーンエディタを出している間は描かない。
		static GameUIFunctionId Register(std::function<void()> function);

		// 登録済みの関数を解除する。描画中の解除でも走査を壊さない。ImGuiSystemの終了後に呼ばれても何もしない。
		static void Unregister(GameUIFunctionId id) noexcept;

		// 登録された関数を、登録順に呼ぶ（ImGuiのフレームの中でImGuiSystemが呼ぶ）。
		// 描画中に足された登録は次のフレームから描く。
		static void Render();

		// 登録した関数を全部描いた後に呼ぶ関数（シーンの切り替えの暗転など、どの絵よりも上に重ねる物）を決める。1 つだけ持つ。
		// 空の関数を渡すと外す。
		static void SetTopLayer(std::function<void()> function) { m_topLayer = std::move(function); }

		// 描かないフレームに呼ぶ。Sceneの作り直しで解除された登録を溜めない。
		static void SkipFrame();

		// 登録と字体を全部手放す（ImGuiSystemの終了時）。
		static void Clear() noexcept;

		// 画面中央の大見出しに使う64pxの日本語Fontを返す。
		static ImFont* GetTitleFont() noexcept { return m_titleFont; }

		// 大見出しの下に添える操作案内用の28px日本語Fontを返す。
		static ImFont* GetInstructionFont() noexcept { return m_instructionFont; }

		// 倒れた時の見出し（「GAME OVER」）に使う、血の垂れるホラー調の字体を返す。
		// 字体のファイルが無くて読めなかった時はnullptr（呼び出し側は大見出しのFontで代わりに描く）。
		static ImFont* GetHorrorFont() noexcept { return m_horrorFont; }

		// 設定画面などのメニューの字に使う、太字の日本語Font（メイリオの太字）を返す。1080p で描く大きさに合わせて作ってある。
		// 読めなかった時は、操作案内のFontで埋める（nullptrにはならない）。
		static ImFont* GetMenuFont() noexcept { return m_menuFont; }

		// text（UTF-8）の字のうち、fontが持っていない字の数（持っていない字は、画面では「?」などの代わりの字になる）。
		// 大見出しのFontは字を絞っているので、出す文言が全部入っているかを、これで確かめる。
		static int CountMissingGlyphs(const ImFont* font, const char* text) noexcept;
	};
} // namespace Engine
