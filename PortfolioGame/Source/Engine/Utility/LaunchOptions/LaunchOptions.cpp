#include "LaunchOptions.h"

#include <Windows.h>

#include <cwchar>

namespace Engine {
	namespace LaunchOptions {
		namespace {
			// option が最初に現れる位置。起動の文字列が取れない・含まれない時は nullptr。
			const wchar_t* Find(const wchar_t* option) noexcept
			{
				if (!option || *option == L'\0') {
					return nullptr;
				}
				const wchar_t* commandLine = GetCommandLineW();
				return commandLine ? std::wcsstr(commandLine, option) : nullptr;
			}
		}

		bool Has(const wchar_t* option) noexcept
		{
			return Find(option) != nullptr;
		}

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
