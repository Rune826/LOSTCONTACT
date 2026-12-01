#pragma once

#include <memory>
#include <vector>

#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Utility/CommonTypes.h"

namespace Engine {
	namespace Component {
		class Transform;
	}
}

namespace Game {
	namespace Component {
		class EnemyController;
		class PlayerController;
		class PlayerHealth;
		class PlayerHiding;
	}

	namespace Prefab {
		struct PropDefinition;

		// 部屋の物の組み立て方。どれも原点に、その種類の初期の拡大率で作る。
		// 位置・向き・拡大率は、作った後にマップの値（Transform）で決まる。

		// 見た目は、SFのモジュールキット（Assets/Stage/SciFiKit）の部品。当たり判定の大きさは、以前のBuilding Kitの時と同じ。

		// 床。上面がY=0になるのは、マップで厚みの分だけ下げて置くため。
		std::unique_ptr<Engine::GameObject> CreateFloor();
		// 壁。Z方向に長いので、横の辺ではY軸へ90度回して置く。hasWindowなら窓のある壁。表と裏の両面に板を置く。
		std::unique_ptr<Engine::GameObject> CreateWall(bool hasWindow);
		// 壁の接合部に立てる細い柱。
		std::unique_ptr<Engine::GameObject> CreatePillar();
		// 目標地点の見た目（床の印と、半透明の柱）。当たり判定は持たず、クリアの判定はStageFlowが位置で行う。
		std::unique_ptr<Engine::GameObject> CreateGoalMarker();
		// 物陰の箱（企画書「ステージ（初版の値）」：腰の高さの箱、高さ60）。
		std::unique_ptr<Engine::GameObject> CreateCrate();
		// 隠れ場所（ロッカー）。正面は+Zで、向きはTransformの回転で決める。
		std::unique_ptr<Engine::GameObject> CreateHidingSpot();
		// 平行光源。位置を持たず、Rendererの光を調整するだけ。
		std::unique_ptr<Engine::GameObject> CreateLight();
		// 小物（PrefabKind.hの表の1行）。キットの部品を1つ、表の拡大率で置く。底が原点より下にある部品は、底が床に付くよう上げる。
		// 当たり判定を持つ小物は、読んだモデルを包む箱を、壁や箱と同じ設定で付ける。
		std::unique_ptr<Engine::GameObject> CreateProp(const PropDefinition& definition);
		// 照明（場所ごとの明かり）。置いた位置から真下を照らすスポットライトと、照明器具の見た目。当たり判定は持たない。
		std::unique_ptr<Engine::GameObject> CreateLamp();
		// 反射のプローブ（IBL）。置いた位置から周りの景色を撮り、箱の中の物の環境光と映り込みに使う。見た目も当たり判定も持たない。
		std::unique_ptr<Engine::GameObject> CreateReflectionProbe();

		// ステージの決着（StageFlow）と結果表示・リトライ。主人公と鬼のLateUpdateの後で判定するため、それらより後に作る。
		// 引数はどれも非所有参照で、作った物はこれらより先に破棄する。goalHalfSizeは目標地点の印の半分の幅。
		std::unique_ptr<Engine::GameObject> CreateStageFlow(
			Engine::Component::Transform* player,
			Game::Component::PlayerController* playerController,
			Game::Component::PlayerHiding* playerHiding,
			Game::Component::PlayerHealth* playerHealth,
			const Engine::Vector3& goalCenter,
			float goalHalfSize,
			const std::vector<Game::Component::EnemyController*>& enemies);

		// SFのモジュールキット（Assets/Stage/SciFiKit。Quaternius Modular Sci-Fi MegaKit、CC0）の確認用の小部屋（--kitpreview）。
		// originを床の中心にして、3×3マス（1マス150）の部屋を組む。南（-Z）の壁は置かず、そこから中を見られる。
		// 小物は、表（PrefabKind）にある物を全部並べる（ステージへ置く時と同じ作りなので、当たり判定を持つ小物は物陰として試せる）。
		// 壁は見た目だけで、ほかに床の当たり判定を持つ。名前と種類は付けないので、保存もヒエラルキーへの表示もされない。
		std::vector<std::unique_ptr<Engine::GameObject>> CreateSciFiKitTrialRoom(const Engine::Vector3& origin);

#ifdef _DEBUG
		// 自己検証で使う灰色の箱。床の下へ退かして作り、自己検証が使う時だけ所定の位置へ動かす。名前と種類は付けない。
		// 低い物陰（幅80・高さ60・厚さ10。しゃがめば視線が通らない高さ）。
		std::unique_ptr<Engine::GameObject> CreateSelfTestLowCover();
		// カバーで角を回り込む確認用の高い箱（60×110×60。どの面にも体が全部隠れる）。
		std::unique_ptr<Engine::GameObject> CreateSelfTestCornerBox();
		// 仮の壁（大きさを決めて作る。高さは警備兵の背丈より高くする）。出口を押さえる確認用の小部屋を組む。
		std::unique_ptr<Engine::GameObject> CreateSelfTestWallPiece(const Engine::Vector3& size);
#endif
	} // namespace Prefab
} // namespace Game
