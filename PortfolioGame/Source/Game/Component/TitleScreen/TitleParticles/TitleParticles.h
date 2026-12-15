//! @file TitleParticles.h
//! @brief タイトル画面の粒（火花・水滴・飛沫・波紋・ほこり）を動かして描くTitleParticles

#pragma once

#include <vector>

struct ImDrawList;

namespace Game {
	namespace Component {
		//! タイトル画面の粒（蛍光灯の火花・配管から垂れる水滴・はねた飛沫・波紋・光の中を漂うほこり）。
		//! @detail 1280x720の絵の座標で動かす。火花と水滴は位置・速さ・寿命を持つ粒として決まった刻みで動かし、
		//! 床・箱・樽の上面に当たると跳ね返る（火花）か、はじける（水滴）。ほこりは時間だけで決まる位置に描く。
		class TitleParticles {
		public:
			//! 調整値（TitleScreenのReflectから渡す）。
			struct Settings {
				int SparkCount = 18;		//!< 1回に散る火花の数
				float SparkBounce = 0.32f;	//!< 跳ね返った後に残る、縦の速さの割合
			};

			//  漂うほこりを、決まった並びで用意して作る。
			TitleParticles();

			//  動いている粒を全部消す（ほこりは残す）。
			void Clear();
			//  蛍光灯の右端から火花を散らす。
			//! @param [in] seed     散り方を決める種。同じなら、同じ散り方になる
			//! @param [in] settings 調整値（火花の数を使う）
			void EmitSparks(unsigned int seed, const Settings& settings);
			//  配管の継ぎ目にふくらんだ水滴を落とす。
			void ReleaseDrop();
			//  粒を決まった刻みで進める。
			//! @param [in] deltaTime 前のフレームからの秒数。0以下か有限でなければ何もしない
			//! @param [in] settings  調整値（火花の跳ね方を使う）
			void Update(float deltaTime, const Settings& settings);

			//  粒を描く。
			//! @param [in,out] drawList       描き足す先
			//! @param [in]     scale          絵の座標から画面の画素への倍率
			//! @param [in]     originX        絵の原点の、画面での位置（X）
			//! @param [in]     originY        絵の原点の、画面での位置（Y）
			//! @param [in]     glow           丸くぼけた光の画像（ImTextureID）。無ければ光を描かない
			//! @param [in]     light          蛍光灯の明るさ（0〜1）
			//! @param [in]     dripPhase      次の水滴がふくらむ度合い（0〜1）
			//! @param [in]     elapsedSeconds ほこりの動きに使う秒数
			void Draw(ImDrawList& drawList, float scale, float originX, float originY, void* glow,
				float light, float dripPhase, float elapsedSeconds) const;

			//  蛍光灯の光が、絵の座標(x, y)にどれだけ届いているかを返す。
			//! @param [in] x 絵の座標のX
			//! @param [in] y 絵の座標のY
			//! @return 光の届き具合（0〜1）
			static float FixtureLightAt(float x, float y) noexcept;

		private:
			//! 粒の種類。
			enum class Kind {
				Spark,		//!< 蛍光灯の火花
				Drop,		//!< 配管から垂れる水滴
				Splash,		//!< 水滴がはじけた飛沫
				Ripple,		//!< 水滴がはじけた所の波紋
			};
			//! 位置・速さ・寿命を持って動く粒（火花・水滴・飛沫・波紋）。
			struct Particle {
				Kind Type = Kind::Spark;	//!< 粒の種類
				float X = 0.0f;				//!< 位置のX（絵の座標）
				float Y = 0.0f;				//!< 位置のY（絵の座標。下が正）
				float VelocityX = 0.0f;		//!< 横の速さ
				float VelocityY = 0.0f;		//!< 縦の速さ（下が正）
				float Age = 0.0f;			//!< 出てからの秒数
				float Life = 1.0f;			//!< 寿命（秒）。過ぎたら消す
				int Ground = -1;	//!< 載って転がっている面の番号（-1なら宙にいる）
			};
			//! 光の中を漂うほこり1粒。位置は時間だけで決まる。
			struct Mote {
				float X;			//!< 始めの位置のX（絵の座標）
				float Y;			//!< 始めの位置のY（絵の座標）
				float VelocityX;	//!< 横に流れる速さ
				float VelocityY;	//!< 縦に流れる速さ（上へ漂う）
				float Radius;		//!< 半径
				float Frequency;	//!< 横に揺れる速さ
				float Phase;		//!< 横の揺れのずれ
			};

			//  粒を1刻みだけ進める（落ちる・面に当たる・転がる・寿命で消える）。
			//! @param [in] deltaTime 1刻みの秒数
			//! @param [in] settings  調整値（火花の跳ね方を使う）
			void Step(float deltaTime, const Settings& settings);
			//  水滴がはじけた所に、飛沫と波紋を出す。
			//! @param [in] x はじけた所のX（絵の座標）
			//! @param [in] y はじけた所のY（当たった面の高さ）
			void Splash(float x, float y);
			//  次の乱数を返す。
			//! @return 0以上1未満の値
			float NextRandom() noexcept;

			std::vector<Particle> m_particles;		//!< 動いている粒
			std::vector<Mote> m_motes;				//!< 漂うほこり
			unsigned int m_random = 0x9e3779b9u;	//!< 乱数の今の値（火花を散らす時に種から作り直す）
			//! 決まった刻みで動かすために、まだ進めていない秒数。
			float m_pendingSeconds = 0.0f;
		};
	} // namespace Component
} // namespace Game
