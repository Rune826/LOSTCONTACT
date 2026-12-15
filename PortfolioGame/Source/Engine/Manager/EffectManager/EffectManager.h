//! @file EffectManager.h
//! @brief エフェクト定義の共有と、全ての粒子の動き・描画をまとめるEffectManager

#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <random>
#include <string>
#include <unordered_map>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <d3d11.h>
#include <wrl/client.h>

#include "../../Resource/Effect/EffectResource.h"
#include "../../Utility/CommonTypes.h"
#include "../../Utility/NonCopyable.h"

namespace Engine {
	namespace Resource {
		class ShaderResource;
	}
	class GameObject;
	namespace Component {
		class Component;
		class Transform;
	}

	namespace Manager {
		//! エフェクト定義の共有と、全ての発生口（Emitter）の粒子の動き（CPUで計算）・描画をまとめる。
		//! @detail 発生口はEffectEmitterなどのComponentが登録し、番号（EmitterHandle）で操作する。
		//! 持ち主の居ない粒子（SpawnBurst・SpawnStreak）は、Componentを置かずに出せる。
		class EffectManager : public NonCopyable {
		public:
			//! 登録した発生口を指す番号。0は「登録できなかった」を表す。
			using EmitterHandle = std::uint64_t;

			//! EffectManagerのただ1つのインスタンスを返す。
			//! @return ただ1つのEffectManager
			static EffectManager& Instance()
			{
				static EffectManager instance;
				return instance;
			}

			~EffectManager();

			//  エフェクト定義（JSON）を読み込む。同じ実パスには同じResourceを返す。
			//! @param [in] filePath 定義のファイルパス
			//! @return 読み込んだ定義。失敗した時はnullptr（理由はGetLastError）
			std::shared_ptr<Resource::EffectResource> Load(const std::filesystem::path& filePath);
			//  読み込み済みの定義を返す。
			//! @param [in] filePath 定義のファイルパス
			//! @return 読み込み済みの定義。読み込んでいなければnullptr
			std::shared_ptr<Resource::EffectResource> Get(const std::filesystem::path& filePath) const;
			//  定義を読み込み済みかを返す。
			//! @param [in] filePath 定義のファイルパス
			//! @retval true  読み込み済み
			//! @retval false 読み込んでいない
			bool Contains(const std::filesystem::path& filePath) const;
			//  定義を共有の一覧から外す。
			//! @param [in] filePath 定義のファイルパス
			void Unload(const std::filesystem::path& filePath);
			//  定義・発生口・粒子・描画用の資源を全て手放す。
			void Clear() noexcept;

			//! 共有している定義の数を返す。
			//! @return 定義の数
			std::size_t GetCount() const noexcept { return m_effects.size(); }
			//! 直前に失敗した理由を返す。
			//! @return 失敗の理由
			const std::string& GetLastError() const noexcept { return m_lastError; }

			//  発生口を登録する。
			//! @param [in] resource  使う定義。発生口ごとに共有参照する
			//! @param [in] component 持ち主のComponent。非アクティブの間は動かさず描かない
			//! @param [in] transform 持ち主の位置。発生箱をこの行列でワールドへ移す
			//! @param [in] overrides 定義の値を発生口ごとに上書きする値
			//! @return 発生口の番号。登録できなかったら0
			EmitterHandle RegisterEmitter(
				const std::shared_ptr<Resource::EffectResource>& resource,
				Component::Component* component,
				Component::Transform* transform,
				const Resource::EffectEmitterOverrides& overrides);
			//  発生口の登録を解除する。
			//! @param [in] handle 発生口の番号。知らない番号なら何もしない
			void ReleaseEmitter(EmitterHandle handle) noexcept;
			//  発生口の粒子を消して、最初から出し始める。
			//! @param [in] handle 発生口の番号
			void Play(EmitterHandle handle);
			//  発生口から新しい粒子を出すのをやめる。
			//! @param [in] handle 発生口の番号
			void Stop(EmitterHandle handle) noexcept;
			//  発生口ごとの上書きの値を差し替える。
			//! @param [in] handle    発生口の番号
			//! @param [in] overrides 定義の値を上書きする値
			void SetOverrides(
				EmitterHandle handle,
				const Resource::EffectEmitterOverrides& overrides);
			//  発生口が動いているかを返す。
			//! @param [in] handle 発生口の番号
			//! @retval true  粒子を出している途中か、出した粒子が残っている
			//! @retval false 止まっていて粒子も無い・知らない番号
			bool IsPlaying(EmitterHandle handle) const noexcept;
			//  全ての粒子を動かし、寿命の切れた物を消し、続けて出す発生口から新しい粒子を出す。
			//! @param [in] deltaTime 前のフレームからの秒数
			void Update(float deltaTime);
			//  1つの発生口の粒子を描く。
			//! @param [in] handle 発生口の番号
			void DrawEmitter(EmitterHandle handle);

			//  持ち主の居ない粒子（ある所へ一度だけ出す、火花・銃口の光など）を、定義の発生数（burstCount）だけ出す。
			//! @param [in] resource 使う定義
			//! @param [in] position 出す所（ワールド）
			//! @param [in] up       速さ・発生箱は、+Yをこの向きへ回した向きで抽選する（面から跳ね返る向きなど）
			void SpawnBurst(const std::shared_ptr<Resource::EffectResource>& resource,
				const Vector3& position, const Vector3& up = Vector3::UnitY);
			//  fromからtoまでの1枚の帯（弾の通り道の筋など）を出す。
			//! @param [in] resource 使う定義。太さ・色・寿命は定義の値を使い、帯は動かない
			//! @param [in] from     帯の始まり（ワールド）
			//! @param [in] to       帯の終わり（ワールド）
			void SpawnStreak(const std::shared_ptr<Resource::EffectResource>& resource,
				const Vector3& from, const Vector3& to);
			//  持ち主の居ない粒子を描く。
			void DrawLoose();
			//  持ち主の居ない粒子を全部消す。
			void ClearLoose() noexcept;
			//  持ち主の居ない粒子の数を返す。
			//! @return 持ち主の居ない粒子の数（全ての定義の合計）
			std::size_t GetLooseParticleCount() const noexcept;

