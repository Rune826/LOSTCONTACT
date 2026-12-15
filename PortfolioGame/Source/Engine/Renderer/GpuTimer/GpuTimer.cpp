//! @file GpuTimer.cpp
//! @brief GpuTimerの実装

#include "GpuTimer.h"

#include <array>
#include <cstdint>
#include <d3d11.h>
#include <wrl/client.h>

#include "../Renderer.h"
#include "../../Utility/FrameProfiler/FrameProfiler.h"

using Microsoft::WRL::ComPtr;

namespace Engine {
	namespace {
		static_assert(static_cast<int>(GpuTimer::Stage::Count) == FrameProfiler::GpuSectionCount,
			"GpuTimer::Stage と FrameProfiler の GPU の区間の数をそろえる");

		//! 1フレーム分の問い合わせ。
		struct Queries {
			ComPtr<ID3D11Query> Disjoint;				//!< 測っている間に時計が乱れなかったか（乱れたフレームは捨てる）
			ComPtr<ID3D11Query> Timestamps[4];			//!< 始まりと、3つの区切りの終わりの時刻
			ComPtr<ID3D11Query> Occlusion[2];			//!< 本番の描画の中の、深度の下描きと遮蔽の計算の始まりと終わりの時刻
			bool IsPending = false;						//!< 結果待ちか
		};
		//! 順に使い回す問い合わせの組の数。
		constexpr uint32_t QueryCount = 6;
		//! 問い合わせの組。
		std::array<Queries, QueryCount> s_queries;
		//! 最後に始めたフレームの組の番号。
		uint32_t s_frame = 0;
		int s_active = -1;						//!< 今のフレームで使っている組（測っていなければ-1）
		int s_occlusionState = 0;				//!< このフレームの遮蔽の時刻：0 まだ、1 始まりを書いた、2 終わりも書いた

