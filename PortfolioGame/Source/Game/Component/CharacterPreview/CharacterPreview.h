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
		// キャラクターのモデルとモーションの確認用（`--charpreview`）。スキンモデルを1体、その場に立たせて、
		// 渡したクリップを順に切り替えながら再生する。全身を見られるよう、その場でゆっくり回す。
		// 読み込み・スキニング・クリップの切り替えを、ゲームの画面で確かめるための物で、主人公・鬼の見た目（CharacterFigure）は変えない。
		class CharacterPreview final : public Engine::Component::Component {
		public:
			// 起動引数に --charpreview があるか。
			static bool IsRequested() noexcept;

			// animatorは同じGameObjectが所有する。clipsを、secondsPerClip秒ごとに順に再生する。
			// upperLayer（0以上）とupperClipを渡すと、そのレイヤーでupperClipを再生し、重みを0〜1でゆっくり往復させる
			// （下半身は順に切り替わるクリップ、上半身だけ別のクリップ、の混ざり方を見る）。
			CharacterPreview(
				Engine::Component::Animator* animator,
				std::vector<std::shared_ptr<Engine::Resource::AnimationClipResource>> clips,
				float secondsPerClip,
				int upperLayer = -1,
				std::shared_ptr<Engine::Resource::AnimationClipResource> upperClip = nullptr) noexcept;

			void Init() override;
			void Update(float deltaTime) override;

		private:
			void PlayCurrent();

			Engine::Component::Animator* m_animator = nullptr;	// 同じGameObjectが所有する。
			Engine::Component::Transform* m_transform = nullptr;	// 同じGameObjectが所有する。
			float m_startYaw = 0.0f;
			std::vector<std::shared_ptr<Engine::Resource::AnimationClipResource>> m_clips;
			std::shared_ptr<Engine::Resource::AnimationClipResource> m_upperClip;
			float m_secondsPerClip = 3.0f;
			float m_elapsed = 0.0f;
			float m_time = 0.0f;
			std::size_t m_index = 0;
			int m_upperLayer = -1;
		};
	} // namespace Component
} // namespace Game
