//! @file LayerMask.h
//! @brief Colliderが所属するレイヤー（CollisionLayer）と、レイヤーの一覧を表すLayerMask

#pragma once

#include <cstdint>
#include <initializer_list>

namespace Engine {
	//! Colliderが所属するレイヤー。
	//! @detail プロジェクト固有のレイヤーを増やす場合は、0～31の範囲でここへ追加する。
	enum class CollisionLayer : uint8_t {
		Default = 0,	//!< 特に分けない物（Colliderの初期値）
		Player = 1,		//!< Player
		Enemy = 2,		//!< Enemy
		Wall = 3,		//!< 壁
		Ground = 4,		//!< 地面
		Item = 5,		//!< アイテム
		Goal = 6,		//!< ゴール
	};

	//! 複数のCollisionLayerを32ビットのフラグとしてまとめて扱う値型。
	//! @detail Colliderでは「衝突を許可する相手レイヤー一覧」として使用する。
	class LayerMask final {
	public:
		//! LayerMaskの内部表現は32ビットの符号なし整数。
		using ValueType = uint32_t;
		//! 最大32個のレイヤーをサポートする。
		static constexpr uint8_t MaxLayerCount = 32;

		//! どのレイヤーにも属さないLayerMaskを作る。
		constexpr LayerMask() noexcept = default;
		//! 内部表現の値を指定して作る。
		//! @param [in] value 1ビットが1つのレイヤーを表すフラグ
		explicit constexpr LayerMask(ValueType value) noexcept
			: m_value(value)
		{}

		//! レイヤー番号が、扱える範囲かを調べる。
		//! @param [in] layer レイヤー番号
		//! @retval true  0～MaxLayerCount-1の範囲
		//! @retval false 範囲の外
		static constexpr bool IsValidLayer(uint8_t layer) noexcept
		{
			return layer < MaxLayerCount;
		}

		//! CollisionLayerを、レイヤー番号へ変える。
		//! @param [in] layer レイヤー
		//! @return レイヤー番号（ビットの位置）
		static constexpr uint8_t ToIndex(CollisionLayer layer) noexcept
		{
			return static_cast<uint8_t>(layer);
		}

		//! どのレイヤーにも属さないLayerMaskを返す。
		//! @return 空のLayerMask
		static constexpr LayerMask None() noexcept
		{
			return LayerMask(0u);
		}

		//! 全てのレイヤーに属するLayerMaskを返す。
		//! @return 全部のビットが1のLayerMask
		static constexpr LayerMask Everything() noexcept
		{
			return LayerMask(0xFFFFFFFFu);
		}

		//! 一つのレイヤーに属するLayerMaskを返す。無効なレイヤーの場合はNone()を返す。
		//! @param [in] layer レイヤー
		//! @return layerだけを含むLayerMask
		static constexpr LayerMask FromLayer(CollisionLayer layer) noexcept
		{
			return FromLayer(ToIndex(layer));
		}

		//! 一つのレイヤー番号に属するLayerMaskを返す。無効なレイヤーの場合はNone()を返す。
		//! @param [in] layer レイヤー番号
		//! @return layerだけを含むLayerMask
		static constexpr LayerMask FromLayer(uint8_t layer) noexcept
		{
			return IsValidLayer(layer)
				? LayerMask(ValueType{ 1u } << layer)
				: None();
		}

		//! 複数のレイヤーに属するLayerMaskを返す。無効なレイヤーは無視される。
		//! @param [in] layers レイヤーの並び
		//! @return layersを全部含むLayerMask
		static constexpr LayerMask FromLayers(
			std::initializer_list<CollisionLayer> layers) noexcept
		{
			LayerMask result = None();
			for (const CollisionLayer layer : layers) {
				result.AddLayer(layer);
			}
			return result;
		}

		//! 内部表現の値を取得する。
		//! @return 1ビットが1つのレイヤーを表すフラグ
		constexpr ValueType GetValue() const noexcept { return m_value; }
		//! LayerMaskがどのレイヤーにも属さないかどうかを判定する。
		//! @retval true  どのレイヤーも含まない
		//! @retval false 1つ以上のレイヤーを含む
		constexpr bool IsEmpty() const noexcept { return m_value == 0u; }

