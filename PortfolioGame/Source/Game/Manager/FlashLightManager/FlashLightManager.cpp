//! @file FlashLightManager.cpp
//! @brief FlashLightManagerの実装

#include "FlashLightManager.h"

#include <algorithm>
#include <cmath>

namespace Game {
	namespace Manager {
		namespace {
			//! 一度に置ける数の上限。
			//! @detail 撃ち合いで重なっても、場所ごとの明かりの枠を食い尽くさない。
			constexpr std::size_t MaxFlashes = 4;
		}

		//----------------------------------------------------------------------------
		//! 明かりを出す。
		//! @detail 色はsRGBからリニアへ直し、明るさを掛けて持つ。上限を超える時は、いちばん古い明かりを捨てる。
		//----------------------------------------------------------------------------
		void FlashLightManager::Add(const Engine::Vector3& position, const Engine::Vector3& color, float intensity, float range, float seconds)
		{
			if (!std::isfinite(intensity) || intensity <= 0.0f || !std::isfinite(range) || range <= 0.0f ||
				!std::isfinite(seconds) || seconds <= 0.0f) {
				return;
			}
			// 上限を超える時は、いちばん古い（もう暗くなった）明かりを捨てる。
			if (m_flashes.size() >= MaxFlashes) {
				m_flashes.erase(m_flashes.begin());
			}
			Flash flash;
			flash.Position = position;
			flash.LinearColor = Engine::Vector3(
				Engine::Renderer::SrgbToLinear(std::clamp(color.x, 0.0f, 1.0f)),
				Engine::Renderer::SrgbToLinear(std::clamp(color.y, 0.0f, 1.0f)),
				Engine::Renderer::SrgbToLinear(std::clamp(color.z, 0.0f, 1.0f))) * intensity;
			flash.Range = range;
			flash.Seconds = seconds;
			m_flashes.push_back(flash);
		}

		//----------------------------------------------------------------------------
		//! 時間を進め、切れた明かりを消す（GameScene::Updateの始め）。
		//----------------------------------------------------------------------------
		void FlashLightManager::Update(float deltaTime)
		{
			if (!std::isfinite(deltaTime) || deltaTime <= 0.0f) {
				return;
			}
			for (Flash& flash : m_flashes) {
				flash.Age += deltaTime;
			}
			std::erase_if(m_flashes, [](const Flash& flash) { return flash.Age >= flash.Seconds; });
		}

		//----------------------------------------------------------------------------
		//! 今の明かりを、Rendererへ渡す形で足す（明るさは、残り時間で落とした値）。
		//----------------------------------------------------------------------------
		void FlashLightManager::AppendLightData(std::vector<Engine::LocalLightData>& outLights) const
		{
			for (const Flash& flash : m_flashes) {
				// 光った瞬間がいちばん明るく、残り時間の2乗で素早く落とす。
				const float remaining = std::clamp(1.0f - flash.Age / flash.Seconds, 0.0f, 1.0f);
				const float strength = remaining * remaining;
				Engine::LocalLightData data;
				data.PositionRange = Engine::Vector4(flash.Position.x, flash.Position.y, flash.Position.z, flash.Range);
				data.Color = Engine::Vector4(flash.LinearColor.x * strength, flash.LinearColor.y * strength, flash.LinearColor.z * strength, 0.0f);
				// 点光源（向きと縁は使わない）。影は落とさない。
				data.DirectionCosOuter = Engine::Vector4(0.0f, -1.0f, 0.0f, -1.0f);
				data.Params = Engine::Vector4(-1.0f, 0.0f, 0.0f, 0.0f);
				data.ShadowViewProjection = Engine::Matrix4x4::Identity;
				data.ShadowParams = Engine::Vector4(-1.0f, 0.0f, 0.0f, 0.0f);
				outLights.push_back(data);
			}
		}
	} // namespace Manager
} // namespace Game
