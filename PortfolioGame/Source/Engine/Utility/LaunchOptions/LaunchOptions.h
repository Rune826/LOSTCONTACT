//! @file LaunchOptions.h
//! @brief 起動引数（`--selftest`・`--fps=60` など）を読む関数
//! @detail 引数の並びを解析せず、起動の文字列に option が含まれているかで見る（どの位置にあってもよい）。
//! そのため、短い名前は長い名前にも当たる（`--selftest` は `--selftest-only=` にも当たる）。
//! 名前を足す時は、ほかの名前の一部にならないようにする。

#pragma once

#include <optional>
#include <string>

namespace Engine {
	namespace LaunchOptions {
		//  option が起動引数に含まれているかを返す。
		//! @param [in] option 探す名前（例: `L"--selftest"`）
		//! @retval true  含まれている
		//! @retval false 含まれていない・optionが空・起動の文字列が取れない
		bool Has(const wchar_t* option) noexcept;

		//  「prefix値」の形の引数の値を返す。
		//! @param [in] prefix 値の前に付く名前（`--fps=60` なら prefix は `L"--fps="`）
		//! @return 値（空白・引用符・終わりまで）。無ければ std::nullopt
		std::optional<std::wstring> GetValue(const wchar_t* prefix);
	} // namespace LaunchOptions
} // namespace Engine
