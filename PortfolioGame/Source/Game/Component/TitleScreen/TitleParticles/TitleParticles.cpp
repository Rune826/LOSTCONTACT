//! @file TitleParticles.cpp
//! @brief TitleParticlesの実装

#include "TitleParticles.h"

#include <algorithm>
#include <cmath>
#include <iterator>

#include "../../../../Library/Imgui/imgui.h"

namespace Game {
	namespace Component {
		namespace {
			constexpr float CanvasWidth = 1280.0f;		//!< 絵の幅
			constexpr float CanvasHeight = 720.0f;		//!< 絵の高さ

			//! 決まった刻み（1秒に120回）。画面のコマの数で、跳ね方が変わらないように。
			constexpr float StepSeconds = 1.0f / 120.0f;
			//! 窓を動かしていた時など、長く止まった後に一度に進める上限。
			constexpr float MaximumCatchUpSeconds = 0.25f;

			//! 粒が当たる面（左端・右端・高さ）。床と、箱・樽の上面（絵と合わせる）。
			struct Surface {
				float Left;		//!< 左端（絵の座標）
				float Right;	//!< 右端（絵の座標）
				float Y;		//!< 高さ（絵の座標。下が正）
			};
			//! 粒が当たる面の一覧。
			constexpr Surface Surfaces[] = {
				{ 0.0f, CanvasWidth, 610.0f },	// 床
				{ 560.0f, 690.0f, 500.0f },		// 下の大きい箱
				{ 690.0f, 790.0f, 520.0f },		// 右の箱
				{ 592.0f, 684.0f, 420.0f },		// 上に載った箱
				{ 860.0f, 916.0f, 514.0f },		// 樽
				{ 922.0f, 978.0f, 514.0f },
				{ 890.0f, 942.0f, 540.0f },
			};

			//! 火花が散る所のX（蛍光灯の右端。絵の座標）。
			//! @detail 火花：蛍光灯の右端から散る。重力で落ち、面に当たると跳ねて勢いを落とし、止まったら転がって冷める。
			constexpr float SparkOriginX = 1012.0f;
			constexpr float SparkOriginY = 183.0f;			//!< 火花が散る所のY
			constexpr float SparkSpreadX = 330.0f;		//!< 横の速さの幅（左へ寄せる）
			constexpr float SparkLeftBias = 0.68f;			//!< 横の速さを左へ寄せる度合い（0.5で左右が同じ）
			constexpr float SparkUpSpeed = 170.0f;		//!< 上向きの速さの最大
			constexpr float SparkDownSpeed = 20.0f;			//!< 下向きの速さの最大
			constexpr float SparkGravity = 900.0f;			//!< 火花に掛かる重力
			constexpr float SparkMinimumLife = 1.7f;		//!< 火花の寿命の最短（秒）
			constexpr float SparkLifeRange = 1.0f;			//!< 火花の寿命の幅（最短にこの範囲で足す）
			constexpr float SparkKeepHorizontal = 0.75f;	//!< 跳ねた時に残る横の速さの割合
			constexpr float SparkRestSpeed = 70.0f;			//!< これより遅く跳ね返る時は、面に載せて転がす
			constexpr float SparkRollFriction = 2.5f;		//!< 転がる速さが、1秒にe^-2.5倍になる
			constexpr float SparkStreakSeconds = 0.03f;		//!< 飛んでいる時の尾の長さ（速さ×秒）
			constexpr float SparkLineWidth = 2.1f;			//!< 飛んでいる火花の線の太さ
			constexpr float RestingSparkRadius = 2.0f;		//!< 面に載った火花の半径
			constexpr float RestingSparkGlowRadius = 10.0f;	//!< 面に載った火花の光の半径

