//! @file Game.h
//! @brief ゲーム全体の窓口のGame

#pragma once

#include "../../../Engine/Application/IApplicationClient.h"
#include "../RenderPreparation/RenderPreparation.h"

namespace Game {
	//! Engineの各Managerを決められた順番で初期化・更新・描画・破棄するゲーム全体の窓口。
	//! @detail Applicationから1つだけ利用するため、Singletonとして保持する。
	//! Init・Update・Draw・Uninitは、Manager間の依存順を守って処理を進める。
	class Game : public Engine::IApplicationClient {
	public:
		//! ゲームのインスタンスを返す。
		//! @return ただ1つのGame
		static Game& Instance() {
			static Game instance;
			return instance;
		}

		void Init() override;
		//  1フレーム分、入力・Scene・粒子・衝突・LateUpdate・音を、依存順に更新する。
		//! @param [in] deltaTime 進める時間（秒）
		void Update(float deltaTime);
		//  1フレーム分、描画の準備・3DのScene・ImGuiを描き、画面へ出す。
		void Draw();
		void Uninit() override;

		//  Applicationのメッセージループから呼ばれる1フレーム処理。
		void RunFrame() override;

		//  窓を閉じる前に、シーンエディタの保存していない変更を確かめる（Debugビルドだけ）。
		//! @retval true  閉じてよい
		//! @retval false 閉じない
		bool CanClose() override;
	private:
		Game() = default;

		//! Singletonなので、コピーさせない。
		Game(const Game&) = delete;
		//! Singletonなので、コピーさせない。
		Game& operator=(const Game&) = delete;

		//! Rendererを作れて、全Managerを初期化できたか（できなければ何も動かさずに閉じる）。
		bool m_isInitialized = false;
		RenderPreparation m_renderPreparation;	//!< ふつうの描画の前の準備（影・明かり・反射のプローブ）
		//! 描画の準備で、動かない物の配置が変わったと気づいたか（次のUpdateで経路探索のメッシュを合わせる）。
		bool m_isStaticLayoutChanged = false;
	};
} // namespace Game
