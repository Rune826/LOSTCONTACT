#pragma once

#include <optional>
#include <string>

namespace Engine {
	// 起動引数（--selftest・--fps=60 など）を読む。
	// 引数の並びを解析せず、起動の文字列に option が含まれているかで見る（どの位置にあってもよい）。
	// そのため、短い名前は長い名前にも当たる（--selftest は --selftest-only= にも当たる）。名前を足す時は、ほかの名前の一部にならないようにする。
	namespace LaunchOptions {
		// option が起動引数に含まれているか。
		bool Has(const wchar_t* option) noexcept;

		// 「prefix値」の形の引数（--fps=60 なら prefix は L"--fps="）の値。空白・引用符・終わりまで。無ければ std::nullopt。
		std::optional<std::wstring> GetValue(const wchar_t* prefix);
	} // namespace LaunchOptions
} // namespace Engine
