#pragma once

#include "../../Engine/Application/IApplicationClient.h"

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
	private:
		// デフォルトコンストラクタ
		Game() = default;

		// コピーコンストラクタ・コピー代入演算子を削除
		Game(const Game&) = delete;
		Game& operator=(const Game&) = delete;
	};
} // namespace Game