		//! 指定したレイヤーがMaskに含まれているかどうかを判定する。
		//! @param [in] layer レイヤー
		//! @retval true  含まれている
		//! @retval false 含まれていない
		constexpr bool Contains(CollisionLayer layer) const noexcept
		{
			return Contains(ToIndex(layer));
		}

		//! 指定したレイヤー番号がMaskに含まれているかどうかを判定する。
		//! @param [in] layer レイヤー番号
		//! @retval true  含まれている
		//! @retval false 含まれていない・無効なレイヤー番号
		constexpr bool Contains(uint8_t layer) const noexcept
		{
			return IsValidLayer(layer) &&
				(m_value & (ValueType{ 1u } << layer)) != 0u;
		}

		//! 二つのマスクに共通するレイヤーがあるかどうかを判定する。
		//! @detail Collider同士の可否判定はContainsで互いの所属Layerを確認する。
		//! @param [in] other 比べるマスク
		//! @retval true  共通するレイヤーがある
		//! @retval false 共通するレイヤーが無い
		constexpr bool Intersects(LayerMask other) const noexcept
		{
			return (m_value & other.m_value) != 0u;
		}

		//! 定義済みレイヤーを許可リストに追加する。
		//! @param [in] layer 足すレイヤー
		//! @retval true  足した（元から含んでいた時も）
		//! @retval false 無効なレイヤーで、何もしなかった
		constexpr bool AddLayer(CollisionLayer layer) noexcept
		{
			return AddLayer(ToIndex(layer));
		}

		//! レイヤー番号を許可リストに追加する。
		//! @param [in] layer 足すレイヤー番号
		//! @retval true  足した（元から含んでいた時も）
		//! @retval false 無効なレイヤー番号で、何もしなかった
		constexpr bool AddLayer(uint8_t layer) noexcept
		{
			if (!IsValidLayer(layer)) {
				return false;
			}

			m_value |= ValueType{ 1u } << layer;
			return true;
		}

		//! 定義済みレイヤーを許可リストから削除する。
		//! @param [in] layer 消すレイヤー
		//! @retval true  消した（元から含んでいなかった時も）
		//! @retval false 無効なレイヤーで、何もしなかった
		constexpr bool RemoveLayer(CollisionLayer layer) noexcept
		{
			return RemoveLayer(ToIndex(layer));
		}

		//! レイヤー番号を許可リストから削除する。
		//! @param [in] layer 消すレイヤー番号
		//! @retval true  消した（元から含んでいなかった時も）
		//! @retval false 無効なレイヤー番号で、何もしなかった
		constexpr bool RemoveLayer(uint8_t layer) noexcept
		{
			if (!IsValidLayer(layer)) {
				return false;
			}

			m_value &= ~(ValueType{ 1u } << layer);
			return true;
		}

		//! 2つのマスクのどちらかに含まれるレイヤーを全部まとめる。
		//! @param [in] left  1つ目のマスク
		//! @param [in] right 2つ目のマスク
		//! @return 和のマスク
		friend constexpr LayerMask operator|(LayerMask left, LayerMask right) noexcept
		{
			return LayerMask(left.m_value | right.m_value);
		}

		//! 2つのマスクの両方に含まれるレイヤーだけを残す。
		//! @param [in] left  1つ目のマスク
		//! @param [in] right 2つ目のマスク
		//! @return 共通部分のマスク
		friend constexpr LayerMask operator&(LayerMask left, LayerMask right) noexcept
		{
			return LayerMask(left.m_value & right.m_value);
		}

		//! 同じレイヤーの組み合わせかを比べる。
		//! @param [in] other 比べる相手のマスク
		//! @retval true  同じ
		//! @retval false 違う
		constexpr bool operator==(const LayerMask& other) const noexcept = default;

	private:
		ValueType m_value = 0u;	//!< 内部表現の32ビットフラグ
	};
} // namespace Engine
