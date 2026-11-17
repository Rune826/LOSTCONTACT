#include "AssimpImport.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <limits>
#include <system_error>
#include <unordered_map>

#include <assimp/Importer.hpp>
#include <assimp/anim.h>
#include <assimp/config.h>
#include <assimp/material.h>
#include <assimp/postprocess.h>
#include <assimp/scene.h>

// ここの読み方（Assimpのフラグ・値を取り出す順・計算）は、今までゲームが起動のたびに行っていた物と同じにしてある
// （ModelResource / SkinnedModelResource / AnimationClipResource の Load にあった処理を移した）。
// 変える時は、ゲームの見た目・動きが変わるので、AssetBinaryFormat.h の FormatVersion を上げて全部変換し直す。
namespace AssetConverter {
	namespace {
		using namespace Engine::Resource::AssetBinary;

		// シェーダーへ送るボーン行列の数（ゲーム側の SkinnedModelResource::MaxBoneCount と同じ）。
		constexpr std::size_t MaxBoneCount = 128;
		// ファイルに1秒あたりの刻み数が入っていない時の値（Assimpは0を返す）。
		constexpr double DefaultTicksPerSecond = 30.0;
		// 最初と最後のキーで、水平にこれより動いていれば「進んでいく動き」とみなす（モデルの単位）。
		// その場の動き（待機の体の揺れなど）は、最初と最後が同じ位置に戻るので当たらない。
		constexpr float RootTravelThreshold = 5.0f;
		// 最初と最後のキーで、腰が上向きの軸まわりにこれ以上回っていれば「その場で向きを変える動き」とみなす（ラジアン。60°）。
		// 伏せる・起きる移り変わりは、体の向きは変えないが、腰のねじれが約37°変わるので当たらないようにする（旋回の素材は90°）。
		constexpr float Pi = 3.14159265f;
		constexpr float RootTurnThreshold = 60.0f * Pi / 180.0f;

		// AssimpはUTF-8のパスを受け取る。
		std::string ToUtf8(const std::filesystem::path& path)
		{
			const std::u8string text = path.u8string();
			return std::string(text.begin(), text.end());
		}

		std::filesystem::path WithExtension(const std::filesystem::path& sourcePath, const char* extension)
		{
			std::filesystem::path result = sourcePath;
			result += extension;
			return result;
		}

		void CopyVector(float destination[3], const aiVector3D& value) noexcept
		{
			destination[0] = value.x;
			destination[1] = value.y;
			destination[2] = value.z;
		}

		void CopyColor(float destination[4], const aiColor4D& value) noexcept
		{
			destination[0] = value.r;
			destination[1] = value.g;
			destination[2] = value.b;
			destination[3] = value.a;
		}

		// Assimpの行列は「列ベクトルへ左から掛ける」流儀、Engine（SimpleMath）は「行ベクトルへ右から掛ける」流儀。
		// 同じ変換を表すには転置する。そのため合成の順も逆になる（Assimp: 親 × 子 → Engine: 子 × 親）。
		void CopyMatrixTransposed(float destination[16], const aiMatrix4x4& value) noexcept
		{
			const float elements[16] = {
				value.a1, value.b1, value.c1, value.d1,
				value.a2, value.b2, value.c2, value.d2,
				value.a3, value.b3, value.c3, value.d3,
				value.a4, value.b4, value.c4, value.d4 };
			std::copy(std::begin(elements), std::end(elements), destination);
		}

		struct Bounds {
			float Min[3]{
				(std::numeric_limits<float>::max)(),
				(std::numeric_limits<float>::max)(),
				(std::numeric_limits<float>::max)() };
			float Max[3]{
				-(std::numeric_limits<float>::max)(),
				-(std::numeric_limits<float>::max)(),
				-(std::numeric_limits<float>::max)() };
			bool FoundVertex = false;

			void Add(const float position[3]) noexcept
			{
				for (int axis = 0; axis < 3; ++axis) {
					Min[axis] = (std::min)(Min[axis], position[axis]);
					Max[axis] = (std::max)(Max[axis], position[axis]);
				}
				FoundVertex = true;
			}

			BoundsRecord ToRecord() const noexcept
			{
				BoundsRecord record;
				std::copy(std::begin(Min), std::end(Min), record.Min);
				std::copy(std::begin(Max), std::end(Max), record.Max);
				return record;
			}
		};

		// 三角形だけをインデックスへ並べる（三角形以外の面は飛ばす）。
		std::vector<std::uint32_t> CollectIndices(const aiMesh& mesh)
		{
			std::vector<std::uint32_t> indices;
			indices.reserve(static_cast<std::size_t>(mesh.mNumFaces) * 3);
			for (unsigned int faceIndex = 0; faceIndex < mesh.mNumFaces; ++faceIndex) {
				const aiFace& face = mesh.mFaces[faceIndex];
				if (face.mNumIndices != 3) {
					continue;
				}
				indices.push_back(face.mIndices[0]);
				indices.push_back(face.mIndices[1]);
				indices.push_back(face.mIndices[2]);
			}
			return indices;
		}

