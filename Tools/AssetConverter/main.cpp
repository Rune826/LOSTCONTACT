// AssetConverter：モデルファイル（FBX・OBJ）と画像（PNG・JPG）を、ゲームが読む形へ変換するツール。
//
// 今まで：ゲームが起動のたびにAssimpでFBX・OBJを解析し、PNGを展開して縮小画像（ミップマップ）を作っていた。
// 変更後：このツールが先に変換しておき、ゲームは変換後のファイル（.pgmdl・.pgskn・.pganm・.dds）を読むだけにする。
//
// 使い方:
//     AssetConverter <Assetsのフォルダ> [--force]
// ・フォルダの下の .fbx / .obj / .png / .jpg を全部たどり、変換後のファイルが無い物・古い物だけを変換する。
// ・--force を付けると、全部を変換し直す。
// ・1つでも失敗したら、終了コード1で終わる（ビルドを止めて気づけるようにする）。
// ゲームのプロジェクトのビルド後の処理から、Assetsを実行フォルダへ写す前に呼ばれる。

#include <algorithm>
#include <chrono>
#include <cwctype>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

#define NOMINMAX
#include <Windows.h>

#include "AssimpImport.h"
#include "TextureConvert.h"

namespace {
	using namespace Engine::Resource::AssetBinary;

