//! @file GameUI.h
//! @brief ゲーム画面へ重ねて描くゲームUIの登録・描画と、その字体を受け持つGameUI

#pragma once

#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

#include "../../../Library/Imgui/imgui.h"

namespace Engine {
	//! GameUIへ登録した関数のID。
	//! @detail 0は登録失敗・未登録を表し、有効なIDには使用しない。
	using GameUIFunctionId = std::uint64_t;
	//! 登録失敗・未登録を表すID。
	inline constexpr GameUIFunctionId InvalidGameUIFunctionId = 0;

	//! ゲームUIの登録と描画、その字体を受け持つ。
	//! @detail ゲームUIは、ゲーム画面へ重ねて描く物（タイトル画面・照準・隠れる案内・Enemyの頭上の印・結果の表示など）。
	//! Releaseでも描く。デバッグ用の表示（シーンエディタ）はDebugUIが受け持つ。
	//! ImGuiの初期化と1フレームの流れはImGuiSystemが持ち、その中から呼ばれる。
	class GameUI {
		//! 登録した関数1つ分。
		struct FunctionEntry {
			GameUIFunctionId Id = InvalidGameUIFunctionId;	//!< 解除に使うID
			std::function<void()> Function;					//!< 描く関数
			bool IsActive = false;							//!< falseなら解除の印が付いている（次に消す）
		};

		static std::vector<FunctionEntry> m_functions;		//!< 登録した関数（登録順）
		static GameUIFunctionId m_nextFunctionId;			//!< 次に渡すID
		static std::function<void()> m_topLayer;			//!< 登録した関数を全部描いた後に呼ぶ関数
		static ImFont* m_instructionFont;					//!< 操作案内用の28px日本語Font
		static ImFont* m_menuFont;							//!< メニューの字に使う太字の日本語Font

		//  解除の印が付いた登録を消す。
		static void RemoveInactiveFunctions();
	public:
		//  ゲームUIの字体を、文字の画像（ImFontAtlas）へ足す。
		//! @param [in,out] atlas          字体を足す文字の画像
		//! @param [in]     baseConfig     字の作り方（拡大の細かさ）
		//! @param [in]     japaneseRanges 操作案内に作る日本語の字の範囲（関数を出ても残る所に置いた物）
		//! @param [in]     menuCharacters 設定画面などのメニューの字（太字）に使う文字（UTF-8。同じ字が何度あってもよい）
		static void AddFonts(ImFontAtlas& atlas, const ImFontConfig& baseConfig, const ImWchar* japaneseRanges,
			const char* menuCharacters);

		//  読めなかった字体を、既定Fontで埋める。
		//! @param [in] defaultFont ImGuiの既定Font
		static void FillMissingFonts(ImFont* defaultFont) noexcept;

		//  ゲーム画面へ重ねて描く関数を登録し、解除に使う一意なIDを返す。
		//! @param [in] function 描く関数。Debugビルドでシーンエディタを出している間は描かない
		//! @return 解除に使うID。空の関数を渡した時・IDを使い切った時はInvalidGameUIFunctionId
		static GameUIFunctionId Register(std::function<void()> function);

		//  登録済みの関数を解除する。
		//! @param [in] id Registerが返したID。InvalidGameUIFunctionIdなら何もしない
		static void Unregister(GameUIFunctionId id) noexcept;

		//  登録された関数を、登録順に呼ぶ。
		static void Render();

		//! 登録した関数を全部描いた後に呼ぶ関数を決める。1 つだけ持つ。
		//! @detail シーンの切り替えの暗転など、どの絵よりも上に重ねる物に使う。
		//! @param [in] function 呼ぶ関数。空の関数を渡すと外す
		static void SetTopLayer(std::function<void()> function) { m_topLayer = std::move(function); }

		//  描かないフレームに呼ぶ。Sceneの作り直しで解除された登録を溜めない。
		static void SkipFrame();

		//  登録と字体を全部手放す（ImGuiSystemの終了時）。
		static void Clear() noexcept;

		//! 操作案内用の28px日本語Fontを返す。
		//! @return 操作案内用のFont。読めなかった時は既定Font（FillMissingFontsの後）
		static ImFont* GetInstructionFont() noexcept { return m_instructionFont; }

		//! 設定画面などのメニューの字に使う、太字の日本語Font（メイリオの太字）を返す。
		//! @detail 1080p で描く大きさに合わせて作ってある。
		//! @return メニューのFont。読めなかった時は、操作案内のFontで埋める（FillMissingFontsの後はnullptrにはならない）
		static ImFont* GetMenuFont() noexcept { return m_menuFont; }

		//  text（UTF-8）の字のうち、fontが持っていない字の数を返す。
		//! @param [in] font 調べるFont
		//! @param [in] text 調べる文字列（UTF-8）
		//! @return 持っていない字の数（持っていない字は、画面では「?」などの代わりの字になる）。fontかtextがnullptrなら0
		static int CountMissingGlyphs(const ImFont* font, const char* text) noexcept;
	};
} // namespace Engine