		struct MaterialEntry {
			MaterialRecord Record;
			std::string TexturePath;	// モデルファイルに書かれていたまま（作った環境でのパス）
		};

		// 接線を写す。wは、縦（V）が増える向き（Assimpの従接線）が法線×接線と同じ向きなら1、逆なら-1。
		// シェーダーは、従接線を「法線×接線×w」で作り直す。接線が無い（UVが無い）メッシュは、既定の値のまま。
		void CopyTangent(float destination[4], const aiMesh& mesh, unsigned int vertexIndex) noexcept
		{
			if (!mesh.HasTangentsAndBitangents() || !mesh.HasNormals()) {
				return;
			}
			const aiVector3D& normal = mesh.mNormals[vertexIndex];
			const aiVector3D& tangent = mesh.mTangents[vertexIndex];
			const aiVector3D& bitangent = mesh.mBitangents[vertexIndex];
			if (!(tangent.SquareLength() > 1.0e-12f)) {
				return;
			}
			const aiVector3D crossed = normal ^ tangent;
			destination[0] = tangent.x;
			destination[1] = tangent.y;
			destination[2] = tangent.z;
			destination[3] = (crossed * bitangent) < 0.0f ? -1.0f : 1.0f;
		}

		// 金属・粗さ（OBJの .mtl の Pm / Pr など、PBRの値を持つ形式だけが入っている）。
		void ReadSurface(const aiMaterial& material, MaterialEntry& entry)
		{
			float value = 0.0f;
			if (material.Get(AI_MATKEY_METALLIC_FACTOR, value) == AI_SUCCESS) {
				entry.Record.Flags |= MaterialHasMetallic;
				entry.Record.Metallic = value;
			}
			if (material.Get(AI_MATKEY_ROUGHNESS_FACTOR, value) == AI_SUCCESS) {
				entry.Record.Flags |= MaterialHasRoughness;
				entry.Record.Roughness = value;
			}
		}

		void ReadDiffuseTexture(const aiMaterial& material, MaterialEntry& entry)
		{
			aiString texturePath;
			if (material.GetTexture(aiTextureType_DIFFUSE, 0, &texturePath) == AI_SUCCESS) {
				entry.Record.Flags |= MaterialHasDiffuseTexture;
				entry.TexturePath = texturePath.C_Str();
			}
		}

		void WriteMaterials(BinaryWriter& writer, const std::vector<MaterialEntry>& materials)
		{
			writer.Write(static_cast<std::uint32_t>(materials.size()));
			for (const MaterialEntry& material : materials) {
				writer.Write(material.Record);
				writer.WriteString(material.TexturePath);
			}
		}

		// ---------------------------------------------------------------------------------
		// 静的モデル
		// ---------------------------------------------------------------------------------
		struct StaticMesh {
			std::vector<StaticVertexRecord> Vertices;
			std::vector<std::uint32_t> Indices;
			std::uint32_t MaterialIndex = 0;
		};

