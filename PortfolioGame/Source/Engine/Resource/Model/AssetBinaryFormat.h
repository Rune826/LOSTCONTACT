//! @file AssetBinaryFormat.h
//! @brief モデル・骨で動かすモデル・モーションを、ゲームがそのまま読める形で保存したファイル（自前形式）の決まり
//! @detail 今まで：起動のたびに、ゲームがAssimpでFBX・OBJを解析して、頂点・骨・キーへ変換していた（起動時間の約4割）。
//! 変更後：変換は Tools/AssetConverter が先に済ませ、ゲームはこの形式のファイルを読むだけにする。
//! 頂点とインデックスは、GPUへ渡す並びのまま入っているので、読んだ中身をそのままバッファにできる。
//!
//! このヘッダーは、変換ツールとゲームの両方がインクルードする（書く側と読む側の決まりを1か所にするため）。
//! 標準ライブラリだけに頼り、AssimpにもDirectXにも頼らない。
//!
//! ファイルの名前は「元のファイルの名前 + 拡張子」（例：AlienSoldier.fbx → AlienSoldier.fbx.pgskn）。
//! 数値はすべてリトルエンディアン。文字列は「長さ（uint32_t）+ 中身（終端の0なし）」。
//!
//! ◆ 中身を変えた時は、必ず FormatVersion を上げる（古いファイルを読まず、変換し直させるため）。
//!
//! 中身の並び（Recordの付く名前は、このファイルの構造体）:
//! @code{.unparsed}
//! 静的モデル（.pgmdl）
//!   FileHeader
//!   uint32_t 材質の数 →［MaterialRecord・色の画像の文字列］× 材質の数
//!   uint32_t メッシュの数 →［MeshRecord・StaticVertexRecord × 頂点の数・uint32_t × インデックスの数］× メッシュの数
//!   BoundsRecord
//!
//! 骨で動かすモデル（.pgskn）
//!   FileHeader
//!   uint32_t 骨の数 →［BoneRecord・骨の名前］× 骨の数（親は必ず自分より前）
//!   uint32_t 材質の数 →［MaterialRecord・色の画像の文字列］× 材質の数
//!   uint32_t メッシュの数 →［MeshRecord・SkinnedVertexRecord × 頂点の数・uint32_t × インデックスの数］× メッシュの数
//!   BoundsRecord
//!
//! モーション（.pganm）
//!   FileHeader
//!   ClipRecord・進むぶんを取り除いた骨の名前
//!   uint32_t 回り方のキーの数・float × 数（時刻）・float × 数（そこまでに回った角度。ラジアン）。回らない動きは0個
//!   uint32_t トラックの数 →［骨の名前
//!       ・uint32_t 位置のキーの数・float × 数（時刻）・float × 数 × 3（値）
//!       ・uint32_t 回転のキーの数・float × 数（時刻）・float × 数 × 4（値。x y z w）
//!       ・uint32_t 拡大率のキーの数・float × 数（時刻）・float × 数 × 3（値）］× トラックの数
//! @endcode

#pragma once

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <vector>

namespace Engine {
	namespace Resource {
		namespace AssetBinary {
			constexpr const char* StaticModelExtension = ".pgmdl";		//!< 静的モデルのファイルの、元の名前に足す拡張子
			constexpr const char* SkinnedModelExtension = ".pgskn";		//!< 骨で動かすモデルのファイルの、元の名前に足す拡張子
			constexpr const char* AnimationClipExtension = ".pganm";	//!< モーションのファイルの、元の名前に足す拡張子

