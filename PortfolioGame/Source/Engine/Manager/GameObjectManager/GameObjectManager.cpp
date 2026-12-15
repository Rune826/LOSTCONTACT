//! @file GameObjectManager.cpp
//! @brief GameObjectManagerの実装

#include "GameObjectManager.h"
#include "../../GameObject/GameObject.h"
#include "../../Renderer/AmbientOcclusionRenderer/AmbientOcclusionRenderer.h"
#include "../../Renderer/Renderer.h"

namespace Engine {
	namespace Manager {
		//----------------------------------------------------------------------------
		//! 全てのGameObjectを、登録順に更新する。
		//----------------------------------------------------------------------------
		void GameObjectManager::Update(float deltaTime)
		{
			// Sceneの生成順を保ち、各GameObject内ではComponentの追加順で更新する。
			for (const auto& obj : m_gameObjects) {
				if (obj) {
					obj->Update(deltaTime);
				}
			}
		}

		//----------------------------------------------------------------------------
		//! 衝突の解決の後に、全てのGameObjectのLateUpdateを登録順に呼ぶ。
		//----------------------------------------------------------------------------
		void GameObjectManager::LateUpdate(float deltaTime)
		{
			// 通常更新と衝突解決後のGameObjectを順番に更新する。
			for (const auto& obj : m_gameObjects) {
				if (obj) {
					obj->LateUpdate(deltaTime);
				}
			}
		}

		//----------------------------------------------------------------------------
		//! 全てのGameObjectを、不透明 → 半透明の順で描く。
		//----------------------------------------------------------------------------
		void GameObjectManager::Draw()
		{
			Draw(nullptr);
		}

		//----------------------------------------------------------------------------
		//! filterがtrueを返す物だけを、Drawと同じ順（不透明 → 半透明）で描く。
		//! @detail 環境光の遮蔽（SSAO）を使う時は、不透明物を深度の下描きと本番の2回描く。
		//! 描き終えたら、深度の書き込みと合成を既定の状態へ戻す。
		//----------------------------------------------------------------------------
		void GameObjectManager::Draw(const std::function<bool(GameObject&)>& filter)
		{
			// Object単位ではなくScene全体をPass分けし、半透明物が不透明物より先に描かれないようにする。
			// 既存のテクスチャ透過を保ちながら、まず深度を書き込む不透明物を描画する。
			Renderer::SetBlendState(BS_ALPHABLEND);
			Renderer::SetDepthMode(DepthMode::ReadWrite);
			// 環境光の遮蔽（SSAO）を使う時は、先に不透明物の深度だけを描く（深度の下描き）。
			// その深度から遮蔽を求めて、下の本番の描画で、光の計算のシェーダーが読む。
			// カメラの行列は、どちらのループでも最初に描かれるカメラが設定する。
			// 影の地図・反射のプローブを撮っている時は、BeginDepthPrepass が false を返すので、下描きをしない。
			if (AmbientOcclusionRenderer::BeginDepthPrepass()) {
				for (const auto& obj : m_gameObjects) {
					if (obj && (!filter || filter(*obj))) {
						obj->Draw(Component::RenderPass::Opaque);
					}
				}
				AmbientOcclusionRenderer::EndDepthPrepass();
			}
			for (const auto& obj : m_gameObjects) {
				if (obj && (!filter || filter(*obj))) {
					obj->Draw(Component::RenderPass::Opaque);
				}
			}
			// 半透明物には遮蔽を使わない（下描きに入っていないので、後ろの物の遮蔽を読んでしまう）。
			AmbientOcclusionRenderer::EndOpaque();

			// 半透明物は不透明物のあとに描き、奥の深度を読みつつ深度自体は上書きしない。
			Renderer::SetDepthMode(DepthMode::ReadOnly);
			for (const auto& obj : m_gameObjects) {
				if (obj && (!filter || filter(*obj))) {
					obj->Draw(Component::RenderPass::Transparent);
				}
			}

			// 次の描画処理へ状態を漏らさないよう、既定状態へ戻す。
			Renderer::SetDepthMode(DepthMode::ReadWrite);
			Renderer::SetBlendState(BS_ALPHABLEND);
		}

		//----------------------------------------------------------------------------
		//! 影を落とす物だけを描く。
		//! @detail 不透明の描画だけを行う（半透明の物・粒子は影を落とさない）。
		//! Renderer::BeginShadowPass と EndShadowPass の間で呼ぶ。
		//----------------------------------------------------------------------------
		void GameObjectManager::DrawShadowCasters()
		{
			DrawShadowCasters(nullptr);
		}

		//----------------------------------------------------------------------------
		//! 影を落とす物のうち、filterがtrueを返した物だけを描く。
		//! @detail 不透明の描画だけを行う。描き終えたら、合成を既定の状態へ戻す。
		//----------------------------------------------------------------------------
		void GameObjectManager::DrawShadowCasters(const std::function<bool(GameObject&)>& filter)
		{
			// 光からの距離（深度）を書くだけなので、不透明の描画だけを行う。
			Renderer::SetBlendState(BS_NONE);
			Renderer::SetDepthMode(DepthMode::ReadWrite);
			for (const auto& obj : m_gameObjects) {
				if (obj && (!filter || filter(*obj))) {
					obj->Draw(Component::RenderPass::Opaque);
				}
			}
			Renderer::SetBlendState(BS_ALPHABLEND);
		}
	} // namespace Manager
} // namespace Engine