		bool ConvertStaticModel(
			const std::filesystem::path& sourcePath,
			const SourceStamp& stamp,
			std::string& error)
		{
			Assimp::Importer importer;
			// PreTransformVerticesでノード階層の位置・回転・拡大率を頂点へ焼き込む（アニメーションなしの静的モデル）。
			const unsigned int importFlags =
				aiProcess_Triangulate |
				aiProcess_GenSmoothNormals |
				aiProcess_JoinIdenticalVertices |
				aiProcess_ImproveCacheLocality |
				aiProcess_PreTransformVertices |
				aiProcess_CalcTangentSpace |
				aiProcess_ConvertToLeftHanded;
			const aiScene* scene = importer.ReadFile(ToUtf8(sourcePath), importFlags);
			if (!scene || !scene->mRootNode || scene->mNumMeshes == 0) {
				error = std::string("Assimpでモデルを読み込めませんでした: ") + importer.GetErrorString();
				return false;
			}

			std::vector<MaterialEntry> materials;
			materials.reserve(scene->mNumMaterials > 0 ? scene->mNumMaterials : 1);
			for (unsigned int materialIndex = 0; materialIndex < scene->mNumMaterials; ++materialIndex) {
				const aiMaterial* sourceMaterial = scene->mMaterials[materialIndex];
				MaterialEntry entry;
				aiColor4D color;
				if (aiGetMaterialColor(sourceMaterial, AI_MATKEY_COLOR_AMBIENT, &color) == AI_SUCCESS) {
					entry.Record.Flags |= MaterialHasAmbient;
					CopyColor(entry.Record.Ambient, color);
				}
				if (aiGetMaterialColor(sourceMaterial, AI_MATKEY_COLOR_DIFFUSE, &color) == AI_SUCCESS) {
					entry.Record.Flags |= MaterialHasDiffuse;
					CopyColor(entry.Record.Diffuse, color);
				}
				if (aiGetMaterialColor(sourceMaterial, AI_MATKEY_COLOR_SPECULAR, &color) == AI_SUCCESS) {
					entry.Record.Flags |= MaterialHasSpecular;
					CopyColor(entry.Record.Specular, color);
				}
				if (aiGetMaterialColor(sourceMaterial, AI_MATKEY_COLOR_EMISSIVE, &color) == AI_SUCCESS) {
					entry.Record.Flags |= MaterialHasEmission;
					CopyColor(entry.Record.Emission, color);
				}

				float shininess = 0.0f;
				unsigned int valueCount = 1;
				if (aiGetMaterialFloatArray(sourceMaterial, AI_MATKEY_SHININESS, &shininess, &valueCount) == AI_SUCCESS) {
					entry.Record.Flags |= MaterialHasShininess;
					entry.Record.Shininess = shininess;
				}

				ReadDiffuseTexture(*sourceMaterial, entry);
				ReadSurface(*sourceMaterial, entry);
				materials.push_back(std::move(entry));
			}
			if (materials.empty()) {
				// 材質が1つも無いモデルも、既定の材質1つで描けるようにする。
				materials.emplace_back();
			}

			Bounds bounds;
			std::vector<StaticMesh> meshes;
			meshes.reserve(scene->mNumMeshes);
			for (unsigned int meshIndex = 0; meshIndex < scene->mNumMeshes; ++meshIndex) {
				const aiMesh* sourceMesh = scene->mMeshes[meshIndex];
				if (!sourceMesh || sourceMesh->mNumVertices == 0 || sourceMesh->mNumFaces == 0) {
					continue;
				}

				StaticMesh mesh;
				mesh.Vertices.resize(sourceMesh->mNumVertices);
				for (unsigned int vertexIndex = 0; vertexIndex < sourceMesh->mNumVertices; ++vertexIndex) {
					StaticVertexRecord& vertex = mesh.Vertices[vertexIndex];
					CopyVector(vertex.Position, sourceMesh->mVertices[vertexIndex]);
					bounds.Add(vertex.Position);
					if (sourceMesh->HasNormals()) {
						CopyVector(vertex.Normal, sourceMesh->mNormals[vertexIndex]);
					}
					CopyTangent(vertex.Tangent, *sourceMesh, vertexIndex);
					if (sourceMesh->HasTextureCoords(0)) {
						const aiVector3D& texCoord = sourceMesh->mTextureCoords[0][vertexIndex];
						vertex.TexCoord[0] = texCoord.x;
						vertex.TexCoord[1] = texCoord.y;
					}
				}

				mesh.Indices = CollectIndices(*sourceMesh);
				if (mesh.Indices.empty()) {
					error = "モデルデータが空です（三角形が1つも無いメッシュがあります）。";
					return false;
				}
				mesh.MaterialIndex = sourceMesh->mMaterialIndex < materials.size() ? sourceMesh->mMaterialIndex : 0;
				meshes.push_back(std::move(mesh));
			}

			if (meshes.empty()) {
				error = "描画できるメッシュがモデル内にありません。";
				return false;
			}
			if (!bounds.FoundVertex) {
				error = "モデル境界を作成できる頂点がありません。";
				return false;
			}

			BinaryWriter writer(StaticModelMagic, stamp);
			WriteMaterials(writer, materials);
			writer.Write(static_cast<std::uint32_t>(meshes.size()));
			for (const StaticMesh& mesh : meshes) {
				MeshRecord record;
				record.VertexCount = static_cast<std::uint32_t>(mesh.Vertices.size());
				record.IndexCount = static_cast<std::uint32_t>(mesh.Indices.size());
				record.MaterialIndex = mesh.MaterialIndex;
				writer.Write(record);
				writer.WriteArray(mesh.Vertices);
				writer.WriteArray(mesh.Indices);
			}
			writer.Write(bounds.ToRecord());

			if (!writer.Save(WithExtension(sourcePath, StaticModelExtension))) {
				error = "変換後のファイルを書き込めませんでした。";
				return false;
			}
			return true;
		}

		// ---------------------------------------------------------------------------------
		// 骨で動かすモデル
		// ---------------------------------------------------------------------------------
		struct BoneEntry {
			BoneRecord Record;
			std::string Name;
		};

		struct SkinnedMesh {
			std::vector<SkinnedVertexRecord> Vertices;
			std::vector<std::uint32_t> Indices;
			std::uint32_t MaterialIndex = 0;
		};

		// ノード階層を親が先になる順（深さ優先）で骨の一覧へ並べる。
		// ファイルのノード階層をそのまま骨として扱う（頂点を動かさないノードも、子を運ぶので含める）。
		void CollectBones(
			const aiNode* node,
			int parent,
			std::vector<BoneEntry>& bones,
			std::unordered_map<std::string, int>& indices)
		{
			aiVector3D scale;
			aiQuaternion rotation;
			aiVector3D translation;
			node->mTransformation.Decompose(scale, rotation, translation);

			BoneEntry bone;
			bone.Name = node->mName.C_Str();
			bone.Record.Parent = parent;
			CopyVector(bone.Record.BindTranslation, translation);
			// 回転は成分をそのまま移す（同じクォータニオンが、どちらの行列の流儀でも同じ回転を表す）。
			bone.Record.BindRotation[0] = rotation.x;
			bone.Record.BindRotation[1] = rotation.y;
			bone.Record.BindRotation[2] = rotation.z;
			bone.Record.BindRotation[3] = rotation.w;
			CopyVector(bone.Record.BindScale, scale);

			const int index = static_cast<int>(bones.size());
			// 同じ名前のノードが複数あった時は、先に見つけた方を名前で引けるようにする。
			indices.emplace(bone.Name, index);
			bones.push_back(std::move(bone));

			for (unsigned int childIndex = 0; childIndex < node->mNumChildren; ++childIndex) {
				CollectBones(node->mChildren[childIndex], index, bones, indices);
			}
		}