			//! 4文字から、ファイルの種類を表す印（FileHeader::Magic）を作る。
			//! @detail aが最下位のバイトになる（ファイルの先頭から読むと、a b c dの順に並ぶ）。
			//! @param [in] a 1文字目
			//! @param [in] b 2文字目
			//! @param [in] c 3文字目
			//! @param [in] d 4文字目
			//! @return 4文字を並べた印
			constexpr std::uint32_t MakeMagic(char a, char b, char c, char d) noexcept
			{
				return static_cast<std::uint32_t>(static_cast<unsigned char>(a)) |
					(static_cast<std::uint32_t>(static_cast<unsigned char>(b)) << 8) |
					(static_cast<std::uint32_t>(static_cast<unsigned char>(c)) << 16) |
					(static_cast<std::uint32_t>(static_cast<unsigned char>(d)) << 24);
			}
			constexpr std::uint32_t StaticModelMagic = MakeMagic('P', 'G', 'M', 'D');		//!< 静的モデルのファイルの印
			constexpr std::uint32_t SkinnedModelMagic = MakeMagic('P', 'G', 'S', 'K');		//!< 骨で動かすモデルのファイルの印
			constexpr std::uint32_t AnimationClipMagic = MakeMagic('P', 'G', 'A', 'N');	//!< モーションのファイルの印
			//! 形式の版。中身を変えた時は、必ず上げる。
			//! @detail 2：モーションに、取り除いた腰の回り方（その場で向きを変える動きの、時刻ごとの回った角度）を足した。
			//! 3：頂点に接線（法線の画像を使うため）を、材質に金属・粗さを足した。
			constexpr std::uint32_t FormatVersion = 3;

			//! どのファイルも先頭に持つ。
			struct FileHeader {
				std::uint32_t Magic = 0;			//!< ファイルの種類
				std::uint32_t Version = 0;			//!< FormatVersion
				std::uint64_t FileSize = 0;			//!< ファイル全体の大きさ（途中で切れたファイルを見つける）
				std::uint64_t SourceSize = 0;		//!< 変換した時の、元のファイルの大きさ
				std::int64_t SourceWriteTime = 0;	//!< 変換した時の、元のファイルの更新日時
			};
			static_assert(sizeof(FileHeader) == 32, "FileHeaderの大きさを変えた時は、FormatVersionを上げる");

			//! 元のファイルの大きさと更新日時。変換後のファイルが古くなっていないかを確かめるのに使う。
			struct SourceStamp {
				std::uint64_t Size = 0;			//!< 元のファイルの大きさ（OBJは、同じ名前の .mtl の大きさも足す）
				std::int64_t WriteTime = 0;		//!< 元のファイルの更新日時（OBJは、.mtl と新しい方）
			};

			//! 元のファイルの大きさと更新日時を調べる。
			//! @detail OBJは、同じ名前の .mtl も合わせて数える（大きさは足し、更新日時は新しい方を使う）。
			//! .mtl が無ければ、OBJだけで数える。
			//! @param [in]  sourcePath 元のファイルのパス
			//! @param [out] stamp      調べた大きさと更新日時
			//! @retval true  調べられた
			//! @retval false 元のファイルが無いか、調べられなかった
			inline bool GetSourceStamp(const std::filesystem::path& sourcePath, SourceStamp& stamp) noexcept
			{
				std::error_code error;
				const std::uintmax_t size = std::filesystem::file_size(sourcePath, error);
				if (error) {
					return false;
				}
				const std::filesystem::file_time_type time = std::filesystem::last_write_time(sourcePath, error);
				if (error) {
					return false;
				}
				stamp.Size = static_cast<std::uint64_t>(size);
				stamp.WriteTime = static_cast<std::int64_t>(time.time_since_epoch().count());

				// OBJの材質は、同じ名前の .mtl に入っている。.mtl だけを書き替えた時も古いと分かるよう、合わせて数える。
				const std::filesystem::path extension = sourcePath.extension();
				if (extension == ".obj" || extension == ".OBJ") {
					std::filesystem::path materialPath = sourcePath;
					materialPath.replace_extension(".mtl");
					const std::uintmax_t materialSize = std::filesystem::file_size(materialPath, error);
					if (!error) {
						const std::filesystem::file_time_type materialTime =
							std::filesystem::last_write_time(materialPath, error);
						if (!error) {
							stamp.Size += static_cast<std::uint64_t>(materialSize);
							stamp.WriteTime = (std::max)(
								stamp.WriteTime, static_cast<std::int64_t>(materialTime.time_since_epoch().count()));
						}
					}
				}
				return true;
			}

