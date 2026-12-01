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
		// 警備兵が経路を引くための、今のステージのナビゲーションメッシュを1つ持つ。
		// Sceneが物を全部置いた後に組み立て（GameScene::OnBuild）、エディタで止めたまま壁や箱を動かした時は作り直す
		// （描画の準備で動かない物の配置の「しるし」が変わったと気づいたら、次のGame::UpdateがRebuildIfChangedを呼ぶ）。Sceneの終了時に捨てる。
		// 歩く者の大きさは警備兵の体（半径15・背丈90）に合わせる。
		class NavigationManager : public Engine::NonCopyable {
		public:
			static NavigationManager& Instance() {
				static NavigationManager instance;
				return instance;
			}

			// 今のシーンの動かない当たり判定から組み立てる。床が無ければ空のメッシュになる。
			void Build();
			// 組み立てに使う当たり判定の置き方が、前に組み立てた時と違えば組み立て直す。組み立て直したらtrue。
			// メッシュを持っていない時（Sceneが無い・終わった）は何もしない。
			bool RebuildIfChanged();
			// メッシュを捨てる（Sceneの終了時）。
			void Clear() noexcept;

			// 使えるメッシュを持っているか。持っていない時、警備兵は経路を引かずにまっすぐ向かう。
			bool HasMesh() const noexcept { return m_hasMesh && !m_mesh.IsEmpty(); }
			const Engine::Navigation::NavMesh& GetMesh() const noexcept { return m_mesh; }
			// 経路を引く（NavMesh::FindPath）。メッシュを持っていなければfalse。
			bool FindPath(const Engine::Vector3& from, const Engine::Vector3& to, std::vector<Engine::Vector3>& outPoints) const;
			// メッシュから見分けた出入口と部屋（組み立てる・作り直す時に一緒に作る）。
			const Engine::Navigation::NavMeshRegions& GetRegions() const noexcept { return m_regions; }
			// メッシュの縁から作った物陰の候補点（組み立てる・作り直す時に一緒に作る）。
			const Engine::Navigation::NavMeshCoverPoints& GetCoverPoints() const noexcept { return m_coverPoints; }

			// 直前の組み立ての規模と、これまでに組み立てた回数（調査・自己検証用）。
			const Engine::Navigation::NavMeshBuildStats& GetLastBuildStats() const noexcept { return m_stats; }
			std::uint32_t GetBuildCount() const noexcept { return m_buildCount; }

			// メッシュの長方形の縁と、出入口の線・部屋の探す地点・物陰の候補点を、エディタのギズモとして床の上に描く（NavMeshGizmoのOnDrawGizmosから呼ぶ）。
			void DrawGizmos() const;

		private:
			NavigationManager();

			Engine::Navigation::NavMeshBuildSettings m_settings;
			Engine::Navigation::NavMesh m_mesh;
			Engine::Navigation::NavMeshRegionSettings m_regionSettings;
			Engine::Navigation::NavMeshRegions m_regions;
			Engine::Navigation::NavMeshCoverSettings m_coverSettings;
			Engine::Navigation::NavMeshCoverPoints m_coverPoints;
			Engine::Navigation::NavMeshBuildStats m_stats;
			std::uint64_t m_signature = 0;		// 組み立てた時の当たり判定の置き方のしるし
			std::uint32_t m_buildCount = 0;
			bool m_hasMesh = false;
		};
	} // namespace Manager
} // namespace Game