		bool ConvertSkinnedModel(
			const std::filesystem::path& sourcePath,
			const SourceStamp& stamp,
			std::vector<std::string>& warnings,
			std::string& error)
		{
			Assimp::Importer importer;
			// FBXの軸の補正用ノード（名前に $AssimpFbx$ が付く物）を作らせず、ノード1つを骨1本に対応させる。
			importer.SetPropertyBool(AI_CONFIG_IMPORT_FBX_PRESERVE_PIVOTS, false);
			// 静的モデルと違い、階層を頂点へ焼き込まない（PreTransformVerticesを付けない）。骨と重みを残すため。
			// 1つの頂点へ影響する骨は4本までに絞る（頂点形式とシェーダーが4本ぶん）。
			const unsigned int importFlags =
				aiProcess_Triangulate |
				aiProcess_GenSmoothNormals |
				aiProcess_JoinIdenticalVertices |
				aiProcess_ImproveCacheLocality |
				aiProcess_LimitBoneWeights |
				aiProcess_CalcTangentSpace |
				aiProcess_ConvertToLeftHanded;
			const aiScene* scene = importer.ReadFile(ToUtf8(sourcePath), importFlags);
			if (!scene || !scene->mRootNode || scene->mNumMeshes == 0) {
				error = std::string("Assimpでスキンモデルを読み込めませんでした: ") + importer.GetErrorString();
				return false;
			}

			std::vector<BoneEntry> bones;
			std::unordered_map<std::string, int> boneIndices;
			CollectBones(scene->mRootNode, -1, bones, boneIndices);
			if (bones.size() > MaxBoneCount) {
				error = "骨の数が上限（" + std::to_string(MaxBoneCount) + "）を超えています: " + std::to_string(bones.size());
				return false;
			}

			// 材質。骨で動かすモデルは、拡散色（不透明）と色の画像だけを使う。
			// 自己発光はファイルの値を使わない（発光用の画像を前提にした値が入っていて、そのまま足すと白く飛ぶ）。
			const unsigned int materialCount = scene->mNumMaterials > 0 ? scene->mNumMaterials : 1;
			std::vector<MaterialEntry> materials(materialCount);
			for (unsigned int materialIndex = 0; materialIndex < scene->mNumMaterials; ++materialIndex) {
				const aiMaterial* sourceMaterial = scene->mMaterials[materialIndex];
				MaterialEntry& entry = materials[materialIndex];
				aiColor4D color;
				if (aiGetMaterialColor(sourceMaterial, AI_MATKEY_COLOR_DIFFUSE, &color) == AI_SUCCESS) {
					entry.Record.Flags |= MaterialHasDiffuse;
					entry.Record.Diffuse[0] = color.r;
					entry.Record.Diffuse[1] = color.g;
					entry.Record.Diffuse[2] = color.b;
					entry.Record.Diffuse[3] = 1.0f;
				}
				ReadDiffuseTexture(*sourceMaterial, entry);
				ReadSurface(*sourceMaterial, entry);
			}

			Bounds bounds;
			std::vector<bool> hasOffset(bones.size(), false);
			std::vector<SkinnedMesh> meshes;
			meshes.reserve(scene->mNumMeshes);
			for (unsigned int meshIndex = 0; meshIndex < scene->mNumMeshes; ++meshIndex) {
				const aiMesh* sourceMesh = scene->mMeshes[meshIndex];
				if (!sourceMesh || sourceMesh->mNumVertices == 0 || sourceMesh->mNumFaces == 0) {
					continue;
				}

				SkinnedMesh mesh;
				mesh.Vertices.resize(sourceMesh->mNumVertices);
				for (unsigned int vertexIndex = 0; vertexIndex < sourceMesh->mNumVertices; ++vertexIndex) {
					SkinnedVertexRecord& vertex = mesh.Vertices[vertexIndex];
					CopyVector(vertex.Position, sourceMesh->mVertices[vertexIndex]);
					bounds.Add(vertex.Position);
					if (sourceMesh->HasNormals()) {
						CopyVector(vertex.Normal, sourceMesh->mNormals[vertexIndex]);
					}
					CopyTangent(vertex.Tangent, *sourceMesh, vertexIndex);
					if (sourceMesh->HasTextureCoords(0)) {
						const aiVector3D& texCoord = sourceMesh->mTextureCoords[0][vertexIndex];
						vertex.TexCoord[0] = texCoord.x;
						vertex.TexCoord[1] = texCoord.y;
					}
				}

				// 骨ごとの「どの頂点をどれだけ動かすか」を、頂点ごとの「どの骨にどれだけ動かされるか」へ並べ替える。
				std::vector<int> influenceCounts(sourceMesh->mNumVertices, 0);
				for (unsigned int boneIndex = 0; boneIndex < sourceMesh->mNumBones; ++boneIndex) {
					const aiBone* sourceBone = sourceMesh->mBones[boneIndex];
					const auto found = boneIndices.find(sourceBone->mName.C_Str());
					if (found == boneIndices.end()) {
						// ノード階層に無い骨の重みは使わない（今までのゲームの読み方と同じ）。
						warnings.push_back(
							std::string("頂点の重みが指す骨が、ノード階層にありません: ") + sourceBone->mName.C_Str());
						continue;
					}
					const int skeletonIndex = found->second;
					// メッシュの頂点を、バインド姿勢のその骨から見た座標へ移す行列。骨ごとに1つ（最初に出てきたメッシュの値）。
					if (!hasOffset[skeletonIndex]) {
						CopyMatrixTransposed(bones[skeletonIndex].Record.Offset, sourceBone->mOffsetMatrix);
						hasOffset[skeletonIndex] = true;
					}

					for (unsigned int weightIndex = 0; weightIndex < sourceBone->mNumWeights; ++weightIndex) {
						const aiVertexWeight& weight = sourceBone->mWeights[weightIndex];
						if (weight.mVertexId >= sourceMesh->mNumVertices || weight.mWeight <= 0.0f) {
							continue;
						}
						int& count = influenceCounts[weight.mVertexId];
						if (count >= 4) {
							continue;
						}
						SkinnedVertexRecord& vertex = mesh.Vertices[weight.mVertexId];
						vertex.BoneIndices[count] = static_cast<std::uint32_t>(skeletonIndex);
						vertex.BoneWeights[count] = weight.mWeight;
						++count;
					}
				}
				for (SkinnedVertexRecord& vertex : mesh.Vertices) {
					const float total =
						vertex.BoneWeights[0] + vertex.BoneWeights[1] + vertex.BoneWeights[2] + vertex.BoneWeights[3];
					if (total > 1.0e-6f) {
						for (float& weight : vertex.BoneWeights) {
							weight /= total;
						}
					}
					else {
						// どの骨にも付いていない頂点は、根（番号0）にだけ付けて、モデル全体と一緒に動かす。
						vertex.BoneIndices[0] = 0;
						vertex.BoneWeights[0] = 1.0f;
					}
				}

				mesh.Indices = CollectIndices(*sourceMesh);
				if (mesh.Indices.empty()) {
					error = "スキンモデルのデータが空です（三角形が1つも無いメッシュがあります）。";
					return false;
				}
				mesh.MaterialIndex = sourceMesh->mMaterialIndex < materials.size() ? sourceMesh->mMaterialIndex : 0;
				meshes.push_back(std::move(mesh));
			}

			if (meshes.empty()) {
				error = "描画できるメッシュがスキンモデル内にありません。";
				return false;
			}

			BinaryWriter writer(SkinnedModelMagic, stamp);
			writer.Write(static_cast<std::uint32_t>(bones.size()));
			for (const BoneEntry& bone : bones) {
				writer.Write(bone.Record);
				writer.WriteString(bone.Name);
			}
			WriteMaterials(writer, materials);
			writer.Write(static_cast<std::uint32_t>(meshes.size()));
			for (const SkinnedMesh& mesh : meshes) {
				MeshRecord record;
				record.VertexCount = static_cast<std::uint32_t>(mesh.Vertices.size());
				record.IndexCount = static_cast<std::uint32_t>(mesh.Indices.size());
				record.MaterialIndex = mesh.MaterialIndex;
				writer.Write(record);
				writer.WriteArray(mesh.Vertices);
				writer.WriteArray(mesh.Indices);
			}
			writer.Write(bounds.ToRecord());

			if (!writer.Save(WithExtension(sourcePath, SkinnedModelExtension))) {
				error = "変換後のファイルを書き込めませんでした。";
				return false;
			}
			return true;
		}