			//! ゲームが読む時に、「元のファイルは、変換した時のままか」を比べる。
			//! @detail 大きさが同じで、更新日時の違いが2秒以内なら、同じ物とみなす。zipや、FATのUSBメモリは、更新日時を2秒刻みでしか
			//! 残さない。配った先で元のファイルの日時が少しずれただけで、変換後のファイルを「古い」と見ないようにする。
			//! 変換ツールは、これを使わずに完全一致で比べる（少しでも違えば、作り直す）。
			//! @param [in] current          今の元のファイルの大きさと更新日時
			//! @param [in] writtenSize      変換した時の、元のファイルの大きさ（FileHeader::SourceSize）
			//! @param [in] writtenWriteTime 変換した時の、元のファイルの更新日時（FileHeader::SourceWriteTime）
			//! @retval true  同じ物とみなせる
			//! @retval false 変換した後で変わっている
			inline bool IsSameSourceForLoading(
				const SourceStamp& current, std::uint64_t writtenSize, std::int64_t writtenWriteTime) noexcept
			{
				if (current.Size != writtenSize) {
					return false;
				}
				constexpr std::int64_t Tolerance = static_cast<std::int64_t>(
					std::chrono::duration_cast<std::filesystem::file_time_type::duration>(std::chrono::seconds(2)).count());
				const std::int64_t difference = current.WriteTime > writtenWriteTime
					? current.WriteTime - writtenWriteTime
					: writtenWriteTime - current.WriteTime;
				return difference <= Tolerance;
			}

			// ---------------------------------------------------------------------------------
			// 圧縮した画像（.dds）
			// ---------------------------------------------------------------------------------

			//! 圧縮した画像のファイルの、元の画像の名前に足す拡張子。
			//! @detail 変換ツールが、Assets の下の PNG・JPG を、縮小画像（ミップマップ）付きの圧縮形式（BC7・BC5）の DDS にする。
			//! 名前は「元の画像の名前 + .dds」（例：`T_Trim_01_Normal.png` → `T_Trim_01_Normal.png.dds`）。ゲームは、元の画像を
			//! 読むように言われた時、隣にこの DDS があって、元の画像から作った物なら、DDS の方を読む。
			//! 中身は普通の DDS（DX10 の拡張ヘッダー付き）。どの元の画像から作ったかの印（CompressedTextureStamp）を、
			//! DDS のヘッダーの使わない欄（`DDS_HEADER` の dwReserved1。ファイルの先頭から 32 バイト目、44 バイト）へ入れてある。
			//! 色の画像も、sRGB の印の無い形式（`BC7_UNORM`）で保存する。sRGB として読むかは、今までどおり読む側が決める。
			constexpr const char* CompressedTextureExtension = ".dds";
			//! 圧縮した画像に入れた印（CompressedTextureStamp::Magic）。
			constexpr std::uint32_t CompressedTextureMagic = MakeMagic('P', 'G', 'T', 'X');
			//! 圧縮した画像の印の版。
			//! @detail 1：最初の版。
			//! 2：ORMの縮小画像の粗さを、同じ名前の法線の画像のばらつきに合わせて上げる（遠くの光のちらつきを抑える）。
			//! その法線の画像の大きさ・更新日時も印へ入れた（法線の画像を変えた時も、ORMを作り直す）。
			constexpr std::uint32_t CompressedTextureVersion = 2;
			//! 印を入れた場所（DDSのファイルの先頭からのバイト数。`DDS_HEADER` の dwReserved1）。
			constexpr std::size_t CompressedTextureStampOffset = 32;
			//! 圧縮した画像が、どの元の画像から作った物かの印。
			struct CompressedTextureStamp {
				std::uint32_t Magic = 0;			//!< CompressedTextureMagic
				std::uint32_t Version = 0;			//!< CompressedTextureVersion
				std::uint64_t SourceSize = 0;		//!< 変換した時の、元の画像の大きさ
				std::int64_t SourceWriteTime = 0;	//!< 変換した時の、元の画像の更新日時
				//! 一緒に使った画像（ORMの時の、同じ名前の法線の画像。無ければ0）の大きさ。変換ツールだけが比べる。
				std::uint64_t CompanionSize = 0;
				//! 一緒に使った画像（ORMの時の、同じ名前の法線の画像。無ければ0）の更新日時。変換ツールだけが比べる。
				std::int64_t CompanionWriteTime = 0;
			};
			static_assert(sizeof(CompressedTextureStamp) <= 44, "DDS_HEADERのdwReserved1（44バイト）に収める");

