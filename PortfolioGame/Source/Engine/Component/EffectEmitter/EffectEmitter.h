//! @file EffectEmitter.h
//! @brief JSON定義の粒子EmitterをGameObjectへ付けるEffectEmitterコンポーネント

#pragma once

#include <filesystem>

#include "../Component.h"
#include "../../Resource/Effect/EffectResource.h"
#include "../../Manager/EffectManager/EffectManager.h"

namespace Engine {
	namespace Component {
		//! JSON定義の粒子EmitterをGameObjectへ追加する再利用Component。
		//! @detail 粒子の更新と描画はEffectManagerが受け持ち、このComponentは登録・再生・停止と上書き値の受け渡しをする。
		class EffectEmitter final : public Component {
		public:
			//  粒子の定義ファイルと上書き値を指定して作る。
			//! @param [in] definitionPath 粒子の定義（JSON）のパス
			//! @param [in] overrides      JSON定義を置き換える項目。指定した項目だけ置き換える
			//! @param [in] playOnInit     falseにすると、登録だけ済ませてPlay()の呼び出しまで粒子を出さない
			explicit EffectEmitter(
				std::filesystem::path definitionPath,
				Resource::EffectEmitterOverrides overrides = {},
				bool playOnInit = true);

			void Init() override;
			void Draw() override;
			void Uninit() override;
			//! 半透明の段で描く。
			//! @return RenderPass::Transparent
			RenderPass GetRenderPass() const noexcept override { return RenderPass::Transparent; }

			//  既存の粒子を消し、定義の先頭から再生する。
			void Play();
			//  新しい粒子の発生だけを止める。
			void Stop() noexcept;
			//  再生中かを返す。
			//! @retval true  粒子を出している途中か、出た粒子がまだ残っている
			//! @retval false 未登録か、粒子を出しておらず残ってもいない
			bool IsPlaying() const noexcept;

			//  指定した項目だけJSON定義を置き換え、以後に発生する粒子へ適用する。
			//! @param [in] overrides JSON定義を置き換える項目。今までの上書き値は、これにまるごと入れ替わる
			void SetOverrides(const Resource::EffectEmitterOverrides& overrides);
			//  一度に出す粒子の数を上書きする。
			//! @param [in] count 一度に出す粒子の数
			void SetBurstCount(std::size_t count);
			//  粒子を出す間隔を上書きする。
			//! @param [in] seconds 粒子を出す間隔（秒）
			void SetEmissionInterval(float seconds);
			//  粒子の寿命の範囲を上書きする。
			//! @param [in] range 寿命（秒）の範囲
			void SetLifetimeRange(const Resource::EffectFloatRange& range);
			//  粒子を出す箱の範囲を上書きする。
			//! @param [in] box 粒子を出す位置の範囲（持ち主から見た位置）
			void SetSpawnBox(const Resource::EffectVector3Range& box);
			//  粒子の初速の範囲を上書きする。
			//! @param [in] range 初速の範囲
			void SetVelocityRange(const Resource::EffectVector3Range& range);
			//  出た時の粒子の大きさの範囲を上書きする。
			//! @param [in] range 出た時の大きさの範囲
			void SetStartSizeRange(const Resource::EffectFloatRange& range);
			//  消える時の粒子の大きさの範囲を上書きする。
			//! @param [in] range 消える時の大きさの範囲
			void SetEndSizeRange(const Resource::EffectFloatRange& range);
			//  出た時の粒子の色の範囲を上書きする。
			//! @param [in] range 出た時の色の範囲
			void SetStartColorRange(const Resource::EffectColorRange& range);
			//  消える時の粒子の色の範囲を上書きする。
			//! @param [in] range 消える時の色の範囲
			void SetEndColorRange(const Resource::EffectColorRange& range);

			//! 粒子の定義ファイルのパスを返す。
			//! @return 粒子の定義（JSON）のパス
			const std::filesystem::path& GetDefinitionPath() const noexcept { return m_definitionPath; }

		private:
			//  今の上書き値をEffectManagerへ渡す。
			void ApplyOverrides();

			std::filesystem::path m_definitionPath;					//!< 粒子の定義（JSON）のパス
			Resource::EffectEmitterOverrides m_overrides;			//!< JSON定義を置き換える項目
			std::shared_ptr<Resource::EffectResource> m_resource;	//!< 読み込んだ粒子の定義
			Manager::EffectManager::EmitterHandle m_handle = 0;		//!< EffectManagerへ登録した番号。0は未登録
			bool m_playOnInit = true;								//!< Initで登録した直後に再生するか
		};
	} // namespace Component
} // namespace Engine
