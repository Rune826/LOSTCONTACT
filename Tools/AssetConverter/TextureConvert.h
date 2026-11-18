#pragma once

#include <filesystem>
#include <memory>
#include <string>

#include "Engine/Resource/Model/AssetBinaryFormat.h"

// Assets の下の PNG・JPG を、縮小画像（ミップマップ）付きの圧縮画像（DDS）へ変換する（→ AssetBinaryFormat.h の「圧縮した画像」）。
// 圧縮の計算は DirectXTex（ThirdParty/DirectXTex）。DirectXTex を使うのは、この変換ツールだけ。
//
// 画像の役目は、名前の終わりで決める（ゲームが添える画像を探す規則と同じ。→ Engine::FindCompanionTexture）。
//   ..._Normal  → 法線。BC5（赤と緑の2つだけ。青はシェーダーが作り直す）。縮小は値のまま平均する
//   ..._ORM     → 遮蔽・粗さ・金属。BC7。縮小は値のまま平均する。組になる法線の画像（..._Normal）があれば、
//                 縮小画像の粗さを、縮めた法線のばらつきに合わせて上げる（遠くの光のちらつきを抑える。Toksvig の方法）
//   それ以外    → 色（ベースカラー・発光・粒子など）。BC7。縮小は、明るさの比が合うよう sRGB を解いてから平均する
// BC7 は GPU（DirectCompute）で圧縮する。GPU を使えない時は、CPU の速い方法（画質は少し落ちる）で圧縮する。
namespace AssetConverter {
	enum class TextureState {
		UpToDate,		// 変換は要らない
		NeedsConvert,	// 無い・古い・壊れている
		NewerFormat		// この変換ツールより新しい版で作られている（上書きしない）
	};

	// 変換後のDDS（元の名前 + .dds）が、今の版で、今の元の画像から作った物かを調べる。
	TextureState CheckTexture(
		const std::filesystem::path& sourcePath,
		const Engine::Resource::AssetBinary::SourceStamp& stamp);

	struct TextureOutcome {
		bool Succeeded = false;
		// 圧縮できない画像（幅か高さが4の倍数でない）。失敗にはしない（ゲームはPNGのまま読む）。Errorに理由が入る。
		bool IsSkipped = false;
		std::string Description;	// 成功した時：形式・大きさ・段の数（例：「BC7 2048×2048・12 段」）
		std::string Error;			// 失敗した時の理由
	};

	class TextureCompressor {
	public:
		TextureCompressor();
		~TextureCompressor();
		TextureCompressor(const TextureCompressor&) = delete;
		TextureCompressor& operator=(const TextureCompressor&) = delete;

		// 1枚を変換して、元の画像の隣へ「元の名前 + .dds」で書き出す。
		TextureOutcome Convert(
			const std::filesystem::path& sourcePath,
			const Engine::Resource::AssetBinary::SourceStamp& stamp);

		// GPUで圧縮しているか（最初の変換の時に、GPUを使えるかを調べる）。
		bool IsUsingGpu() const noexcept;

	private:
		struct Impl;
		std::unique_ptr<Impl> m_impl;
	};
} // namespace AssetConverter
