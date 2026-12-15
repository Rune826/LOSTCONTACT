//! @file IApplicationClient.h
//! @brief Applicationが呼ぶ、アプリケーション側のライフサイクルのインターフェース

#pragma once

namespace Engine
{
	//! Applicationから呼び出されるアプリケーション側のライフサイクルを定義する。
	//! @detail Engineは実装がGameかどうかを知らず、このインターフェースだけを呼び出す。
	class IApplicationClient
	{
	public:
		virtual ~IApplicationClient() = default;

		//! Window生成後に一度だけ呼ばれる初期化処理。
		virtual void Init() = 0;

		//! Windowsメッセージ処理後、1フレームごとに呼ばれる処理。
		virtual void RunFrame() = 0;

		//! アプリケーション終了時に一度だけ呼ばれる終了処理。
		virtual void Uninit() = 0;

		//! 窓を閉じようとした時（WM_CLOSE）に呼ばれる。
		//! @retval true  閉じてよい（既定）
		//! @retval false 閉じない（保存していない変更の確認など）
		virtual bool CanClose() { return true; }
	};
} // namespace Engine