			//! 水滴が落ちる所のX（配管の継ぎ目。絵の座標）。
			//! @detail 水滴：配管の継ぎ目から落ち、面に当たると飛沫と波紋になる。
			constexpr float DripX = 538.0f;
			constexpr float DripY = 131.0f;					//!< 水滴が落ちる所のY
			constexpr float DropGravity = 1300.0f;			//!< 水滴と飛沫に掛かる重力
			constexpr float DropLife = 5.0f;				//!< 水滴の寿命（秒）
			constexpr int SplashCount = 7;					//!< 1回にはねる飛沫の数
			constexpr float SplashSpreadX = 170.0f;			//!< 飛沫の横の速さの幅
			constexpr float SplashMinimumUpSpeed = 90.0f;	//!< 飛沫の上向きの速さの最小
			constexpr float SplashUpSpeedRange = 170.0f;	//!< 飛沫の上向きの速さの幅
			constexpr float SplashLife = 0.6f;				//!< 飛沫の寿命（秒）
			constexpr float RippleLife = 0.6f;				//!< 波紋の寿命（秒）
			const ImVec4 WaterColor(175.0f / 255.0f, 210.0f / 255.0f, 235.0f / 255.0f, 1.0f);	//!< 水の色

			//! ほこりの数。ほこりは光の中だけ光って見える。
			constexpr int MoteCount = 170;

			//----------------------------------------------------------------------------
			//! 0〜1の決まった値を返す（同じ番号なら毎回同じ）。
			//! @detail ほこりの並びを、毎回同じにするのに使う。
			//! @param [in] n 番号
			//! @return 0〜1の値
			//----------------------------------------------------------------------------
			float Hash01(unsigned int n) noexcept
			{
				n = (n << 13u) ^ n;
				n = n * (n * n * 15731u + 789221u) + 1376312589u;
				return static_cast<float>(n & 0x7fffffffu) / 2147483647.0f;
			}

			//----------------------------------------------------------------------------
			//! valueを0以上range未満へ巻き戻す（負の値も正の側へ）。
			//! @param [in] value 巻き戻す値
			//! @param [in] range 範囲の幅
			//! @return 0以上range未満の値
			//----------------------------------------------------------------------------
			float WrapPositive(float value, float range) noexcept
			{
				const float wrapped = std::fmod(value, range);
				return wrapped < 0.0f ? wrapped + range : wrapped;
			}

			//----------------------------------------------------------------------------
			//! 0〜1の色を、ImGuiの色へ変える。
			//! @param [in] r 赤（0〜1）
			//! @param [in] g 緑（0〜1）
			//! @param [in] b 青（0〜1）
			//! @param [in] a 不透明度。0〜1に収める
			//! @return ImGuiの色
			//----------------------------------------------------------------------------
			ImU32 Color(float r, float g, float b, float a) noexcept
			{
				return ImGui::ColorConvertFloat4ToU32(ImVec4(r, g, b, std::clamp(a, 0.0f, 1.0f)));
			}
		}

		//----------------------------------------------------------------------------
		//! 漂うほこりを、決まった並びで用意して作る。
		//----------------------------------------------------------------------------
		TitleParticles::TitleParticles()
		{
			m_motes.reserve(MoteCount);
			for (int i = 0; i < MoteCount; ++i) {
				const unsigned int base = static_cast<unsigned int>(i) * 7u + 11u;
				m_motes.push_back(Mote{
					Hash01(base) * CanvasWidth,
					Hash01(base + 1u) * CanvasHeight,
					(Hash01(base + 2u) - 0.5f) * 8.0f,
					-2.0f - Hash01(base + 3u) * 6.0f,
					0.6f + Hash01(base + 4u) * 1.5f,
					0.3f + Hash01(base + 5u) * 0.8f,
					Hash01(base + 6u) * 6.283f });
			}
		}

		//----------------------------------------------------------------------------
		//! 動いている粒を全部消す（ほこりは残す）。
		//----------------------------------------------------------------------------
		void TitleParticles::Clear()
		{
			m_particles.clear();
			m_pendingSeconds = 0.0f;
		}

