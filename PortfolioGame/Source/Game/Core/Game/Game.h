#pragma once

#include "../../../Engine/Application/IApplicationClient.h"
#include "../RenderPreparation/RenderPreparation.h"

namespace Game {
	// Engineの各Managerを決められた順番で初期化・更新・描画・破棄するゲーム全体の窓口。
	// Applicationから1つだけ利用するため、Singletonとして保持する。
	class Game : public Engine::IApplicationClient {
	public:
		// ゲームのインスタンスを取得するための静的メソッド
		static Game& Instance() {
			static Game instance;
			return instance;
		}

		// Manager間の依存順を守って、1フレーム分の処理を進める。
		void Init() override;
		void Update(float deltaTime);
		void Draw();
		void Uninit() override;

		// Applicationのメッセージループから呼ばれる1フレーム処理。
		void RunFrame() override;

		// 窓を閉じる前に、シーンエディタの保存していない変更を確かめる（Debugビルドだけ）。
		bool CanClose() override;
	private:
		// デフォルトコンストラクタ
		Game() = default;

		// コピーコンストラクタ・コピー代入演算子を削除
		Game(const Game&) = delete;
		Game& operator=(const Game&) = delete;

		bool m_isInitialized = false;	// Rendererを作れて、全Managerを初期化できたか（できなければ何も動かさずに閉じる）
		RenderPreparation m_renderPreparation;	// ふつうの描画の前の準備（影・明かり・反射のプローブ）
		bool m_isStaticLayoutChanged = false;	// 描画の準備で、動かない物の配置が変わったと気づいたか（次のUpdateで経路探索のメッシュを合わせる）
	};
} // namespace Game