	// UTF-8の文字列を出力する。コンソールへはそのまま、ビルドの出力（パイプ）へはコンソールの文字コードへ直して出す
	// （直さないと、Visual Studioの出力ウィンドウで日本語が化ける）。
	void Print(const std::string& text)
	{
		const std::string line = text + "\n";
		const int wideLength = MultiByteToWideChar(CP_UTF8, 0, line.data(), static_cast<int>(line.size()), nullptr, 0);
		std::wstring wide(static_cast<std::size_t>(wideLength), L'\0');
		MultiByteToWideChar(CP_UTF8, 0, line.data(), static_cast<int>(line.size()), wide.data(), wideLength);

		const HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
		DWORD mode = 0;
		DWORD written = 0;
		if (GetConsoleMode(output, &mode)) {
			WriteConsoleW(output, wide.data(), static_cast<DWORD>(wide.size()), &written, nullptr);
			return;
		}
		UINT codePage = GetConsoleOutputCP();
		if (codePage == 0) {
			codePage = GetOEMCP();
		}
		const int length = WideCharToMultiByte(
			codePage, 0, wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
		std::string bytes(static_cast<std::size_t>(length), '\0');
		WideCharToMultiByte(
			codePage, 0, wide.data(), static_cast<int>(wide.size()), bytes.data(), length, nullptr, nullptr);
		WriteFile(output, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr);
	}

	std::string ToUtf8(const std::filesystem::path& path)
	{
		const std::u8string text = path.u8string();
		return std::string(text.begin(), text.end());
	}

	std::wstring ToLower(std::wstring text)
	{
		std::transform(text.begin(), text.end(), text.begin(), [](wchar_t character) {
			return static_cast<wchar_t>(std::towlower(character));
		});
		return text;
	}

	enum class OutputState {
		Missing,	// 無い
		Current,	// 今の形式で、今の元ファイルから作った物
		Stale,		// 古い（形式の版が古い・元ファイルが変わった・壊れている）
		Newer		// この変換ツールより新しい形式の版で作られている（この変換ツールが古い）
	};

	// 変換後のファイルの先頭（ヘッダー）だけを読んで、作り直しが要るかを調べる。
	OutputState CheckOutput(const std::filesystem::path& outputPath, std::uint32_t magic, const SourceStamp& stamp)
	{
		std::error_code error;
		if (!std::filesystem::exists(outputPath, error)) {
			return OutputState::Missing;
		}
		std::ifstream file(outputPath, std::ios::binary);
		FileHeader header;
		if (!file || !file.read(reinterpret_cast<char*>(&header), sizeof(header))) {
			return OutputState::Stale;
		}
		const std::uintmax_t fileSize = std::filesystem::file_size(outputPath, error);
		// 新しい変換ツールが作った物を、古い変換ツールが古い版で書き戻さないようにする（ゲームが読めなくなる）。
		if (!error && header.Magic == magic && header.Version > FormatVersion) {
			return OutputState::Newer;
		}
		if (error ||
			header.Magic != magic ||
			header.Version != FormatVersion ||
			header.FileSize != static_cast<std::uint64_t>(fileSize) ||
			header.SourceSize != stamp.Size ||
			header.SourceWriteTime != stamp.WriteTime) {
			return OutputState::Stale;
		}
		return OutputState::Current;
	}

	enum class SourceState {
		UpToDate,		// 変換は要らない
		NeedsConvert,	// 変換し直す
		NewerFormat		// 変換後のファイルが、この変換ツールより新しい版で作られている（上書きしない）
	};

	// 1つでも今の物があって、古い物が1つも無ければ、変換は要らない。
	SourceState CheckSource(const std::filesystem::path& sourcePath, const SourceStamp& stamp)
	{
		struct Kind {
			const char* Extension;
			std::uint32_t Magic;
		};
		const Kind kinds[] = {
			{ StaticModelExtension, StaticModelMagic },
			{ SkinnedModelExtension, SkinnedModelMagic },
			{ AnimationClipExtension, AnimationClipMagic } };

		bool foundCurrent = false;
		for (const Kind& kind : kinds) {
			std::filesystem::path outputPath = sourcePath;
			outputPath += kind.Extension;
			switch (CheckOutput(outputPath, kind.Magic, stamp)) {
			case OutputState::Current:
				foundCurrent = true;
				break;
			case OutputState::Newer:
				return SourceState::NewerFormat;
			case OutputState::Stale:
				return SourceState::NeedsConvert;
			case OutputState::Missing:
				break;
			}
		}
		return foundCurrent ? SourceState::UpToDate : SourceState::NeedsConvert;
	}
}

int wmain(int argumentCount, wchar_t** arguments)
{
	std::filesystem::path assetFolder;
	bool force = false;
	for (int index = 1; index < argumentCount; ++index) {
		const std::wstring argument = arguments[index];
		if (argument == L"--force") {
			force = true;
		}
		else if (assetFolder.empty()) {
			assetFolder = argument;
		}
	}

	std::error_code error;
	if (assetFolder.empty() || !std::filesystem::is_directory(assetFolder, error)) {
		Print("AssetConverter: 使い方: AssetConverter <Assetsのフォルダ> [--force]");
		return 1;
	}

	// たどる順を毎回同じにする（出力を見比べやすくするため）。
	std::vector<std::filesystem::path> sources;
	std::vector<std::filesystem::path> textures;
	for (auto iterator = std::filesystem::recursive_directory_iterator(assetFolder, error);
		!error && iterator != std::filesystem::recursive_directory_iterator();
		iterator.increment(error)) {
		if (!iterator->is_regular_file(error)) {
			continue;
		}
		const std::wstring extension = ToLower(iterator->path().extension().wstring());
		if (extension == L".fbx" || extension == L".obj") {
			sources.push_back(iterator->path());
		}
		else if (extension == L".png" || extension == L".jpg" || extension == L".jpeg") {
			textures.push_back(iterator->path());
		}
	}
	if (error) {
		Print("AssetConverter: フォルダをたどれませんでした: " + ToUtf8(assetFolder));
		return 1;
	}
	std::sort(sources.begin(), sources.end());
	std::sort(textures.begin(), textures.end());

	const auto startTime = std::chrono::steady_clock::now();
	int convertedCount = 0;
	int skippedCount = 0;
	int failedCount = 0;
	for (const std::filesystem::path& sourcePath : sources) {
		SourceStamp stamp;
		if (!GetSourceStamp(sourcePath, stamp)) {
			Print("AssetConverter: 失敗: " + ToUtf8(sourcePath) + " : 元のファイルの大きさ・日時を読めません。");
			++failedCount;
			continue;
		}
		// 新しい版で作られた物は、--force でも上書きしない（この変換ツールの方が古い。ビルドが変換ツールを作り直していない）。
		const SourceState state = CheckSource(sourcePath, stamp);
		if (state == SourceState::NewerFormat) {
			Print("AssetConverter: 失敗: " + ToUtf8(sourcePath) + " : 変換後のファイルが、この変換ツール（形式の版 " +
				std::to_string(FormatVersion) + "）より新しい版で作られています。この変換ツールは古いので上書きしません。"
				"ソリューション全体をビルドし直してください（変換ツールを作り直す）。");
			++failedCount;
			continue;
		}
		if (!force && state == SourceState::UpToDate) {
			++skippedCount;
			continue;
		}

		const AssetConverter::ConvertOutcome outcome = AssetConverter::ConvertSource(sourcePath, stamp);
		if (!outcome.Succeeded) {
			Print("AssetConverter: 失敗: " + ToUtf8(sourcePath) + " : " + outcome.Error);
			++failedCount;
			continue;
		}
		std::string kinds;
		for (const std::string& extension : outcome.WrittenExtensions) {
			kinds += kinds.empty() ? extension : " " + extension;
		}
		Print("AssetConverter: 変換: " + ToUtf8(std::filesystem::relative(sourcePath, assetFolder, error)) + " -> " + kinds);
		for (const std::string& warning : outcome.Warnings) {
			Print("AssetConverter:   注意: " + warning);
		}
		++convertedCount;
	}

	// 画像。圧縮の道具（DirectXTex）は、画像を読むのにWIC（COM）を使う。
	const HRESULT comResult = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
	AssetConverter::TextureCompressor compressor;
	int textureConvertedCount = 0;
	int textureSkippedCount = 0;
	for (const std::filesystem::path& sourcePath : textures) {
		SourceStamp stamp;
		if (!GetSourceStamp(sourcePath, stamp)) {
			Print("AssetConverter: 失敗: " + ToUtf8(sourcePath) + " : 元の画像の大きさ・日時を読めません。");
			++failedCount;
			continue;
		}
		const AssetConverter::TextureState state = AssetConverter::CheckTexture(sourcePath, stamp);
		if (state == AssetConverter::TextureState::NewerFormat) {
			Print("AssetConverter: 失敗: " + ToUtf8(sourcePath) + " : 圧縮した画像が、この変換ツール（画像の版 " +
				std::to_string(CompressedTextureVersion) + "）より新しい版で作られています。この変換ツールは古いので上書きしません。"
				"ソリューション全体をビルドし直してください（変換ツールを作り直す）。");
			++failedCount;
			continue;
		}
		if (!force && state == AssetConverter::TextureState::UpToDate) {
			++textureSkippedCount;
			continue;
		}
		const AssetConverter::TextureOutcome outcome = compressor.Convert(sourcePath, stamp);
		if (outcome.IsSkipped) {
			Print("AssetConverter: 注意: " + ToUtf8(sourcePath) + " : " + outcome.Error);
			continue;
		}
		if (!outcome.Succeeded) {
			Print("AssetConverter: 失敗: " + ToUtf8(sourcePath) + " : " + outcome.Error);
			++failedCount;
			continue;
		}
		Print("AssetConverter: 圧縮: " + ToUtf8(std::filesystem::relative(sourcePath, assetFolder, error)) + " -> " +
			outcome.Description + (compressor.IsUsingGpu() ? "" : "（GPUを使えないのでCPUで圧縮）"));
		++textureConvertedCount;
	}
	if (SUCCEEDED(comResult)) {
		CoUninitialize();
	}

	const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
		std::chrono::steady_clock::now() - startTime).count();
	Print("AssetConverter: モデル 変換 " + std::to_string(convertedCount) +
		" 件・変換済み " + std::to_string(skippedCount) +
		" 件 / 画像 圧縮 " + std::to_string(textureConvertedCount) +
		" 件・圧縮済み " + std::to_string(textureSkippedCount) +
		" 件 / 失敗 " + std::to_string(failedCount) +
		" 件（" + std::to_string(elapsed) + " ms）");
	return failedCount == 0 ? 0 : 1;
}
