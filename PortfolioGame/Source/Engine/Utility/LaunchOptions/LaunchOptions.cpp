//! @file LaunchOptions.cpp
//! @brief 起動引数を読む関数の実装

#include "LaunchOptions.h"

#include <Windows.h>

#include <cwchar>

namespace Engine {
	namespace LaunchOptions {
		namespace {
			//----------------------------------------------------------------------------
			//! option が起動の文字列に最初に現れる位置を返す。
			//! @param [in] option 探す名前
			//! @return 最初に現れる位置。optionが空・起動の文字列が取れない・含まれない時は nullptr
			//----------------------------------------------------------------------------
			const wchar_t* Find(const wchar_t* option) noexcept
			{
				if (!option || *option == L'\0') {
					return nullptr;
				}
				const wchar_t* commandLine = GetCommandLineW();
				return commandLine ? std::wcsstr(commandLine, option) : nullptr;
			}
		}

		//----------------------------------------------------------------------------
		//! option が起動引数に含まれているかを返す。
		//----------------------------------------------------------------------------
		bool Has(const wchar_t* option) noexcept
		{
			return Find(option) != nullptr;
		}

		//----------------------------------------------------------------------------
		//! 「prefix値」の形の引数の値を返す。
		//! @detail 最初に見つかったprefixの直後から、空白・引用符・終わりの手前までを値とする。
		//----------------------------------------------------------------------------
		std::optional<std::wstring> GetValue(const wchar_t* prefix)
		{
			const wchar_t* found = Find(prefix);
			if (!found) {
				return std::nullopt;
			}
			const wchar_t* begin = found + std::wcslen(prefix);
			const wchar_t* end = begin;
			while (*end != L'\0' && *end != L' ' && *end != L'"') {
				++end;
			}
			return std::wstring(begin, end);
		}
	} // namespace LaunchOptions
} // namespace Engine
