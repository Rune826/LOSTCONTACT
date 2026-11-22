#pragma once

namespace Game {
	namespace Component {
		// 警備兵の「連携」の調整値をまとめた束（警備兵の種類ごとの値。インスペクターの「連携」に出す）。
		// 後で難易度の段階として、束ごと差し替えられるようにしておく。数値の正本はPrefabs.json（無いキーはここの初期値）。
		struct EnemyTacticsTuning {
			// 声。届く半径（水平）・届くまでの秒数・見ている間に居場所を叫ぶ間隔。
			float AlertRadius = 600.0f;
			float CalloutDelay = 0.4f;
			float SpottedCalloutInterval = 0.5f;
			// 推定の広がり。仲間の声で知った位置の最初のあいまいさ（自分の目・物音は0から）、
			// 知ってから主人公が動いたと見る速さ（主人公の走りより遅く見る。難易度の一番効くつまみ）、広がりの上限。
			float CalloutUncertainty = 40.0f;
			float AssumedTargetSpeed = 90.0f;
			float MaxUncertainty = 300.0f;
		};
	} // namespace Component
} // namespace Game