		// ---------------------------------------------------------------------------------
		// モーション
		// ---------------------------------------------------------------------------------
		struct Track {
			std::string BoneName;
			std::vector<float> PositionTimes;
			std::vector<float> Positions;	// x y z の並び
			std::vector<float> RotationTimes;
			std::vector<float> Rotations;	// x y z w の並び
			std::vector<float> ScaleTimes;
			std::vector<float> Scales;		// x y z の並び
		};

		// 回転のキー（x y z w）の、親の上向きの軸（+Y）まわりのねじれの角度（ラジアン。+Zを+Xの側へ回すと正。ゲームのTransformのヨーと同じ向き）。
		// 回転を「上向きの軸まわりのねじれ × それ以外（傾き）」に分けた時のねじれで、体を前へ倒した姿勢（伏せ）でも決まる。
		float TwistAroundUp(const float* rotation) noexcept
		{
			return 2.0f * std::atan2(rotation[1], rotation[3]);
		}

		// 動くトラックのうち、親の側に動く骨が無い物（人型なら腰）を探す。無ければnullptr。
		Track* FindRootTrack(const aiScene& scene, std::vector<Track>& tracks)
		{
			for (Track& track : tracks) {
				const aiNode* node = scene.mRootNode->FindNode(track.BoneName.c_str());
				if (!node) {
					continue;
				}
				bool hasAnimatedParent = false;
				for (const aiNode* parent = node->mParent; parent && !hasAnimatedParent; parent = parent->mParent) {
					const std::string parentName = parent->mName.C_Str();
					hasAnimatedParent = std::any_of(tracks.begin(), tracks.end(), [&parentName](const Track& other) {
						return other.BoneName == parentName;
					});
				}
				if (!hasAnimatedParent) {
					return &track;
				}
			}
			return nullptr;
		}