		private:
			//! 登録した1つの発生口の状態。
			struct EmitterState {
				//! 1つの粒子。
				struct Particle {
					Vector3 Position = Vector3::Zero;	//!< 位置（ワールド）
					Vector3 Velocity = Vector3::Zero;	//!< 速さ（ワールド単位/秒）
					float Age = 0.0f;					//!< 出てからの秒数
					float Lifetime = 1.0f;				//!< 寿命（秒）
					float StartSize = 1.0f;				//!< 出た時の大きさ
					float EndSize = 0.0f;				//!< 寿命が尽きる時の大きさ
					DirectX::XMFLOAT4 StartColor{ 1, 1, 1, 1 };	//!< 出た時の色
					DirectX::XMFLOAT4 EndColor{ 1, 1, 1, 0 };	//!< 寿命が尽きる時の色
					//! 板を伸ばす向きと長さの半分（ワールド）。
					//! @detail 筋は出した時に決め、伸ばす粒子は毎回 速さ×Stretch から決める。
					Vector3 Axis = Vector3::Zero;
					bool IsStreak = false;				//!< 筋（SpawnStreakで出した、動かない帯）か
				};

				std::shared_ptr<Resource::EffectResource> Resource;	//!< 使う定義（共有参照）
				Component::Component* OwnerComponent = nullptr;		//!< 持ち主のComponent（非所有）
				Component::Transform* OwnerTransform = nullptr;		//!< 持ち主の位置（非所有）
				Resource::EffectEmitterOverrides Overrides;			//!< 発生口ごとの上書きの値
				Resource::EffectEmitterSettings Settings;			//!< 定義へ上書きを当てた、実際に使う値
				std::vector<Particle> Particles;					//!< 出ている粒子
				std::mt19937 Random{ std::random_device{}() };		//!< 粒子の値を抽選する乱数
				float EmissionTimer = 0.0f;							//!< 続けて出す時の、前に出してからの秒数
				bool IsEmitting = false;							//!< 新しい粒子を出している途中か

				//  粒子を出す。最大数を超える分は出さない。
				//! @param [in] requestedCount 出したい数
				void Spawn(std::size_t requestedCount);
			};

			//! 持ち主の居ない粒子を、定義ごとにまとめた物。
			struct LooseState {
				std::shared_ptr<Resource::EffectResource> Resource;		//!< 使う定義
				std::vector<EmitterState::Particle> Particles;			//!< 出ている粒子
				std::mt19937 Random{ std::random_device{}() };			//!< 粒子の値を抽選する乱数
			};

			//! Instance()からのみ作れるよう、コンストラクターを非公開にする。
			EffectManager();
			//  ファイルパスから、定義の一覧のキーを作る。
			//! @param [in] filePath 定義のファイルパス
			//! @return 一覧のキー
			static std::wstring CreateKey(const std::filesystem::path& filePath);
			//  定義に対応する、持ち主の居ない粒子のまとまりを返す。無ければ作る。
			//! @param [in] resource 定義
			//! @return その定義のまとまり
			LooseState& FindLoose(const std::shared_ptr<Resource::EffectResource>& resource);
			//  粒子の一覧を、カメラから遠い順に、選んだ合成で描く。
			//! @param [in] resource  使う定義（画像・合成・明るさ・伸ばし方）
			//! @param [in] particles 描く粒子
			void DrawParticles(const Resource::EffectResource& resource, const std::vector<EmitterState::Particle>& particles);
			//  粒子を描くシェーダーを用意する。
			//! @retval true  使える
			//! @retval false 読み込めなかった（理由はGetLastError）
			bool EnsureShader();
			//  裏面を消さない・消すの2つのRasterizerStateを用意する。
			//! @retval true  使える
			//! @retval false 作れなかった
			bool EnsureRasterizerStates();
			//  頂点バッファが足りなければ、大きく作り直す。
			//! @param [in] vertexCount 入れたい頂点の数
			//! @retval true  入れられる
			//! @retval false 作れなかった
			bool EnsureVertexBuffer(std::size_t vertexCount);

			//! 定義の一覧（キーはCreateKeyで作る）
			std::unordered_map<std::wstring, std::shared_ptr<Resource::EffectResource>> m_effects;
			//! 登録した発生口の一覧
			std::unordered_map<EmitterHandle, std::unique_ptr<EmitterState>> m_emitters;
			std::vector<LooseState> m_loose;									//!< 持ち主の居ない粒子（定義ごと）
			Microsoft::WRL::ComPtr<ID3D11Buffer> m_vertexBuffer;				//!< 粒子の頂点を毎回書き込むバッファ
			Microsoft::WRL::ComPtr<ID3D11RasterizerState> m_noCullRasterizer;	//!< 裏面を消さない設定（粒子を描く間）
			Microsoft::WRL::ComPtr<ID3D11RasterizerState> m_backCullRasterizer;	//!< 裏面を消す設定（描き終えたら戻す）
			std::shared_ptr<Resource::ShaderResource> m_shader;					//!< 粒子を描くシェーダー
			std::size_t m_vertexCapacity = 0;									//!< m_vertexBufferに入る頂点の数
			EmitterHandle m_nextHandle = 1;										//!< 次に登録する発生口へ振る番号
			std::string m_lastError;											//!< 直前に失敗した理由
		};
	} // namespace Manager
} // namespace Engine