		//----------------------------------------------------------------------------
		//! 次の乱数を返す。
		//! @detail 線形合同法で進める。火花を散らす時に、種から作り直す（同じ種なら同じ散り方）。
		//----------------------------------------------------------------------------
		float TitleParticles::NextRandom() noexcept
		{
			m_random = m_random * 1664525u + 1013904223u;
			return static_cast<float>(m_random >> 8) / 16777216.0f;
		}

		//----------------------------------------------------------------------------
		//! 蛍光灯の右端から火花を散らす。
		//! @detail 乱数をseedから作り直すので、seedが同じなら、同じ散り方になる。火花の数は0〜200に収める。
		//----------------------------------------------------------------------------
		void TitleParticles::EmitSparks(unsigned int seed, const Settings& settings)
		{
			m_random = seed * 2654435761u + 1u;
			const int count = std::clamp(settings.SparkCount, 0, 200);
			for (int i = 0; i < count; ++i) {
				Particle spark;
				spark.Type = Kind::Spark;
				spark.X = SparkOriginX;
				spark.Y = SparkOriginY;
				spark.VelocityX = (NextRandom() - SparkLeftBias) * SparkSpreadX;
				spark.VelocityY = SparkDownSpeed - NextRandom() * SparkUpSpeed;
				spark.Life = SparkMinimumLife + NextRandom() * SparkLifeRange;
				m_particles.push_back(spark);
			}
		}

		//----------------------------------------------------------------------------
		//! 配管の継ぎ目にふくらんだ水滴を落とす。
		//----------------------------------------------------------------------------
		void TitleParticles::ReleaseDrop()
		{
			Particle drop;
			drop.Type = Kind::Drop;
			drop.X = DripX;
			drop.Y = DripY + 3.0f;
			drop.Life = DropLife;
			m_particles.push_back(drop);
		}

		//----------------------------------------------------------------------------
		//! 水滴がはじけた所に、飛沫と波紋を出す。
		//----------------------------------------------------------------------------
		void TitleParticles::Splash(float x, float y)
		{
			for (int i = 0; i < SplashCount; ++i) {
				Particle droplet;
				droplet.Type = Kind::Splash;
				droplet.X = x;
				droplet.Y = y - 1.0f;
				droplet.VelocityX = (NextRandom() - 0.5f) * SplashSpreadX;
				droplet.VelocityY = -(SplashMinimumUpSpeed + NextRandom() * SplashUpSpeedRange);
				droplet.Life = SplashLife;
				m_particles.push_back(droplet);
			}
			Particle ripple;
			ripple.Type = Kind::Ripple;
			ripple.X = x;
			ripple.Y = y;
			ripple.Life = RippleLife;
			m_particles.push_back(ripple);
		}

		//----------------------------------------------------------------------------
		//! 粒を決まった刻みで進める。
		//! @detail 画面のコマの数で跳ね方が変わらないよう、溜まった秒数を決まった刻みで進める。
		//! 長く止まった後は、一度に進める秒数を上限で切る。
		//----------------------------------------------------------------------------
		void TitleParticles::Update(float deltaTime, const Settings& settings)
		{
			if (!std::isfinite(deltaTime) || deltaTime <= 0.0f) {
				return;
			}
			m_pendingSeconds = (std::min)(m_pendingSeconds + deltaTime, MaximumCatchUpSeconds);
			while (m_pendingSeconds >= StepSeconds) {
				Step(StepSeconds, settings);
				m_pendingSeconds -= StepSeconds;
			}
		}