		//----------------------------------------------------------------------------
		//! 結果の出ている組を、古い順に受け取り、FrameProfilerへ足す。
		//! @detail まだの組は待たない（待つと、その分だけフレームが止まる）。時計が乱れた組は捨てる。
		//! @param [in] context 結果を問い合わせるデバイスコンテキスト
		//----------------------------------------------------------------------------
		void Resolve(ID3D11DeviceContext* context)
		{
			for (uint32_t offset = 1; offset <= QueryCount; ++offset) {
				Queries& queries = s_queries[(s_frame + offset) % QueryCount];
				if (!queries.IsPending) {
					continue;
				}
				D3D11_QUERY_DATA_TIMESTAMP_DISJOINT disjoint{};
				if (context->GetData(queries.Disjoint.Get(), &disjoint, sizeof(disjoint), D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK) {
					continue;
				}
				UINT64 times[4] = {};
				bool isReady = true;
				for (int index = 0; index < 4; ++index) {
					isReady = isReady && context->GetData(
						queries.Timestamps[index].Get(), &times[index], sizeof(UINT64), D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK;
				}
				UINT64 occlusionTimes[2] = {};
				for (int index = 0; index < 2; ++index) {
					isReady = isReady && context->GetData(
						queries.Occlusion[index].Get(), &occlusionTimes[index], sizeof(UINT64), D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK;
				}
				if (!isReady) {
					continue;
				}
				queries.IsPending = false;
				if (disjoint.Disjoint || disjoint.Frequency == 0) {
					continue;
				}
				std::array<double, FrameProfiler::GpuSectionCount> milliseconds{};
				for (int index = 0; index < FrameProfiler::GpuSectionCount; ++index) {
					milliseconds[static_cast<std::size_t>(index)] =
						static_cast<double>(times[index + 1] - times[index]) * 1000.0 / static_cast<double>(disjoint.Frequency);
				}
				const double occlusionMilliseconds = occlusionTimes[1] > occlusionTimes[0]
					? static_cast<double>(occlusionTimes[1] - occlusionTimes[0]) * 1000.0 / static_cast<double>(disjoint.Frequency) : 0.0;
				FrameProfiler::Instance().AddGpuSample(milliseconds, occlusionMilliseconds);
			}
		}
	}

	//----------------------------------------------------------------------------
	//! 1フレームの計測を始める（受け取れる結果を受け取り、次の組の始まりの時刻を書く）。
	//! @detail FrameProfilerが有効でない時と、次の組の結果をまだ受け取れていない時は、このフレームは測らない。
	//! 組の問い合わせは、初めて使う時に作る。
	//----------------------------------------------------------------------------
	void GpuTimer::BeginFrame()
	{
		s_active = -1;
		s_occlusionState = 0;
		ID3D11Device* device = Renderer::GetDevice();
		ID3D11DeviceContext* context = Renderer::GetDeviceContext();
		if (!FrameProfiler::Instance().IsEnabled() || !device || !context) {
			return;
		}
		Resolve(context);
		s_frame = (s_frame + 1) % QueryCount;
		Queries& queries = s_queries[s_frame];
		// 前の結果をまだ受け取れていない組は、今回は使わない（このフレームは測らない）。
		if (queries.IsPending) {
			return;
		}
		if (!queries.Disjoint) {
			D3D11_QUERY_DESC disjointDesc{ D3D11_QUERY_TIMESTAMP_DISJOINT, 0 };
			D3D11_QUERY_DESC timestampDesc{ D3D11_QUERY_TIMESTAMP, 0 };
			bool isCreated = SUCCEEDED(device->CreateQuery(&disjointDesc, queries.Disjoint.GetAddressOf()));
			for (ComPtr<ID3D11Query>& timestamp : queries.Timestamps) {
				isCreated = isCreated && SUCCEEDED(device->CreateQuery(&timestampDesc, timestamp.GetAddressOf()));
			}
			for (ComPtr<ID3D11Query>& timestamp : queries.Occlusion) {
				isCreated = isCreated && SUCCEEDED(device->CreateQuery(&timestampDesc, timestamp.GetAddressOf()));
			}
			if (!isCreated) {
				queries = Queries{};
				return;
			}
		}
		s_active = static_cast<int>(s_frame);
		context->Begin(queries.Disjoint.Get());
		context->End(queries.Timestamps[0].Get());
	}

	//----------------------------------------------------------------------------
	//! そこまでの区間が終わった時刻を書く。
	//! @detail このフレームを測っていなければ何もしない。
	//----------------------------------------------------------------------------
	void GpuTimer::EndStage(Stage stage)
	{
		if (s_active < 0) {
			return;
		}
		Queries& queries = s_queries[static_cast<uint32_t>(s_active)];
		Renderer::GetDeviceContext()->End(queries.Timestamps[static_cast<int>(stage) + 1].Get());
	}

	//----------------------------------------------------------------------------
	//! 深度の下描きと環境光の遮蔽の計算の、始まりの時刻を書く。
	//! @detail AmbientOcclusionRenderer が呼ぶ。1フレームに最初の1回だけ測る（エディタでシーン窓を複数出しても、最初の窓の分）。
	//! 使わなかったフレームは0になる。
	//----------------------------------------------------------------------------
	void GpuTimer::BeginOcclusion()
	{
		if (s_active < 0 || s_occlusionState != 0) {
			return;
		}
		Renderer::GetDeviceContext()->End(s_queries[static_cast<uint32_t>(s_active)].Occlusion[0].Get());
		s_occlusionState = 1;
	}

	//----------------------------------------------------------------------------
	//! 深度の下描きと環境光の遮蔽の計算の、終わりの時刻を書く。
	//! @detail AmbientOcclusionRenderer が呼ぶ。始まりを書いたフレームで、1回だけ書く。
	//----------------------------------------------------------------------------
	void GpuTimer::EndOcclusion()
	{
		if (s_active < 0 || s_occlusionState != 1) {
			return;
		}
		Renderer::GetDeviceContext()->End(s_queries[static_cast<uint32_t>(s_active)].Occlusion[1].Get());
		s_occlusionState = 2;
	}

	//----------------------------------------------------------------------------
	//! 1フレームの計測を終え、この組を結果待ちにする。
	//! @detail 結果は、後のフレームのBeginFrameで受け取る。
	//----------------------------------------------------------------------------
	void GpuTimer::EndFrame()
	{
		if (s_active < 0) {
			return;
		}
		ID3D11DeviceContext* context = Renderer::GetDeviceContext();
		Queries& queries = s_queries[static_cast<uint32_t>(s_active)];
		// 遮蔽を使わなかったフレームでも、時刻を2つとも書いておく（書いていない問い合わせは、結果を受け取れない）。続けて書くので、差はほぼ0。
		for (int index = s_occlusionState; index < 2; ++index) {
			context->End(queries.Occlusion[index].Get());
		}
		s_occlusionState = 0;
		context->End(queries.Disjoint.Get());
		queries.IsPending = true;
		s_active = -1;
	}

	//----------------------------------------------------------------------------
	//! 問い合わせを手放す。
	//! @detail Renderer::Dispose から、デバイスを手放す前に呼ぶ。
	//----------------------------------------------------------------------------
	void GpuTimer::Dispose() noexcept
	{
		for (Queries& queries : s_queries) {
			queries = Queries{};
		}
		s_active = -1;
	}
} // namespace Engine
