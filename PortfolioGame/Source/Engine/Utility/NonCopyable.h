//! @file NonCopyable.h
//! @brief コピーを禁止する基底クラスNonCopyable

#pragma once
namespace Engine {
	//! Managerなど、プロセス中に1個だけ存在させる型のコピーをコンパイル時に禁止する基底クラス。
	//! @detail moveはユーザー宣言したコピー操作により暗黙生成されない。
	class NonCopyable {
	protected:
		// デフォルトコンストラクタ・デフォルトデストラクタ
		NonCopyable() = default;
		~NonCopyable() = default;

		// コピーコンストラクタ・コピー代入演算子を削除
		NonCopyable(const NonCopyable&) = delete;
		NonCopyable& operator=(const NonCopyable&) = delete;
	};
} // namespace Engine
