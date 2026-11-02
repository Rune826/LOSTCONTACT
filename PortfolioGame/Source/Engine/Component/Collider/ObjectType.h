#pragma once

namespace Engine {
	// 衝突イベントを受けた側が、相手の役割を判別するためのタグ。
	// 衝突を行うかどうかはCollisionLayerとLayerMaskで別に管理する。
	enum class ObjectType {
		None = 0,
		Player,
		Enemy,
		Wall,
		Ground,
		Item,
		Goal,
		// 追加のオブジェクトタイプをここに追加できます
	};
} // namespace Engine
