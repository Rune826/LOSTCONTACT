//! @file RenderPreparation.h
//! @brief ふつうの描画の前の準備（影の地図・場所ごとの明かり・反射のプローブ）を行うRenderPreparation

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
	//! ふつうの描画（SceneManager::Draw）の前の準備。
	//! @detail 影の地図・場所ごとの明かり・反射のプローブを、描き直しが要る所だけ描いて、シェーダーへ渡す。
	//! Game::Drawが毎フレーム1回呼ぶ。
	//! 今のフレームの物を、明かり・プローブ・動かない物・動く物に分けて持ち、どの準備もその仕分けを使う。
	//! 明かりの影の地図を焼き直すかを決める「動かない物の配置のしるし」と、明かりを選び直したかも、フレームをまたいで持つ。
	class RenderPreparation {
	public:
		//  描画設定の反映 → 物の仕分け → 平行光源の影 → 場所ごとの明かりの影と値 → 反射のプローブ の順に行う。
		//! @retval true  動かない物の配置が前のフレームと違った（焼いた影は、ここで描き直させる。経路探索のメッシュは呼ぶ側が合わせる）
		//! @retval false 動かない物の配置は前のフレームと同じ
		bool Prepare();

	private:
		//! 影を描くために、今のフレームの物を分けて持つ。
		//! @detail 分け方は次のとおり。
		//! @code{.unparsed}
		//!   明かり　　：LocalLightを持つ物
		//!   動く物　　：動く当たり判定を持つ物と、骨で動かすモデルの物（Player・Enemy）。毎フレーム位置や姿勢が変わる
		//!   動かない物：見た目のモデルを持つ、それ以外の物（壁・床・柱・箱・小物・照明器具）
		//! @endcode
		//! カメラや進行役のように、描かれない物はどれにも入れない（カメラは毎フレーム動くので、動かない物に数えると、
		//! 動くたびに全部の影を焼き直すことになる）。
		//! 中身は、そのフレームのPrepareの中でだけ使う（次のフレームまでに物が消えても、読まない）。
		struct RenderLists {
			std::vector<Engine::Component::LocalLight*> Lights;				//!< 明かり（LocalLight）
			std::vector<Engine::Component::ReflectionProbe*> Probes;		//!< 反射のプローブ
			std::vector<Engine::GameObject*> StaticObjects;					//!< 動かない物
			std::vector<Engine::GameObject*> MovingObjects;					//!< 動く物
		};

		//  今のフレームの物を、明かり・プローブ・動かない物・動く物に仕分ける。
		//! @retval true  動かない物の配置が前のフレームと違った
		//! @retval false 動かない物の配置は前のフレームと同じ
		bool GatherRenderLists();
		//  影を落とさせる動かない物かを調べる。
		//! @param [in] object 調べる物
		//! @retval true  影を落とさせる
		//! @retval false 動かない物でない、または描画設定で外す床に張り付いた薄い物
		bool IsStaticShadowCaster(Engine::GameObject& object) const;
		//  平行光源の影を描く。
		void UpdateDirectionalShadow();
		//  明かりの値を集めて、Rendererへ渡す。
		//! @param [in] origin         明かりが上限より多い時に、近い順に選ぶ基準の位置
		//! @param [in] includeFlashes trueなら、一瞬だけ光る明かり（銃口の閃光）を先に入れる
		//! @retval true  上限より多かったので、選んで減らした
		//! @retval false 全部を渡した
		bool SendLocalLights(const Engine::Vector3& origin, bool includeFlashes = true);
		//  場所ごとの明かりの影を描いてから、値を渡す。
		void UpdateLocalLights();
		//  反射のプローブの古くなった物を撮り直してから、まとめて渡す。
		void UpdateReflectionProbes();

		RenderLists m_lists;						//!< 今のフレームの物の仕分け
		std::uint64_t m_lastStaticHash = 0;		//!< 前のフレームの、動かない物の配置のしるし
		//! 今のフレームで、明かりを上限まで選んで減らしたか（プローブを撮る時に選び直すか）。
		bool m_isLocalLightsReduced = false;

		//--------------------------------------------------------------
		//! @name 作業用の配列
		//! @detail 毎フレーム中身を作り直す。そのたびに確保し直さないよう、持ち続ける。
		//--------------------------------------------------------------
		//!@{

		std::vector<Engine::ShadowMapRenderer::ShadowCaster> m_movingCasters;	//!< 平行光源の影を描き足す、動く物の範囲
		std::vector<std::pair<float, Engine::LocalLightData>> m_lightEntries;	//!< 基準の位置からの距離の2乗と、明かりの値
		std::vector<Engine::LocalLightData> m_selectedLights;					//!< Rendererへ渡す明かりの値
		std::vector<Engine::GameObject*> m_nearMovers;							//!< 明かりの照らす範囲へ入っている動く物
		std::vector<Engine::ReflectionProbeRenderer::ProbeData> m_probeData;	//!< Rendererへ渡すプローブの値

		//!@}
	};
} // namespace Game
