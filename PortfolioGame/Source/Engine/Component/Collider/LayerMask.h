#pragma once

#include <cstdint>
#include <initializer_list>

namespace Engine {
	// Colliderが所属するレイヤー。
	// プロジェクト固有のレイヤーを増やす場合は、0～31の範囲でここへ追加する。
	enum class CollisionLayer : uint8_t {
		Default = 0,
		Player = 1,
		Enemy = 2,
		Wall = 3,
		Ground = 4,
		Item = 5,
		Goal = 6,
	};

	// 複数のCollisionLayerを32ビットのフラグとしてまとめて扱う値型。
	// Colliderでは「衝突を許可する相手レイヤー一覧」として使用する。
	class LayerMask final {
	public:
		// LayerMaskの内部表現は32ビットの符号なし整数。
		using ValueType = uint32_t;
		// 最大32個のレイヤーをサポートする。
		static constexpr uint8_t MaxLayerCount = 32;

		constexpr LayerMask() noexcept = default;
		explicit constexpr LayerMask(ValueType value) noexcept
			: m_value(value)
		{}

		static constexpr bool IsValidLayer(uint8_t layer) noexcept
		{
			return layer < MaxLayerCount;
		}

		static constexpr uint8_t ToIndex(CollisionLayer layer) noexcept
		{
			return static_cast<uint8_t>(layer);
		}

		// どのレイヤーにも属さないLayerMaskを返す。
		static constexpr LayerMask None() noexcept
		{
			return LayerMask(0u);
		}

		// 全てのレイヤーに属するLayerMaskを返す。
		static constexpr LayerMask Everything() noexcept
		{
			return LayerMask(0xFFFFFFFFu);
		}

		// 一つのレイヤーに属するLayerMaskを返す。無効なレイヤーの場合はNone()を返す。
		static constexpr LayerMask FromLayer(CollisionLayer layer) noexcept
		{
			return FromLayer(ToIndex(layer));
		}

		static constexpr LayerMask FromLayer(uint8_t layer) noexcept
		{
			return IsValidLayer(layer)
				? LayerMask(ValueType{ 1u } << layer)
				: None();
		}

		// 複数のレイヤーに属するLayerMaskを返す。無効なレイヤーは無視される。
		static constexpr LayerMask FromLayers(
			std::initializer_list<CollisionLayer> layers) noexcept
		{
			LayerMask result = None();
			for (const CollisionLayer layer : layers) {
				result.AddLayer(layer);
			}
			return result;
		}

		// 内部表現の値を取得する。
		constexpr ValueType GetValue() const noexcept { return m_value; }
		// LayerMaskがどのレイヤーにも属さないかどうかを判定する。
		constexpr bool IsEmpty() const noexcept { return m_value == 0u; }

		// 指定したレイヤーがMaskに含まれているかどうかを判定する。
		constexpr bool Contains(CollisionLayer layer) const noexcept
		{
			return Contains(ToIndex(layer));
		}

		constexpr bool Contains(uint8_t layer) const noexcept
		{
			return IsValidLayer(layer) &&
				(m_value & (ValueType{ 1u } << layer)) != 0u;
		}

		// 二つのマスクに共通するレイヤーがあるかどうかを判定する。
		// Collider同士の可否判定はContainsで互いの所属Layerを確認する。
		constexpr bool Intersects(LayerMask other) const noexcept
		{
			return (m_value & other.m_value) != 0u;
		}

		// 定義済みレイヤーを許可リストに追加
		constexpr bool AddLayer(CollisionLayer layer) noexcept
		{
			return AddLayer(ToIndex(layer));
		}

		constexpr bool AddLayer(uint8_t layer) noexcept
		{
			if (!IsValidLayer(layer)) {
				return false;
			}

			m_value |= ValueType{ 1u } << layer;
			return true;
		}

		// 定義済みレイヤーを許可リストから削除
		constexpr bool RemoveLayer(CollisionLayer layer) noexcept
		{
			return RemoveLayer(ToIndex(layer));
		}

		constexpr bool RemoveLayer(uint8_t layer) noexcept
		{
			if (!IsValidLayer(layer)) {
				return false;
			}

			m_value &= ~(ValueType{ 1u } << layer);
			return true;
		}

		friend constexpr LayerMask operator|(LayerMask left, LayerMask right) noexcept
		{
			return LayerMask(left.m_value | right.m_value);
		}

		friend constexpr LayerMask operator&(LayerMask left, LayerMask right) noexcept
		{
			return LayerMask(left.m_value & right.m_value);
		}

		constexpr bool operator==(const LayerMask& other) const noexcept = default;

	private:
		ValueType m_value = 0u;	// 内部表現の32ビットフラグ
	};
} // namespace Engine