		//----------------------------------------------------------------------------
		//! 粒を1刻みだけ進める（落ちる・面に当たる・転がる・寿命で消える）。
		//! @detail 面に当たった時、水滴は飛沫と波紋になって消え、飛沫は消え、火花は跳ねる（遅ければ面に載せて転がす）。
		//----------------------------------------------------------------------------
		void TitleParticles::Step(float deltaTime, const Settings& settings)
		{
			const float bounce = std::clamp(settings.SparkBounce, 0.0f, 0.95f);
			// 消す・足すがあるので、後ろから回す（足した飛沫は、この刻みでは動かさない）。
			for (int i = static_cast<int>(m_particles.size()) - 1; i >= 0; --i) {
				Particle& particle = m_particles[static_cast<std::size_t>(i)];
				particle.Age += deltaTime;
				if (particle.Age > particle.Life) {
					m_particles.erase(m_particles.begin() + i);
					continue;
				}
				if (particle.Type == Kind::Ripple) {
					continue;
				}

				// 面に載って転がっている火花。面の端から出たら、また落ちる。
				if (particle.Ground >= 0) {
					const Surface& ground = Surfaces[particle.Ground];
					if (particle.X < ground.Left || particle.X > ground.Right) {
						particle.Ground = -1;
					}
					else {
						particle.VelocityX *= std::exp(-SparkRollFriction * deltaTime);
						particle.X += particle.VelocityX * deltaTime;
						particle.Y = ground.Y;
						continue;
					}
				}

				const float previousY = particle.Y;
				particle.VelocityY += (particle.Type == Kind::Spark ? SparkGravity : DropGravity) * deltaTime;
				particle.X += particle.VelocityX * deltaTime;
				particle.Y += particle.VelocityY * deltaTime;

				// この刻みで上から下へ通り抜けた面のうち、一番上の物に当たる。
				int hit = -1;
				for (int s = 0; s < static_cast<int>(std::size(Surfaces)); ++s) {
					const Surface& surface = Surfaces[s];
					if (particle.X >= surface.Left && particle.X <= surface.Right &&
						previousY <= surface.Y && particle.Y >= surface.Y &&
						(hit < 0 || surface.Y < Surfaces[hit].Y)) {
						hit = s;
					}
				}
				if (hit < 0) {
					continue;
				}

				const Surface& surface = Surfaces[hit];
				particle.Y = surface.Y;
				if (particle.Type == Kind::Drop) {
					const float x = particle.X;
					m_particles.erase(m_particles.begin() + i);
					Splash(x, surface.Y);
					continue;
				}
				if (particle.Type == Kind::Splash) {
					m_particles.erase(m_particles.begin() + i);
					continue;
				}
				particle.VelocityY = -particle.VelocityY * bounce;
				particle.VelocityX *= SparkKeepHorizontal;
				if (std::abs(particle.VelocityY) < SparkRestSpeed) {
					particle.VelocityY = 0.0f;
					particle.Ground = hit;
				}
			}
		}

		//----------------------------------------------------------------------------
		//! 蛍光灯の光が、絵の座標(x, y)にどれだけ届いているかを返す。
		//! @detail 水滴の明るさと、ほこりが光って見えるかに使う。
		//----------------------------------------------------------------------------
		float TitleParticles::FixtureLightAt(float x, float y) noexcept
		{
			// 蛍光灯（高さ180）の下に、横長の楕円に広がる光（絵の光の形と合わせる）。
			if (y < 180.0f) {
				return 0.0f;
			}
			const float distance = std::hypot((x - 640.0f) / 2.05f, y - 210.0f) / 330.0f;
			return distance > 1.0f ? 0.0f : 1.0f - distance;
		}