		// その場で向きを変える動き（旋回）から、腰が上向きの軸まわりに回るぶんを取り除く（向きはゲーム側のTransformが回すため）。
		// 腰のねじれを、キーごとに全部打ち消す（最初から少し向いている素材も、体の前がモデルの前を向いた姿勢になる）。
		// 腰の位置も同じだけ逆に回す（体全体を、モデルの原点を通る上向きの軸まわりに回し戻すのと同じ）。
		// 取り除いた回り方（回転のキーの時刻ごとの、最初のキーから回った角度）をturnTimes・turnAnglesへ、全体で回る角度をrootTurnへ返す。
		// 腰の親（Mixamoの RootNode）は回っていない物とする。回らない動き（最初と最後で RootTurnThreshold 未満）は何も変えない。
		void RemoveRootTurn(
			const aiScene& scene,
			std::vector<Track>& tracks,
			std::vector<float>& turnTimes,
			std::vector<float>& turnAngles,
			float& rootTurn)
		{
			Track* rootTrack = FindRootTrack(scene, tracks);
			if (!rootTrack || rootTrack->RotationTimes.size() < 2) {
				return;
			}
			const std::size_t keyCount = rootTrack->RotationTimes.size();
			// ねじれの角度を、隣のキーとの差が半周を超えないようにつなげる（±180°の所や、符号が逆のクォータニオンで飛ばない）。
			std::vector<float> twists(keyCount);
			for (std::size_t keyIndex = 0; keyIndex < keyCount; ++keyIndex) {
				const float twist = TwistAroundUp(&rootTrack->Rotations[keyIndex * 4]);
				if (keyIndex == 0) {
					twists[keyIndex] = twist;
					continue;
				}
				float step = std::fmod(twist - twists[keyIndex - 1] + Pi, 2.0f * Pi);
				if (step < 0.0f) {
					step += 2.0f * Pi;
				}
				twists[keyIndex] = twists[keyIndex - 1] + step - Pi;
			}
			const float total = twists.back() - twists.front();
			if (std::abs(total) < RootTurnThreshold) {
				return;
			}

			// 回転のキー：上向きの軸まわりに -ねじれ だけ回したもの（親の座標で回す ＝ 左から掛ける）を掛ける。
			for (std::size_t keyIndex = 0; keyIndex < keyCount; ++keyIndex) {
				float* rotation = &rootTrack->Rotations[keyIndex * 4];
				const float s = std::sin(twists[keyIndex] * 0.5f);
				const float c = std::cos(twists[keyIndex] * 0.5f);
				const float x = rotation[0];
				const float y = rotation[1];
				const float z = rotation[2];
				const float w = rotation[3];
				rotation[0] = c * x - s * z;
				rotation[1] = c * y - s * w;
				rotation[2] = c * z + s * x;
				rotation[3] = c * w + s * y;
			}
			// 位置のキー：その時刻のねじれ（回転のキーの間を割合で補う）だけ、逆に回す。
			const auto twistAt = [&](float time) {
				const std::vector<float>& times = rootTrack->RotationTimes;
				if (time <= times.front()) {
					return twists.front();
				}
				if (time >= times.back()) {
					return twists.back();
				}
				const std::size_t second = static_cast<std::size_t>(
					std::upper_bound(times.begin(), times.end(), time) - times.begin());
				const std::size_t first = second - 1;
				const float span = times[second] - times[first];
				const float ratio = span > 0.0f ? (time - times[first]) / span : 0.0f;
				return twists[first] + (twists[second] - twists[first]) * ratio;
			};
			const std::size_t positionCount = rootTrack->PositionTimes.size();
			for (std::size_t keyIndex = 0; keyIndex < positionCount; ++keyIndex) {
				float* position = &rootTrack->Positions[keyIndex * 3];
				const float angle = -twistAt(rootTrack->PositionTimes[keyIndex]);
				const float s = std::sin(angle);
				const float c = std::cos(angle);
				const float x = position[0];
				const float z = position[2];
				position[0] = x * c + z * s;
				position[2] = -x * s + z * c;
			}

			turnTimes = rootTrack->RotationTimes;
			turnAngles.resize(keyCount);
			for (std::size_t keyIndex = 0; keyIndex < keyCount; ++keyIndex) {
				turnAngles[keyIndex] = twists[keyIndex] - twists.front();
			}
			rootTurn = total;
		}

