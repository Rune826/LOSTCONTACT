#pragma once

namespace Engine {
	// 画面への出し方。窓の形はApplication、フルスクリーンの画面の独占はRendererが受け持つ。
	enum class DisplayMode : int {
		Windowed,	// 窓（枠とタイトルバーがあり、大きさを変えられる）
		Borderless,	// 仮想フルスクリーン（枠の無い窓で画面全体を覆う。画面は独占しないので、ほかのアプリへすぐ切り替えられる）
		Fullscreen,	// フルスクリーン（画面を独占して、窓の合成を通さずに出す。ほかのアプリへ切り替えると、独占をやめて最小化する）
	};
} // namespace Engine
