#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "../../Engine/Resource/Model/ModelResource.h"
#include "../../Engine/Utility/CommonTypes.h"

namespace Game {
	namespace Utility {
		// カプセルを組んだ人型（企画書「見た目（初版の値）」）の骨格・部位の形・ポーズの計算。
		// 関節の親子関係・関節の位置・カプセルの配置は、GM31の授業の「ワンスキン人型」（CHumanSkeleton / CHumanMesh）を元にしている。
		// 各部位は1つの関節にだけ付く（ウェイト1）ので、部位ごとのモデルへ関節の行列を掛けるだけで動かせる。
		// 単位は「モデル単位」（腰が原点、+X=右・+Y=上・+Z=前、靴の底から頭の上まで166.5）。描くときにScaleで縮める。
		namespace HumanFigure {
			enum class Joint : int {
				Root,		// 全体の基準。腰の高さと体全体の向き
				Hip,		// 腰（親: Root）
				Spine,		// 背骨（親: Hip）
				Head,		// 頭（親: Spine）
				ShoulderL,	// 左肩（親: Spine）
				ElbowL,		// 左ひじ（親: ShoulderL）
				FistL,		// 左こぶし（親: ElbowL）
				ShoulderR,	// 右肩（親: Spine）
				ElbowR,		// 右ひじ（親: ShoulderR）
				FistR,		// 右こぶし（親: ElbowR）
				ThighL,		// 左もも（親: Hip）
				KneeL,		// 左ひざ（親: ThighL）
				ShoeL,		// 左靴（親: KneeL）
				ThighR,		// 右もも（親: Hip）
				KneeR,		// 右ひざ（親: ThighR）
				ShoeR,		// 右靴（親: KneeR）
				Count
			};
			constexpr int JointCount = static_cast<int>(Joint::Count);

			// 立った時の腰の高さ（靴の底から）と、頭の上（腰から）。背丈は2つの和。
			constexpr float StandingHipHeight = 84.0f;
			constexpr float HeadTopAboveHip = 82.5f;
			constexpr float ModelHeight = StandingHipHeight + HeadTopAboveHip;
			// 脚の長さ（もも・すね）と、足首の関節から靴の底まで。
			constexpr float ThighLength = 38.05f;
			constexpr float ShinLength = 34.01f;
			constexpr float AnkleToSole = 12.0f;
			// 座った時に腰を置く高さ（骨盤の下端）。
			constexpr float SittingHipHeight = 16.0f;

			// 各関節の回転（ラジアン。X・Y・Zの順に、ロール→ピッチ→ヨーで掛ける）と、腰の高さ。
			// Xを正にすると、上を向いた骨は前へ、下を向いた骨は後ろへ倒れる。
			struct Pose {
				std::array<Engine::Vector3, JointCount> Rotations{};
				float HipHeight = StandingHipHeight;	// 靴の底（床）から腰までの高さ（モデル単位）
			};

			// 部位の色分け。
			enum class Role : int {
				Skin,		// 頭（主人公は頭巾）
				Torso,		// 胴
				Pelvis,		// 腰
				Arm,		// 上腕・前腕
				Hand,		// こぶし
				Leg,		// もも・すね
				Foot,		// 靴
				Accent,		// 主人公のゴーグル
				Horn,		// 鬼の角
				Eyes,		// 鬼の目
				Weapon,		// 麻酔銃
				Face,		// 主人公の顔（頭巾から出ている所）
			};

			// 1つの部位。どの関節に付くか、色分け、形（モデル単位の頂点）。
			struct PartDefinition {
				const char* Name = "";
				Joint Bone = Joint::Root;
				Role ColorRole = Role::Torso;
				std::vector<Engine::Resource::ModelVertex> Vertices;
				std::vector<uint32_t> Indices;
			};

			// 人の体の15部位（頭・胴・腰・左右の上腕・前腕・こぶし・もも・すね・靴）。
			std::vector<PartDefinition> CreateBodyParts();
			// 主人公の顔とゴーグル、鬼の2本の角と目、右手の麻酔銃。
			std::vector<PartDefinition> CreateGoggleParts();
			std::vector<PartDefinition> CreateOniParts();
			PartDefinition CreateTranquilizerPart();
			// 足元の丸い影（床に平行な円盤。半径radius、ワールド単位のまま使う）。
			PartDefinition CreateShadowDisc(float radius);

			// ポーズから、関節ごとの行列（バインド姿勢の頂点→ポーズを付けた頂点。腰の高さも含む）を求める。
			void ComputeSkinMatrices(const Pose& pose, std::array<Engine::Matrix4x4, JointCount>& out);
			// 腿・ひざの角度から、どちらかの足の裏が床に着く腰の高さを求める（足首は床と平行に保つ前提）。
			float ComputeGroundedHipHeight(const Pose& pose) noexcept;
			// バインド姿勢での頭の上と、左右の靴の底（つま先寄り）の点。高さを測る時に使う。
			Engine::Vector3 GetHeadTopPoint() noexcept;
			Engine::Vector3 GetSolePoint(bool left) noexcept;
		} // namespace HumanFigure
	} // namespace Utility
} // namespace Game
