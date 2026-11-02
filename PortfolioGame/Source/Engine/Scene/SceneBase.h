#pragma once
namespace Engine {
	namespace Scene {
		// SceneManagerが具象Sceneの種類に依存せず、同じライフサイクルで扱うための基底クラス。
		// 生成物の所有と終了時の参照解除は、各具象Sceneが責任を持つ。
		class SceneBase
		{
		public:
			SceneBase() = default;
			virtual ~SceneBase() = default;
			virtual void Init() = 0;	// 初期化処理
			virtual void Update(float deltaTime) = 0;	// 更新処理
			virtual void Draw() = 0;	// 描画処理
			virtual void Uninit() = 0;	// 終了処理
		};
	} // namespace Scene
} // namespace Engine
