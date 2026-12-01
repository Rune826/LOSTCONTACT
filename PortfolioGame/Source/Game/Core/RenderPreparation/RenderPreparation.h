#pragma once

#include <cstdint>
#include <utility>
#include <vector>

#include "../../../Engine/Renderer/ReflectionProbeRenderer/ReflectionProbeRenderer.h"
#include "../../../Engine/Renderer/Renderer.h"
#include "../../../Engine/Renderer/ShadowMapRenderer/ShadowMapRenderer.h"

namespace Engine {
	class GameObject;
	namespace Component {
		class LocalLight;
		class ReflectionProbe;
	}
}

namespace Game {
	// ふつうの描画（SceneManager::Draw）の前の準備。影の地図・場所ごとの明かり・反射のプローブを、描き直しが要る所だけ描いて、
	// シェーダーへ渡す。Game::Drawが毎フレーム1回呼ぶ。
	// 今のフレームの物を、明かり・プローブ・動かない物・動く物に分けて持ち、どの準備もその仕分けを使う。
	// 明かりの影の地図を焼き直すかを決める「動かない物の配置のしるし」と、明かりを選び直したかも、フレームをまたいで持つ。
	class RenderPreparation {
	public:
		// 描画設定の反映 → 物の仕分け → 平行光源の影 → 場所ごとの明かりの影と値 → 反射のプローブ の順に行う。
		// 動かない物の配置が前のフレームと違った時はtrueを返す（焼いた影は、ここで描き直させる。経路探索のメッシュは呼ぶ側が合わせる）。
		bool Prepare();

	private:
		// 影を描くために、今のフレームの物を分けて持つ。
		//   明かり　　：LocalLightを持つ物
		//   動く物　　：動く当たり判定を持つ物と、骨で動かすモデルの物（プレイヤー・警備兵）。毎フレーム位置や姿勢が変わる
		//   動かない物：見た目のモデルを持つ、それ以外の物（壁・床・柱・箱・小物・照明器具）
		// カメラや進行役のように、描かれない物はどれにも入れない（カメラは毎フレーム動くので、動かない物に数えると、
		// 動くたびに全部の影を焼き直すことになる）。
		// 中身は、そのフレームのPrepareの中でだけ使う（次のフレームまでに物が消えても、読まない）。
		struct RenderLists {
			std::vector<Engine::Component::LocalLight*> Lights;
			std::vector<Engine::Component::ReflectionProbe*> Probes;
			std::vector<Engine::GameObject*> StaticObjects;
			std::vector<Engine::GameObject*> MovingObjects;
		};

		// 物を仕分ける。動かない物の配置が前のフレームと違った時はtrueを返す。
		bool GatherRenderLists();
		// 影を落とさせる動かない物か（描画設定で、床に張り付いた薄い物を外す）。
		bool IsStaticShadowCaster(Engine::GameObject& object) const;
		// 平行光源の影。
		void UpdateDirectionalShadow();
		// 明かりの値を集めて、Rendererへ渡す（上限より多ければ、originに近い順に選ぶ）。選んで減らした時はtrue。
		bool SendLocalLights(const Engine::Vector3& origin, bool includeFlashes = true);
		// 場所ごとの明かりの影を描いてから、値を渡す。
		void UpdateLocalLights();
		// 反射のプローブ。古くなった物を撮り直してから、まとめて渡す。
		void UpdateReflectionProbes();

		RenderLists m_lists;
		std::uint64_t m_lastStaticHash = 0;		// 前のフレームの、動かない物の配置のしるし
		bool m_isLocalLightsReduced = false;		// 今のフレームで、明かりを上限まで選んで減らしたか（プローブを撮る時に選び直すか）

		// 毎フレーム中身を作り直す作業用の配列（そのたびに確保し直さないよう、持ち続ける）。
		std::vector<Engine::ShadowMapRenderer::ShadowCaster> m_movingCasters;
		std::vector<std::pair<float, Engine::LocalLightData>> m_lightEntries;
		std::vector<Engine::LocalLightData> m_selectedLights;
		std::vector<Engine::GameObject*> m_nearMovers;
		std::vector<Engine::ReflectionProbeRenderer::ProbeData> m_probeData;
	};
} // namespace Game
