//! @file CharacterPreview.h
//! @brief キャラクターのモデルとモーションを確かめるCharacterPreviewコンポーネント

#pragma once

#include <memory>
#include <vector>

#include "../../../Engine/Component/Component.h"

namespace Engine {
	namespace Component {
		class Animator;
		class Transform;
	}
	namespace Resource {
		class AnimationClipResource;
	}
}

namespace Game {
	namespace Component {
		//! キャラクターのモデルとモーションの確認用（`--charpreview`）。
		//! @detail スキンモデルを1体、その場に立たせて、渡したクリップを順に切り替えながら再生する。
		//! 全身を見られるよう、その場でゆっくり回す。
		//! 読み込み・スキニング・クリップの切り替えを、ゲームの画面で確かめるための物で、
		//! Player・Enemyの見た目（CharacterFigure）は変えない。
		class CharacterPreview final : public Engine::Component::Component {
		public:
			//  起動引数に `--charpreview` があるかを返す。
			//! @retval true  `--charpreview` がある
			//! @retval false 無い
			static bool IsRequested() noexcept;

			//  再生するAnimatorとクリップを受け取って作る。
			//! @param [in] animator       クリップを再生するAnimator。同じGameObjectが所有する。nullptrなら何もしない
			//! @param [in] clips          順に再生するクリップ
			//! @param [in] secondsPerClip 1つのクリップを再生する秒数。この秒数ごとに次のクリップへ切り替える
			//! @param [in] upperLayer     上半身のクリップを再生するレイヤー。0以上の時だけupperClipを再生する
			//! @param [in] upperClip      upperLayerで再生するクリップ。重みを0〜1でゆっくり往復させる
			//! （下半身は順に切り替わるクリップ、上半身だけ別のクリップ、の混ざり方を見る）
			CharacterPreview(
				Engine::Component::Animator* animator,
				std::vector<std::shared_ptr<Engine::Resource::AnimationClipResource>> clips,
				float secondsPerClip,
				int upperLayer = -1,
				std::shared_ptr<Engine::Resource::AnimationClipResource> upperClip = nullptr) noexcept;

			void Init() override;
			void Update(float deltaTime) override;

		private:
			//  今のクリップ（m_index番目）を、切り替えの混ぜ合わせ付きで再生する。
			void PlayCurrent();

			Engine::Component::Animator* m_animator = nullptr;	//!< クリップを再生するAnimator。同じGameObjectが所有する。
			Engine::Component::Transform* m_transform = nullptr;	//!< その場で回すTransform。同じGameObjectが所有する。
			float m_startYaw = 0.0f;								//!< Initの時のY軸の回転角（ラジアン）。ここから回す
			//! 順に再生するクリップ。
			std::vector<std::shared_ptr<Engine::Resource::AnimationClipResource>> m_clips;
			//! 上半身のレイヤーで再生するクリップ。
			std::shared_ptr<Engine::Resource::AnimationClipResource> m_upperClip;
			float m_secondsPerClip = 3.0f;						//!< 1つのクリップを再生する秒数
			float m_elapsed = 0.0f;								//!< 今のクリップを再生し始めてからの秒数
			float m_time = 0.0f;								//!< 始めてからの秒数（回す角度と上半身の重みに使う）
			std::size_t m_index = 0;							//!< 今再生しているクリップの番号
			int m_upperLayer = -1;								//!< 上半身のクリップを再生するレイヤー。負なら使わない
		};
	} // namespace Component
} // namespace Game
