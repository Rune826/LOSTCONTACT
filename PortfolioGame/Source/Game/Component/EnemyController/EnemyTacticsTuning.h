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
			// 立ち位置（見えていない間の役と行き先）。出口を押さえる・回り込むを使うか（難易度の段階と、検証で使わない時と比べるため）。
			bool UseHoldExit = true;
			bool UseFlank = true;
			// 見失った後（追跡）に、仲間と探す所を分けるか。探す地点を選ぶ範囲（推定の中心からの道のり。推定の半径の方が大きければそちら）。
			bool UseSplitSearch = true;
			float SearchMinRadius = 150.0f;
			// 決め直す間隔（警備兵ごとに始まりをずらす）・一度決めたら続ける秒数・推定がこれより大きく動いたらすぐ決め直す距離・
			// 自分の目で見てからこの秒数の間は、まっすぐ追う。
			float DecideInterval = 0.5f;
			float CommitSeconds = 1.5f;
			float RedecideJumpDistance = 150.0f;
			float FreshSightSeconds = 1.0f;
			// 行き先の宣言を念押しする間隔と、聞いた宣言を忘れる秒数（眠った仲間の受け持ちは自然に誰かが引き継ぐ）。
			float IntentRepeatSeconds = 1.5f;
			float IntentForgetSeconds = 2.5f;
			// 出口へ主人公より何秒先に着ければ押さえに行くか。回り込む時に仲間の入る向きと違えるべき最小の角度（度）・
			// 回り込むのをやめる推定の古さ・開けた所で回り込む点の、推定の中心からの距離。
			float ExitMarginSeconds = 0.5f;
			float HoldMaxSeconds = 8.0f;	// 押さえている出口を、推定がこれより古くなるまで押さえ続ける
			float FlankMinAngleDegrees = 90.0f;
			float FlankMaxAge = 6.0f;
			float FlankRadius = 150.0f;
			// 物陰で撃ち合う（見えている間）。使うか・物陰までの道のりの上限・主人公との距離の下限・好む距離・
			// 見失ってから物陰に留まる秒数・隠れる秒数とその揺れ幅・身を出している秒数の上限・1回身を出して撃つ連射の数・
			// 物陰を見直す間隔・隠れている間に弾倉を替える残りの弾数（これより少なければ替える）。
			bool UseCover = true;
			float CoverMaxTravel = 350.0f;
			float CoverMinRange = 120.0f;
			float CoverPreferredRange = 280.0f;
			float CoverKeepSeconds = 4.0f;
			float CoverHideSeconds = 1.6f;
			float CoverHideSpread = 0.6f;
			float CoverExposeMaxSeconds = 3.0f;
			int CoverBurstsPerExpose = 1;
			float CoverRecheckInterval = 0.5f;
			int CoverReloadBelow = 8;
		};
	} // namespace Component
} // namespace Game
