//! @file SceneBase.h
//! @brief シーンの基底クラスSceneBase

#pragma once
namespace Engine {
	namespace Scene {
		//! SceneManagerが具象Sceneの種類に依存せず、同じライフサイクルで扱うための基底クラス。
		//! @detail 生成物の所有と終了時の参照解除は、各具象Sceneが責任を持つ。
		class SceneBase
		{
		public:
			SceneBase() = default;
			virtual ~SceneBase() = default;
			//! 初期化処理。
			virtual void Init() = 0;
			//! 更新処理。
			//! @param [in] deltaTime 前のフレームからの経過秒数
			virtual void Update(float deltaTime) = 0;
			//! 描画処理。
			virtual void Draw() = 0;
			//! 終了処理。
			virtual void Uninit() = 0;
		};
	} // namespace Scene
} // namespace Engine
