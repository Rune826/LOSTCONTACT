//! @file NavigationManager.h
//! @brief Enemyが経路を引くための、今のステージのナビゲーションメッシュを持つNavigationManager

#pragma once

#include <cstdint>
#include <vector>

#include "../../../Engine/Navigation/NavMesh/NavMesh.h"
#include "../../../Engine/Navigation/NavMeshBuilder/NavMeshBuilder.h"
#include "../../../Engine/Navigation/NavMeshCoverPoints/NavMeshCoverPoints.h"
#include "../../../Engine/Navigation/NavMeshRegions/NavMeshRegions.h"
#include "../../../Engine/Utility/CommonTypes.h"
#include "../../../Engine/Utility/NonCopyable.h"

namespace Game {
	namespace Manager {
		//! Enemyが経路を引くための、今のステージのナビゲーションメッシュを1つ持つ。
		//! @detail Sceneが物を全部置いた後に組み立てる（GameScene::OnBuild）。Sceneの終了時に捨てる。
		//! エディタで止めたまま壁や箱を動かした時は作り直す
		//! （描画の準備で動かない物の配置の「しるし」が変わったと気づいたら、次のGame::UpdateがRebuildIfChangedを呼ぶ）。
		//! 歩く者の大きさはEnemyの体（半径15・背丈90）に合わせる。
		class NavigationManager : public Engine::NonCopyable {
		public:
			//! NavigationManagerのインスタンスを取得する静的メソッド。
			//! @return ただ1つのNavigationManager
			static NavigationManager& Instance() {
				static NavigationManager instance;
				return instance;
			}

			//  今のシーンの動かない当たり判定から組み立てる。
			void Build();
			//  組み立てに使う当たり判定の置き方が、前に組み立てた時と違えば組み立て直す。
			//! @retval true  組み立て直した
			//! @retval false 置き方が変わっていない・メッシュを持っていない（Sceneが無い・終わった）ので、何もしなかった
			bool RebuildIfChanged();
			//  メッシュを捨てる（Sceneの終了時）。
			void Clear() noexcept;

			//! 使えるメッシュを持っているかを返す。
			//! @detail 持っていない時、Enemyは経路を引かずにまっすぐ向かう。
			//! @retval true  空でないメッシュを持っている
			//! @retval false 持っていない・空
			bool HasMesh() const noexcept { return m_hasMesh && !m_mesh.IsEmpty(); }
			//! 今のメッシュを返す。
			//! @return 今のメッシュ。持っていない時は空
			const Engine::Navigation::NavMesh& GetMesh() const noexcept { return m_mesh; }
			//  経路を引く（NavMesh::FindPath）。
			//! @param [in]  from      出発の位置
			//! @param [in]  to        行き先の位置
			//! @param [out] outPoints 通る点の並び。メッシュを持っていなければ空にする
			//! @retval true  経路を引けた
			//! @retval false メッシュを持っていない・経路が無い
			bool FindPath(const Engine::Vector3& from, const Engine::Vector3& to, std::vector<Engine::Vector3>& outPoints) const;
			//! メッシュから見分けた出入口と部屋を返す。
			//! @detail 組み立てる・作り直す時に一緒に作る。
			//! @return 出入口と部屋
			const Engine::Navigation::NavMeshRegions& GetRegions() const noexcept { return m_regions; }
			//! メッシュの縁から作った物陰の候補点を返す。
			//! @detail 組み立てる・作り直す時に一緒に作る。
			//! @return 物陰の候補点
			const Engine::Navigation::NavMeshCoverPoints& GetCoverPoints() const noexcept { return m_coverPoints; }

			//! 直前の組み立ての規模を返す（調査・自己検証用）。
			//! @return 直前の組み立ての規模
			const Engine::Navigation::NavMeshBuildStats& GetLastBuildStats() const noexcept { return m_stats; }
			//! これまでに組み立てた回数を返す（調査・自己検証用）。
			//! @return これまでに組み立てた回数
			std::uint32_t GetBuildCount() const noexcept { return m_buildCount; }

			//  メッシュと、出入口・部屋・物陰の候補点を、エディタのギズモとして床の上に描く。
			void DrawGizmos() const;

		private:
			//  歩く者の大きさをEnemyの体に合わせて作る。
			NavigationManager();

			Engine::Navigation::NavMeshBuildSettings m_settings;		//!< メッシュの組み立ての設定（歩く者の大きさなど）
			Engine::Navigation::NavMesh m_mesh;							//!< 今のメッシュ
			Engine::Navigation::NavMeshRegionSettings m_regionSettings;	//!< 出入口と部屋を見分ける設定
			Engine::Navigation::NavMeshRegions m_regions;				//!< メッシュから見分けた出入口と部屋
			Engine::Navigation::NavMeshCoverSettings m_coverSettings;	//!< 物陰の候補点を作る設定
			Engine::Navigation::NavMeshCoverPoints m_coverPoints;		//!< メッシュの縁から作った物陰の候補点
			Engine::Navigation::NavMeshBuildStats m_stats;				//!< 直前の組み立ての規模
			std::uint64_t m_signature = 0;		//!< 組み立てた時の当たり判定の置き方のしるし
			std::uint32_t m_buildCount = 0;		//!< これまでに組み立てた回数
			bool m_hasMesh = false;				//!< 組み立てでメッシュを作れたか
		};
	} // namespace Manager
} // namespace Game