			//! DDSの先頭から印を読む。
			//! @param [in]  ddsPath DDSのファイルのパス
			//! @param [out] stamp   読んだ印
			//! @retval true  印を読めた
			//! @retval false DDSでない・印が無い
			inline bool ReadCompressedTextureStamp(const std::filesystem::path& ddsPath, CompressedTextureStamp& stamp)
			{
				std::ifstream file(ddsPath, std::ios::binary);
				char magic[4] = {};
				if (!file || !file.read(magic, sizeof(magic)) || std::memcmp(magic, "DDS ", 4) != 0) {
					return false;
				}
				file.seekg(static_cast<std::streamoff>(CompressedTextureStampOffset));
				if (!file.read(reinterpret_cast<char*>(&stamp), sizeof(stamp))) {
					return false;
				}
				return stamp.Magic == CompressedTextureMagic;
			}

			// ---------------------------------------------------------------------------------
			// 中身の並び（並びの図は、このファイルの先頭の説明にある）
			// ---------------------------------------------------------------------------------

			//! 材質。モデルファイルに書かれていた値だけを旗つきで持つ（書かれていない値は、ゲーム側の既定値のままにする）。
			enum MaterialFlags : std::uint32_t {
				MaterialHasAmbient = 1u << 0,			//!< 環境光の色が書かれていた
				MaterialHasDiffuse = 1u << 1,			//!< 拡散光の色が書かれていた
				MaterialHasSpecular = 1u << 2,			//!< 鏡面反射の色が書かれていた
				MaterialHasEmission = 1u << 3,			//!< 発光の色が書かれていた
				MaterialHasShininess = 1u << 4,			//!< 光沢の鋭さが書かれていた
				MaterialHasDiffuseTexture = 1u << 5,	//!< 続く文字列が、モデルファイルに書かれていた色の画像のパス
				MaterialHasMetallic = 1u << 6,			//!< 金属（OBJの .mtl の Pm など）
				MaterialHasRoughness = 1u << 7,		//!< 粗さ（OBJの .mtl の Pr など）
			};

			//! 材質1つ。後ろに、色の画像のパスの文字列が続く。
			struct MaterialRecord {
				std::uint32_t Flags = 0;		//!< 書かれていた値の旗（MaterialFlags）
				float Ambient[4]{};				//!< 環境光の色（RGBA）
				float Diffuse[4]{};				//!< 拡散光の色（RGBA）
				float Specular[4]{};			//!< 鏡面反射の色（RGBA）
				float Emission[4]{};			//!< 発光の色（RGBA）
				float Shininess = 0.0f;			//!< 光沢の鋭さ
				float Metallic = 0.0f;			//!< 金属（0で非金属、1で金属）
				float Roughness = 0.0f;			//!< 粗さ（0で鏡、1でざらざら）
			};
			static_assert(sizeof(MaterialRecord) == 80, "MaterialRecordの大きさを変えた時は、FormatVersionを上げる");

			//! メッシュ1つ。後ろに、頂点とインデックスが続く。
			struct MeshRecord {
				std::uint32_t VertexCount = 0;		//!< 頂点の数
				std::uint32_t IndexCount = 0;		//!< インデックスの数。三角形リスト。3の倍数
				std::uint32_t MaterialIndex = 0;	//!< 使う材質の番号
				std::uint32_t Reserved = 0;			//!< 使わない（16バイトにそろえる詰め物）
			};
			static_assert(sizeof(MeshRecord) == 16, "MeshRecordの大きさを変えた時は、FormatVersionを上げる");

			//! 静的モデルの頂点。Engine::Resource::ModelVertex と同じ並び（ゲーム側のstatic_assertで確かめる）。
			//! @detail 接線は、画像の横（U）が増える向き。wは、縦（V）が増える向きが法線×接線と同じなら1、逆なら-1。
			struct StaticVertexRecord {
				float Position[3]{};							//!< 位置
				float Normal[3]{ 0.0f, 1.0f, 0.0f };			//!< 法線
				float TexCoord[2]{};							//!< 画像の座標（U・V）
				float Tangent[4]{ 1.0f, 0.0f, 0.0f, 1.0f };		//!< 接線（xyz）と、縦の向きの符号（w）
			};
			static_assert(sizeof(StaticVertexRecord) == 48, "StaticVertexRecordの大きさを変えた時は、FormatVersionを上げる");