		// 歩き・走りのように、再生すると体ごと前へ進んでいく動き（ルートモーション）から、進むぶんを取り除く
		// （位置はゲーム側のTransformが動かすため）。取り除いた、1周で水平に進む量と、その骨の名前を返す。
		void RemoveRootTravel(std::vector<Track>& tracks, float rootTravel[3], std::string& rootTravelBone)
		{
			// 最初と最後のキーの間で、水平に一番大きく進む骨を探す（人型なら腰）。
			Track* rootTrack = nullptr;
			float travel[3]{};
			float longest = RootTravelThreshold;
			for (Track& track : tracks) {
				const std::size_t keyCount = track.Positions.size() / 3;
				if (keyCount < 2) {
					continue;
				}
				const float* first = track.Positions.data();
				const float* last = track.Positions.data() + (keyCount - 1) * 3;
				const float difference[3] = { last[0] - first[0], 0.0f, last[2] - first[2] };
				const float length = std::sqrt(
					difference[0] * difference[0] + difference[1] * difference[1] + difference[2] * difference[2]);
				if (length > longest) {
					longest = length;
					std::copy(std::begin(difference), std::end(difference), travel);
					rootTrack = &track;
				}
			}
			if (!rootTrack) {
				return;
			}

			// 時刻に比例して進むぶんだけを引く。歩く時の左右の揺れや上下動は残り、最後のキーが最初のキーの位置へ戻るので、
			// 繰り返しても継ぎ目で飛ばない。
			const float startTime = rootTrack->PositionTimes.front();
			const float span = rootTrack->PositionTimes.back() - startTime;
			if (span <= 0.0f) {
				return;
			}
			const std::size_t keyCount = rootTrack->Positions.size() / 3;
			for (std::size_t keyIndex = 0; keyIndex < keyCount; ++keyIndex) {
				const float ratio = (rootTrack->PositionTimes[keyIndex] - startTime) / span;
				for (int axis = 0; axis < 3; ++axis) {
					rootTrack->Positions[keyIndex * 3 + axis] -= travel[axis] * ratio;
				}
			}
			std::copy(std::begin(travel), std::end(travel), rootTravel);
			rootTravelBone = rootTrack->BoneName;
		}

		// sceneの最初のアニメーションを書き出す。骨の動きが1つも無い時は書かずに、writtenをfalseにして返す。
		bool ConvertAnimationClip(
			const aiScene& scene,
			const std::filesystem::path& sourcePath,
			const SourceStamp& stamp,
			bool& written,
			std::string& error)
		{
			written = false;
			const aiAnimation* animation = scene.mAnimations[0];
			const double ticksPerSecond =
				animation->mTicksPerSecond > 0.0 ? animation->mTicksPerSecond : DefaultTicksPerSecond;
			const auto toSeconds = [ticksPerSecond](double ticks) {
				return static_cast<float>(ticks / ticksPerSecond);
			};

			std::vector<Track> tracks;
			tracks.reserve(animation->mNumChannels);
			for (unsigned int channelIndex = 0; channelIndex < animation->mNumChannels; ++channelIndex) {
				const aiNodeAnim* channel = animation->mChannels[channelIndex];
				if (!channel) {
					continue;
				}

				Track track;
				track.BoneName = channel->mNodeName.C_Str();
				track.PositionTimes.reserve(channel->mNumPositionKeys);
				track.Positions.reserve(static_cast<std::size_t>(channel->mNumPositionKeys) * 3);
				for (unsigned int keyIndex = 0; keyIndex < channel->mNumPositionKeys; ++keyIndex) {
					const aiVectorKey& key = channel->mPositionKeys[keyIndex];
					track.PositionTimes.push_back(toSeconds(key.mTime));
					track.Positions.insert(track.Positions.end(), { key.mValue.x, key.mValue.y, key.mValue.z });
				}
				track.RotationTimes.reserve(channel->mNumRotationKeys);
				track.Rotations.reserve(static_cast<std::size_t>(channel->mNumRotationKeys) * 4);
				for (unsigned int keyIndex = 0; keyIndex < channel->mNumRotationKeys; ++keyIndex) {
					const aiQuatKey& key = channel->mRotationKeys[keyIndex];
					track.RotationTimes.push_back(toSeconds(key.mTime));
					track.Rotations.insert(track.Rotations.end(), { key.mValue.x, key.mValue.y, key.mValue.z, key.mValue.w });
				}
				track.ScaleTimes.reserve(channel->mNumScalingKeys);
				track.Scales.reserve(static_cast<std::size_t>(channel->mNumScalingKeys) * 3);
				for (unsigned int keyIndex = 0; keyIndex < channel->mNumScalingKeys; ++keyIndex) {
					const aiVectorKey& key = channel->mScalingKeys[keyIndex];
					track.ScaleTimes.push_back(toSeconds(key.mTime));
					track.Scales.insert(track.Scales.end(), { key.mValue.x, key.mValue.y, key.mValue.z });
				}
				tracks.push_back(std::move(track));
			}
			if (tracks.empty()) {
				return true;
			}

			ClipRecord clip;
			clip.Duration = toSeconds(animation->mDuration);
			// 向きを変えるぶんを先に取り除く（腰の位置を、回り始めの向きの座標へ戻してから、前へ進むぶんを見る）。
			std::vector<float> turnTimes;
			std::vector<float> turnAngles;
			RemoveRootTurn(scene, tracks, turnTimes, turnAngles, clip.RootTurn);
			std::string rootTravelBone;
			RemoveRootTravel(tracks, clip.RootTravel, rootTravelBone);

			BinaryWriter writer(AnimationClipMagic, stamp);
			writer.Write(clip);
			writer.WriteString(rootTravelBone);
			writer.Write(static_cast<std::uint32_t>(turnTimes.size()));
			writer.WriteArray(turnTimes);
			writer.WriteArray(turnAngles);
			writer.Write(static_cast<std::uint32_t>(tracks.size()));
			for (const Track& track : tracks) {
				writer.WriteString(track.BoneName);
				writer.Write(static_cast<std::uint32_t>(track.PositionTimes.size()));
				writer.WriteArray(track.PositionTimes);
				writer.WriteArray(track.Positions);
				writer.Write(static_cast<std::uint32_t>(track.RotationTimes.size()));
				writer.WriteArray(track.RotationTimes);
				writer.WriteArray(track.Rotations);
				writer.Write(static_cast<std::uint32_t>(track.ScaleTimes.size()));
				writer.WriteArray(track.ScaleTimes);
				writer.WriteArray(track.Scales);
			}

			if (!writer.Save(WithExtension(sourcePath, AnimationClipExtension))) {
				error = "変換後のファイルを書き込めませんでした。";
				return false;
			}
			written = true;
			return true;
		}

