#pragma once

#include <vector>

struct ImDrawList;

namespace Game {
	namespace Component {
		// タイトル画面の粒（蛍光灯の火花・配管から垂れる水滴・はねた飛沫・波紋・光の中を漂うほこり）。
		// 1280x720の絵の座標で動かす。火花と水滴は位置・速さ・寿命を持つ粒として決まった刻みで動かし、
		// 床・箱・樽の上面に当たると跳ね返る（火花）か、はじける（水滴）。ほこりは時間だけで決まる位置に描く。
		class TitleParticles {
		public:
			// 調整値（TitleScreenのReflectから渡す）。
			struct Settings {
				int SparkCount = 18;		// 1回に散る火花の数
				float SparkBounce = 0.32f;	// 跳ね返った後に残る、縦の速さの割合
			};

			TitleParticles();

			void Clear();
			// 蛍光灯の右端から火花を散らす。seedが同じなら、同じ散り方になる。
			void EmitSparks(unsigned int seed, const Settings& settings);
			// 配管の継ぎ目にふくらんだ水滴を落とす。
			void ReleaseDrop();
			void Update(float deltaTime, const Settings& settings);

			// 粒を描く。加算で重ねる前提（呼ぶ側が重ね方を切り替える）。
			// scale・originは絵の座標から画面の画素への移し方、glowは丸くぼけた光の画像、lightは蛍光灯の明るさ（0〜1）、
			// dripPhaseは次の水滴がふくらむ度合い（0〜1）、elapsedSecondsはほこりの動きに使う秒数。
			void Draw(ImDrawList& drawList, float scale, float originX, float originY, void* glow,
				float light, float dripPhase, float elapsedSeconds) const;

			// 蛍光灯の光が、絵の座標(x, y)にどれだけ届いているか（0〜1）。
			static float FixtureLightAt(float x, float y) noexcept;

		private:
			enum class Kind {
				Spark,
				Drop,
				Splash,
				Ripple,
			};
			struct Particle {
				Kind Type = Kind::Spark;
				float X = 0.0f;
				float Y = 0.0f;
				float VelocityX = 0.0f;
				float VelocityY = 0.0f;
				float Age = 0.0f;
				float Life = 1.0f;
				int Ground = -1;	// 載って転がっている面の番号（-1なら宙にいる）
			};
			struct Mote {
				float X;
				float Y;
				float VelocityX;
				float VelocityY;
				float Radius;
				float Frequency;
				float Phase;
			};

			void Step(float deltaTime, const Settings& settings);
			void Splash(float x, float y);
			float NextRandom() noexcept;

			std::vector<Particle> m_particles;
			std::vector<Mote> m_motes;
			unsigned int m_random = 0x9e3779b9u;
			// 決まった刻みで動かすために、まだ進めていない秒数。
			float m_pendingSeconds = 0.0f;
		};
	} // namespace Component
} // namespace Game
