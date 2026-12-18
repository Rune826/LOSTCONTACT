//! @file EnemyTacticsTuning.h
//! @brief Enemyの「連携」の調整値をまとめた束EnemyTacticsTuning

#pragma once

namespace Game {
	namespace Component {
		//! Enemyの「連携」の調整値をまとめた束（Enemyの種類ごとの値。インスペクターの「連携」に出す）。
		//! @detail 後で難易度の段階として、束ごと差し替えられるようにしておく。数値の正本はPrefabs.json（無いキーはここの初期値）。
		struct EnemyTacticsTuning {
			//--------------------------------------------------------------
			//! @name 声
			//--------------------------------------------------------------
			//!@{

			float AlertRadius = 600.0f;				//!< 声の届く半径（水平）
			float CalloutDelay = 0.4f;				//!< 声が届くまでの秒数
			float SpottedCalloutInterval = 0.5f;	//!< 見ている間に居場所を叫ぶ間隔（秒）

			//!@}

			//--------------------------------------------------------------
			//! @name 推定の広がり
			//--------------------------------------------------------------
			//!@{

			//! 仲間の声で知った位置の最初のあいまいさ（半径）。自分の目・物音は0から。
			float CalloutUncertainty = 40.0f;
			//! 知ってからPlayerが動いたと見る速さ。
			//! @detail Playerの走りより遅く見る。難易度の一番効くつまみ。
			float AssumedTargetSpeed = 90.0f;
			float MaxUncertainty = 300.0f;	//!< 広がりの上限（半径）

			//!@}

			//--------------------------------------------------------------
			//! @name 立ち位置（見えていない間の役と行き先）
			//--------------------------------------------------------------
			//!@{

			//! 出口を押さえる役を使うか（難易度の段階と、検証で使わない時と比べるため）。
			bool UseHoldExit = true;
			//! 回り込む役を使うか（難易度の段階と、検証で使わない時と比べるため）。
			bool UseFlank = true;
			//! 見失った後（追跡）に、仲間と探す所を分けるか。
			bool UseSplitSearch = true;
			//! 探す地点を選ぶ範囲（推定の中心からの道のり。推定の半径の方が大きければそちら）。
			float SearchMinRadius = 150.0f;
			//! 役を決め直す間隔（秒。Enemyごとに始まりをずらす）。
			float DecideInterval = 0.5f;
			float CommitSeconds = 1.5f;				//!< 一度決めたら続ける秒数
			float RedecideJumpDistance = 150.0f;	//!< 推定がこれより大きく動いたらすぐ決め直す距離
			float FreshSightSeconds = 1.0f;			//!< 自分の目で見てからこの秒数の間は、まっすぐ追う
			float IntentRepeatSeconds = 1.5f;		//!< 行き先の宣言を念押しする間隔（秒）
			//! 聞いた宣言を忘れる秒数（眠った仲間の受け持ちは自然に誰かが引き継ぐ）。
			float IntentForgetSeconds = 2.5f;
			float ExitMarginSeconds = 0.5f;	//!< 出口へPlayerより何秒先に着ければ押さえに行くか
			float HoldMaxSeconds = 8.0f;	//!< 押さえている出口を、推定がこれより古くなるまで押さえ続ける
			//! 回り込む時に仲間の入る向きと違えるべき最小の角度（度）。
			float FlankMinAngleDegrees = 90.0f;
			float FlankMaxAge = 6.0f;		//!< 回り込むのをやめる推定の古さ（秒）
			float FlankRadius = 150.0f;		//!< 開けた所で回り込む点の、推定の中心からの距離

			//!@}

			//--------------------------------------------------------------
			//! @name 見失った後（確かめる役と見張り役）
			//--------------------------------------------------------------
			//!@{

			//! 見失った後、最後に知った位置にいちばん近い1人だけが確かめに行き、ほかは見張るか。
			//! @detail falseにすると、全員が最後に知った所へ向かう（前の挙動。自己検証で比べるため）。
			bool UseSingleInvestigator = true;
			//! 自分に見えておらず、知ってからこの秒数が過ぎたら、全員が見失ったとみなす（追跡はいつも見失った扱い）。
			//! @detail 居場所の叫びの間隔と声の遅れを足した長さより長くする（仲間が見ている間に見失った扱いにしない）。
			float LostConfirmSeconds = 1.2f;
			//! 確かめる役を比べる仲間は、知っているPlayerの位置が自分の知っている位置とこれより近い者だけ。
			float ClaimSameSpotRadius = 150.0f;
			//! 見張りに使う物陰の、最後に知った所からの距離の上限。
			float WatchCoverMaxRange = 420.0f;

			//!@}

			//--------------------------------------------------------------
			//! @name 物陰で撃ち合う（見えている間）
			//--------------------------------------------------------------
			//!@{

			bool UseCover = true;					//!< 物陰で撃ち合うか
			float CoverMaxTravel = 350.0f;			//!< 物陰までの道のりの上限
			float CoverMinRange = 120.0f;			//!< Playerとの距離の下限（これより近い物陰は使わない）
			float CoverPreferredRange = 280.0f;		//!< 物陰を選ぶ時に好むPlayerとの距離
			float CoverKeepSeconds = 4.0f;			//!< 見失ってから物陰に留まる秒数
			float CoverHideSeconds = 1.6f;			//!< 隠れる秒数
			float CoverHideSpread = 0.6f;			//!< 隠れる秒数の揺れ幅（±）
			float CoverExposeMaxSeconds = 3.0f;		//!< 身を出している秒数の上限
			int CoverBurstsPerExpose = 1;			//!< 1回身を出して撃つ連射の数
			float CoverRecheckInterval = 0.5f;		//!< 物陰を見直す間隔（秒）
			//! 隠れている間に弾倉を替える残りの弾数（これより少なければ替える）。
			int CoverReloadBelow = 8;

			//!@}
		};
	} // namespace Component
} // namespace Game