		std::string ToLowerExtension(const std::filesystem::path& path)
		{
			std::string extension = path.extension().string();
			std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char character) {
				return static_cast<char>(std::tolower(character));
			});
			return extension;
		}
	}

	ConvertOutcome ConvertSource(const std::filesystem::path& sourcePath, const SourceStamp& stamp)
	{
		ConvertOutcome outcome;
		bool hasMeshes = true;
		bool hasBones = false;

		// OBJは骨もアニメーションも持てないので、中身を調べずに静的モデルとして変換する。
		if (ToLowerExtension(sourcePath) != ".obj") {
			// まず、頂点を加工せずに読んで、何が入っているかを調べる。
			// この読み方（設定）はモーションの読み方と同じなので、アニメーションがあれば、そのまま書き出す。
			Assimp::Importer importer;
			// スキンモデルの読み込みと同じ設定にして、骨の名前と座標系を一致させる。
			importer.SetPropertyBool(AI_CONFIG_IMPORT_FBX_PRESERVE_PIVOTS, false);
			const aiScene* scene = importer.ReadFile(ToUtf8(sourcePath), aiProcess_ConvertToLeftHanded);
			if (!scene) {
				outcome.Error = std::string("Assimpで読み込めませんでした: ") + importer.GetErrorString();
				return outcome;
			}

			hasMeshes = scene->mNumMeshes > 0;
			for (unsigned int meshIndex = 0; meshIndex < scene->mNumMeshes; ++meshIndex) {
				if (scene->mMeshes[meshIndex] && scene->mMeshes[meshIndex]->HasBones()) {
					hasBones = true;
					break;
				}
			}

			if (scene->mNumAnimations > 0 && scene->mAnimations[0]) {
				bool written = false;
				if (!ConvertAnimationClip(*scene, sourcePath, stamp, written, outcome.Error)) {
					return outcome;
				}
				if (written) {
					outcome.WrittenExtensions.push_back(AnimationClipExtension);
				}
			}
		}

		// メッシュがあれば、必ず静的モデルを書き出す。骨つきのファイルを、動かさずに置く物として使う事があるため
		// （SFのキットの収納箱・換気扇は骨つきだが、ステージには静的モデルとして置いている）。
		if (hasMeshes) {
			if (!ConvertStaticModel(sourcePath, stamp, outcome.Error)) {
				return outcome;
			}
			outcome.WrittenExtensions.push_back(StaticModelExtension);
		}
		if (hasMeshes && hasBones) {
			if (!ConvertSkinnedModel(sourcePath, stamp, outcome.Warnings, outcome.Error)) {
				return outcome;
			}
			outcome.WrittenExtensions.push_back(SkinnedModelExtension);
		}

		if (outcome.WrittenExtensions.empty()) {
			outcome.Error = "メッシュも、骨の動きのあるアニメーションも入っていません。";
			return outcome;
		}

		// 今回書き出さなかった種類の古いファイルが残っていたら消す（元のファイルの中身が変わった時）。
		for (const char* extension : { StaticModelExtension, SkinnedModelExtension, AnimationClipExtension }) {
			const bool written = std::find(
				outcome.WrittenExtensions.begin(), outcome.WrittenExtensions.end(), extension) !=
				outcome.WrittenExtensions.end();
			if (!written) {
				std::error_code error;
				std::filesystem::remove(WithExtension(sourcePath, extension), error);
			}
		}

		outcome.Succeeded = true;
		return outcome;
	}
} // namespace AssetConverter