		//----------------------------------------------------------------------------
		//! 粒を描く。
		//! @detail 加算で重ねる前提（呼ぶ側が重ね方を切り替える）。
		//! ほこり → 動いている粒 → 配管の継ぎ目でふくらんでいく次の水滴、の順に描く。
		//----------------------------------------------------------------------------
		void TitleParticles::Draw(ImDrawList& drawList, float scale, float originX, float originY, void* glow,
			float light, float dripPhase, float elapsedSeconds) const
		{
			const auto toScreen = [&](float x, float y) {
				return ImVec2(originX + x * scale, originY + y * scale);
			};
			// 水は自分では光らないので、蛍光灯の光が当たる所ほど明るく見せる。
			const auto waterOpacity = [&](float x, float y) {
				return (std::min)(0.95f, FixtureLightAt(x, y) * light * 0.8f + 0.28f);
			};

			// 光の中を漂うほこり。
			for (const Mote& mote : m_motes) {
				const float x = WrapPositive(mote.X + mote.VelocityX * elapsedSeconds + std::sin(elapsedSeconds * mote.Frequency + mote.Phase) * 14.0f, CanvasWidth);
				const float y = WrapPositive(mote.Y + mote.VelocityY * elapsedSeconds, CanvasHeight);
				const float brightness = 0.4f * light * FixtureLightAt(x, y);
				if (brightness < 0.01f) {
					continue;
				}
				drawList.AddCircleFilled(toScreen(x, y), mote.Radius * scale, Color(1.0f, 236.0f / 255.0f, 205.0f / 255.0f, (std::min)(0.85f, brightness)));
			}

			for (const Particle& particle : m_particles) {
				switch (particle.Type) {
				case Kind::Spark: {
					// 白っぽい黄色から、橙・赤へと冷めていく。
					const float heat = 1.0f - particle.Age / particle.Life;
					const float opacity = (std::min)(1.0f, heat * 1.4f);
					const ImU32 color = Color(1.0f, (150.0f + 100.0f * heat) / 255.0f, (60.0f + 120.0f * heat * heat) / 255.0f, opacity);
					if (particle.Ground >= 0) {
						drawList.AddCircleFilled(toScreen(particle.X, particle.Y - 1.0f), RestingSparkRadius * scale, color);
						if (glow) {
							drawList.AddImage(glow, toScreen(particle.X - RestingSparkGlowRadius, particle.Y - 1.0f - RestingSparkGlowRadius),
								toScreen(particle.X + RestingSparkGlowRadius, particle.Y - 1.0f + RestingSparkGlowRadius),
								ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), Color(1.0f, 170.0f / 255.0f, 80.0f / 255.0f, 0.5f * opacity));
						}
					}
					else {
						drawList.AddLine(toScreen(particle.X - particle.VelocityX * SparkStreakSeconds, particle.Y - particle.VelocityY * SparkStreakSeconds),
							toScreen(particle.X, particle.Y), color, SparkLineWidth * scale);
					}
					break;
				}
				case Kind::Drop: {
					const float stretch = (std::min)(8.0f, 2.6f + std::abs(particle.VelocityY) * 0.009f);
					drawList.AddEllipseFilled(toScreen(particle.X, particle.Y), ImVec2(2.6f * scale, stretch * scale),
						Color(WaterColor.x, WaterColor.y, WaterColor.z, waterOpacity(particle.X, particle.Y)));
					break;
				}
				case Kind::Splash:
					drawList.AddCircleFilled(toScreen(particle.X, particle.Y), 1.6f * scale,
						Color(WaterColor.x, WaterColor.y, WaterColor.z, waterOpacity(particle.X, particle.Y)));
					break;
				case Kind::Ripple: {
					const float progress = particle.Age / particle.Life;
					drawList.AddEllipse(toScreen(particle.X, particle.Y + 2.0f), ImVec2((4.0f + 28.0f * progress) * scale, (1.5f + 4.0f * progress) * scale),
						Color(WaterColor.x, WaterColor.y, WaterColor.z, (1.0f - progress) * waterOpacity(particle.X, particle.Y - 20.0f) * 0.8f),
						0.0f, 0, scale);
					break;
				}
				}
			}

			// 配管の継ぎ目でふくらんでいく、次の水滴。
			const float radius = 0.6f + 2.6f * dripPhase * dripPhase;
			drawList.AddEllipseFilled(toScreen(DripX, DripY + radius * 0.9f), ImVec2(radius * 0.8f * scale, radius * scale),
				Color(WaterColor.x, WaterColor.y, WaterColor.z, waterOpacity(DripX, DripY)));
		}
	} // namespace Component
} // namespace Game