			//! 骨で動かすモデルの頂点。Engine::Resource::SkinnedVertex と同じ並び。
			struct SkinnedVertexRecord {
				float Position[3]{};							//!< 位置
				float Normal[3]{ 0.0f, 1.0f, 0.0f };			//!< 法線
				float TexCoord[2]{};							//!< 画像の座標（U・V）
				float Tangent[4]{ 1.0f, 0.0f, 0.0f, 1.0f };		//!< 接線。StaticVertexRecord::Tangentと同じ
				std::uint32_t BoneIndices[4]{};					//!< 動かす骨の番号（最大4つ）
				float BoneWeights[4]{};							//!< BoneIndicesの骨ごとの重み
			};
			static_assert(sizeof(SkinnedVertexRecord) == 80, "SkinnedVertexRecordの大きさを変えた時は、FormatVersionを上げる");

			//! 骨1本。後ろに、骨の名前の文字列が続く。
			//! @detail 行列は Engine（SimpleMath）の流儀（行ベクトルへ右から掛ける）で、`_11 _12 … _44` の順。
			struct BoneRecord {
				std::int32_t Parent = -1;							//!< 親の番号。親は必ず自分より前。根は-1
				float BindTranslation[3]{};							//!< 親から見た、バインド姿勢の位置
				float BindRotation[4]{ 0.0f, 0.0f, 0.0f, 1.0f };	//!< 親から見た、バインド姿勢の回転（x y z w）
				float BindScale[3]{ 1.0f, 1.0f, 1.0f };				//!< 親から見た、バインド姿勢の拡大率
				//! メッシュの頂点を、バインド姿勢のこの骨から見た座標へ移す行列（SkeletonBone::Offset）
				float Offset[16]{ 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
			};
			static_assert(sizeof(BoneRecord) == 108, "BoneRecordの大きさを変えた時は、FormatVersionを上げる");

			//! モデル全体を包む、ローカル座標の境界箱。
			struct BoundsRecord {
				float Min[3]{};		//!< 最小の角
				float Max[3]{};		//!< 最大の角
			};
			static_assert(sizeof(BoundsRecord) == 24, "BoundsRecordの大きさを変えた時は、FormatVersionを上げる");

			//! モーション全体の値。後ろに、進むぶんを取り除いた骨の名前の文字列が続く。
			struct ClipRecord {
				float Duration = 0.0f;		//!< 長さ（秒）
				float RootTravel[3]{};		//!< 取り除いた、1周で水平に進む量。進まない動きは0
				//! 取り除いた、腰が最初から最後までに上向きの軸まわりに回る角度（ラジアン。+Zを+Xの側へ回すと正）。回らない動きは0
				float RootTurn = 0.0f;
			};
			static_assert(sizeof(ClipRecord) == 20, "ClipRecordの大きさを変えた時は、FormatVersionを上げる");

			// ---------------------------------------------------------------------------------
			// 書く側（変換ツールが使う）
			// ---------------------------------------------------------------------------------
			//! 自前形式のファイルの中身を、メモリの上へ組み立ててから保存する（変換ツールが使う）。
			//! @detail 作った時にFileHeaderを書く。ファイル全体の大きさ（FileHeader::FileSize）は、Saveの時に入れる。
			class BinaryWriter {
			public:
				//! FileHeaderを書いて、書き始める。
				//! @param [in] magic ファイルの種類（StaticModelMagicなど）
				//! @param [in] stamp 元のファイルの大きさと更新日時
				BinaryWriter(std::uint32_t magic, const SourceStamp& stamp)
				{
					FileHeader header;
					header.Magic = magic;
					header.Version = FormatVersion;
					header.SourceSize = stamp.Size;
					header.SourceWriteTime = stamp.WriteTime;
					Write(header);
				}

