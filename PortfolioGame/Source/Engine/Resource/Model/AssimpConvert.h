#pragma once

#include <filesystem>
#include <system_error>

#include <assimp/matrix4x4.h>
#include <assimp/quaternion.h>
#include <assimp/vector3.h>

#include "../../Utility/CommonTypes.h"

// Assimpの型をEngineの型へ直す、読み込み処理（スキンモデル・アニメーション）だけが使う補助。
// このヘッダーはAssimpのヘッダーを引き込むので、読み込みを行うcppからだけインクルードする。
namespace Engine {
	namespace Resource {
		namespace AssimpConvert {
			inline Vector3 ToVector3(const aiVector3D& value) noexcept
			{
				return Vector3(value.x, value.y, value.z);
			}

			// 回転は成分をそのまま移す（同じクォータニオンが、どちらの行列の流儀でも同じ回転を表す）。
			inline Quaternion ToQuaternion(const aiQuaternion& value) noexcept
			{
				return Quaternion(value.x, value.y, value.z, value.w);
			}

			// Assimpの行列は「列ベクトルへ左から掛ける」流儀、Engine（SimpleMath）は「行ベクトルへ右から掛ける」流儀。
			// 同じ変換を表すには転置する。そのため合成の順も逆になる（Assimp: 親 × 子 → Engine: 子 × 親）。
			inline Matrix4x4 ToMatrix(const aiMatrix4x4& value) noexcept
			{
				return Matrix4x4(
					value.a1, value.b1, value.c1, value.d1,
					value.a2, value.b2, value.c2, value.d2,
					value.a3, value.b3, value.c3, value.d3,
					value.a4, value.b4, value.c4, value.d4);
			}

			// 実行フォルダに無い相対パスは、リポジトリ直下から起動した時の PortfolioGame/ からも探す（ModelResourceと同じ）。
			// 見つからなければ空のパスを返す。
			inline std::filesystem::path ResolveAssetPath(const std::filesystem::path& filePath)
			{
				std::error_code error;
				if (std::filesystem::exists(filePath, error)) {
					return filePath;
				}
				if (filePath.is_relative()) {
					const std::filesystem::path projectRelativePath =
						std::filesystem::current_path(error) / "PortfolioGame" / filePath;
					if (std::filesystem::exists(projectRelativePath, error)) {
						return projectRelativePath;
					}
				}
				return {};
			}
		} // namespace AssimpConvert
	} // namespace Resource
} // namespace Engine