				//! 値1つを、そのままのバイト列で書き足す。
				//! @tparam T そのままバイト列にできる型
				//! @param [in] value 書く値
				template <typename T>
				void Write(const T& value)
				{
					static_assert(std::is_trivially_copyable_v<T>, "そのままバイト列にできる型だけを書く");
					WriteBytes(&value, sizeof(T));
				}

				//! バイト列を書き足す。
				//! @param [in] data 書くバイト列の先頭
				//! @param [in] size 書くバイト数
				void WriteBytes(const void* data, std::size_t size)
				{
					const char* bytes = static_cast<const char*>(data);
					m_bytes.insert(m_bytes.end(), bytes, bytes + size);
				}

				//! 配列の中身を、そのままのバイト列で書き足す（数は書かない）。
				//! @tparam T そのままバイト列にできる型
				//! @param [in] values 書く配列
				template <typename T>
				void WriteArray(const std::vector<T>& values)
				{
					static_assert(std::is_trivially_copyable_v<T>, "そのままバイト列にできる型だけを書く");
					if (!values.empty()) {
						WriteBytes(values.data(), values.size() * sizeof(T));
					}
				}

				//! 文字列を「長さ（uint32_t）+ 中身（終端の0なし）」で書き足す。
				//! @param [in] text 書く文字列
				void WriteString(std::string_view text)
				{
					Write(static_cast<std::uint32_t>(text.size()));
					WriteBytes(text.data(), text.size());
				}

				//! ファイルへ保存する。
				//! @detail 書いている途中で止まっても半端なファイルを読ませないよう、別の名前（.tmp を足した名前）で書いてから名前を変える。
				//! @param [in] filePath 保存先のパス
				//! @retval true  保存できた
				//! @retval false 書けなかったか、名前を変えられなかった
				bool Save(const std::filesystem::path& filePath)
				{
					const std::uint64_t fileSize = m_bytes.size();
					std::memcpy(m_bytes.data() + offsetof(FileHeader, FileSize), &fileSize, sizeof(fileSize));

					std::filesystem::path temporaryPath = filePath;
					temporaryPath += ".tmp";
					{
						std::ofstream file(temporaryPath, std::ios::binary | std::ios::trunc);
						if (!file) {
							return false;
						}
						file.write(m_bytes.data(), static_cast<std::streamsize>(m_bytes.size()));
						if (!file) {
							return false;
						}
					}
					std::error_code error;
					std::filesystem::rename(temporaryPath, filePath, error);
					if (error) {
						std::filesystem::remove(temporaryPath, error);
						return false;
					}
					return true;
				}

			private:
				std::vector<char> m_bytes;	//!< 組み立て中のファイルの中身
			};

			// ---------------------------------------------------------------------------------
			// 読む側（ゲームが使う。変換ツールも、変換後のファイルが古いかを確かめるのに使う）
			// ---------------------------------------------------------------------------------

			//! BinaryReader::Openの結果。
			enum class OpenResult {
				Ok,				//!< 開けた。ヘッダーの次から読める
				CannotOpen,		//!< ファイルが無い・開けない
				Broken,			//!< 短すぎる・種類が違う・途中で切れている
				VersionMismatch	//!< 形式の版が違う（古い変換ツールで作った）
			};

			//! 自前形式のファイルを丸ごと読み、前から順に取り出す。
			//! @detail ゲームが使う。変換ツールも、変換後のファイルが古いかを確かめるのに使う。
			//! 中身が足りない所を読もうとした時は、落ちずにfalseを返す（壊れたファイルでゲームを止めないため）。
			class BinaryReader {
			public:
				//! ファイル全体を1回で読み、ヘッダーを確かめる。
				//! @param [in] filePath      変換後のファイルのパス
				//! @param [in] expectedMagic 求めるファイルの種類（StaticModelMagicなど）
				//! @return 結果。Okなら、ヘッダーの次から読める
				OpenResult Open(const std::filesystem::path& filePath, std::uint32_t expectedMagic)
				{
					m_bytes.clear();
					m_position = 0;
					m_header = {};

					std::ifstream file(filePath, std::ios::binary | std::ios::ate);
					if (!file) {
						return OpenResult::CannotOpen;
					}
					const std::streamsize size = file.tellg();
					if (size < static_cast<std::streamsize>(sizeof(FileHeader))) {
						return OpenResult::Broken;
					}
					m_bytes.resize(static_cast<std::size_t>(size));
					file.seekg(0, std::ios::beg);
					if (!file.read(m_bytes.data(), size)) {
						m_bytes.clear();
						return OpenResult::CannotOpen;
					}

					std::memcpy(&m_header, m_bytes.data(), sizeof(FileHeader));
					m_position = sizeof(FileHeader);
					if (m_header.Magic != expectedMagic) {
						return OpenResult::Broken;
					}
					if (m_header.Version != FormatVersion) {
						return OpenResult::VersionMismatch;
					}
					if (m_header.FileSize != static_cast<std::uint64_t>(size)) {
						return OpenResult::Broken;
					}
					return OpenResult::Ok;
				}

				//! 読んだFileHeaderを返す。
				//! @return 読んだFileHeader
				const FileHeader& GetHeader() const noexcept { return m_header; }
				//! まだ読んでいないバイト数を返す。
				//! @return 残りのバイト数
				std::size_t GetRemaining() const noexcept { return m_bytes.size() - m_position; }

				//! 値1つを、そのままのバイト列から取り出して読み進める。
				//! @tparam T そのままバイト列から戻せる型
				//! @param [out] value 読んだ値
				//! @retval true  読めた
				//! @retval false 中身が足りない。valueも読む位置も変えない
				template <typename T>
				bool Read(T& value) noexcept
				{
					static_assert(std::is_trivially_copyable_v<T>, "そのままバイト列から戻せる型だけを読む");
					if (GetRemaining() < sizeof(T)) {
						return false;
					}
					std::memcpy(&value, m_bytes.data() + m_position, sizeof(T));
					m_position += sizeof(T);
					return true;
				}

				//! sizeバイトぶんの、読み込んだ中身そのものを指すポインターを返して読み進める（写しを作らない）。
				//! @detail 返したポインターは、このBinaryReaderが生きている間だけ使える。
				//! @param [in]  size  読むバイト数
				//! @param [out] block 中身の先頭。足りない時はnullptr
				//! @retval true  読めた
				//! @retval false 中身が足りない
				bool ReadBlock(std::size_t size, const void*& block) noexcept
				{
					if (GetRemaining() < size) {
						block = nullptr;
						return false;
					}
					block = m_bytes.data() + m_position;
					m_position += size;
					return true;
				}

				//! count個の値を、そのままのバイト列から配列へ取り出して読み進める。
				//! @tparam T そのままバイト列から戻せる型
				//! @param [out] values 読んだ値（count個にする）
				//! @param [in]  count  読む数
				//! @retval true  読めた
				//! @retval false 中身が足りない。valuesも読む位置も変えない
				template <typename T>
				bool ReadArray(std::vector<T>& values, std::size_t count)
				{
					static_assert(std::is_trivially_copyable_v<T>, "そのままバイト列から戻せる型だけを読む");
					// 確保する前に大きさを確かめる（壊れた数で、巨大な領域を確保しないため）。
					if (count > GetRemaining() / sizeof(T)) {
						return false;
					}
					values.resize(count);
					if (count > 0) {
						std::memcpy(values.data(), m_bytes.data() + m_position, count * sizeof(T));
						m_position += count * sizeof(T);
					}
					return true;
				}

				//! 「長さ（uint32_t）+ 中身」の文字列を読み進める。
				//! @param [out] text 読んだ文字列
				//! @retval true  読めた
				//! @retval false 中身が足りない
				bool ReadString(std::string& text)
				{
					std::uint32_t length = 0;
					if (!Read(length) || GetRemaining() < length) {
						return false;
					}
					text.assign(m_bytes.data() + m_position, length);
					m_position += length;
					return true;
				}

			private:
				std::vector<char> m_bytes;		//!< 読み込んだファイル全体
				std::size_t m_position = 0;		//!< 次に読む位置（先頭からのバイト数）
				FileHeader m_header;			//!< 読んだFileHeader
			};
		} // namespace AssetBinary
	} // namespace Resource
} // namespace Engine
