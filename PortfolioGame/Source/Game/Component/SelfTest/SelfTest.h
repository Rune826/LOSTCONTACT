//! @file SelfTest.h
//! @brief 実際のゲームの中で、決まった配置で動きを測って確かめる自己検証のSelfTestコンポーネント

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "../../../Engine/Component/Component.h"
#include "../../../Engine/Utility/CommonTypes.h"

namespace Engine {
	namespace Component {
		class Transform;
	}
}

namespace Game {
	namespace Component {
		class CharacterFigure;
		class EnemyController;
		class EnemyGun;
		class EnemyVision;
		class PlayerCamera;
		class PlayerController;
		class PlayerCover;
		class PlayerDamageScreen;
		class PlayerFootsteps;
		class EnemyFootsteps;
		class PlayerHealth;
		class PlayerHiding;
		class PlayerTranquilizer;
		class StageFlow;

		//! 実際のゲームの中で、決まった配置で動きを測り、企画書の初版値どおりかを確かめる自己検証。
		//! @detail 測る物は、Enemyの視認係数と状態・Playerの速さ・戦闘態勢のEnemyからの逃走・捕獲など。
		//! 起動引数に `--selftest` を付けたDebugビルドだけで動く。
		//!
		//! 自己検証の間は消音（AudioManager）なので、足音は数えるだけで一度も鳴らさない。
		//! 結果は実行フォルダの selftest_result.txt とコンソールへ出し、全項目が終わるとゲームを閉じる。
		//!
		//! Player・Enemy・ステージ進行・低い物陰は別GameObjectの非所有参照。Sceneはこれを最初に破棄する。
		class SelfTest final : public Engine::Component::Component {
		public:
			//! 検証に使う、Enemy1体ぶんのComponentへの参照（どれも非所有）。
			struct EnemyRefs {
				EnemyController* Controller = nullptr;			//!< 動きと状態
				EnemyVision* Vision = nullptr;					//!< 視界と視認係数
				Engine::Component::Transform* Body = nullptr;	//!< 体の位置と向き
				EnemyGun* Gun = nullptr;						//!< 銃
				EnemyFootsteps* Footsteps = nullptr;			//!< 足音。無くてもよい
			};

			//! 検証に使う、別GameObjectのComponentへの参照の一覧（どれも非所有）。
			struct Targets {
				Engine::Component::Transform* Player = nullptr;		//!< Playerの位置と向き
				PlayerController* PlayerControl = nullptr;			//!< Playerの操作
				PlayerFootsteps* Footsteps = nullptr;				//!< Playerの足音
				PlayerHiding* Hiding = nullptr;						//!< 隠れ場所の出入り
				PlayerHealth* Health = nullptr;						//!< Playerの体力
				PlayerDamageScreen* DamageScreen = nullptr;			//!< 撃たれた時の画面の効果
				PlayerTranquilizer* Tranquilizer = nullptr;			//!< Playerの麻酔銃
				CharacterFigure* PlayerFigure = nullptr;			//!< Playerの見た目の人型
				PlayerCover* Cover = nullptr;						//!< Playerのカバー
				PlayerCamera* Camera = nullptr;						//!< Playerのカメラ
				std::vector<EnemyRefs> Enemies;	//!< [0]=EnemyA（検証中は端へ退かす）、[1]=EnemyB（検証に使う）
				StageFlow* Stage = nullptr;							//!< ステージ進行
				Engine::Component::Transform* LowCover = nullptr;	//!< 低い物陰。使わない間は床の下へ退かす
				Engine::Component::Transform* CornerBox = nullptr;	//!< 角を回り込む確認用の高い箱。使わない間は床の下へ退かす
				Engine::Component::Transform* BarrelA = nullptr;	//!< 小物の樽（ステージと同じ作り）。使わない間は床の下へ退かす
				Engine::Component::Transform* BarrelB = nullptr;	//!< 2本目の樽
				//! 出口を押さえる確認用の小部屋の仮の壁（南・北・西の扉の南・西の扉の北の順）。使わない間は床の下へ退かす。
				std::vector<Engine::Component::Transform*> RoomWalls;
				//! 物陰で撃ち合う確認用の低い箱（幅80・高さ60・厚さ40）。使わない間は床の下へ退かす。
				Engine::Component::Transform* CoverCrate = nullptr;
			};

			//  起動引数に `--selftest` が付いているかを返す。
			//! @retval true  付いている
			//! @retval false 付いていない
			static bool IsRequested() noexcept;

			//  検証に使うPlayer・Enemy・ステージ進行・物陰への参照を受け取って作る。
			//! @param [in] targets 検証に使う参照の一覧。どれかが欠けていると、Initで自己検証を中止する
			explicit SelfTest(Targets targets) noexcept;

			void Init() override;
			//  頼まれていれば、隠れ場所に出入りする。
			//! @param [in] deltaTime 使わない
			void Update(float deltaTime) override;
			void LateUpdate(float deltaTime) override;
			void Uninit() override;

		private:
			//! 自己検証の項目の種類。種類ごとに、UpdateCaseでの測り方が決まる。
			enum class CaseKind {
				Fill,			//!< 視認係数が0から100になるまでの秒数を測る（Enemyは止めたまま。状態は変わらない）。
				NoFill,			//!< 一定時間、視認係数が上がらないことを確かめる。
				Speed,			//!< Playerの移動の速さを測る。
				HealthRegenStill,	//!< 止まっている間、体力が決めた速さで戻ることを確かめる。
				//! 歩くと戻りが遅くなり、走るとほとんど戻らず、壁へ走り込んで進めない間も走っている扱いになることを確かめる。
				HealthRegenMoving,
				//! 撃たれると画面が赤く光って撃たれた音を鳴らそうとし、縁の赤みが体力に合った広がりへ寄り、
				//! 体力が戻ると消えることを確かめる。
				DamageScreen,
				//! 戦闘態勢で見えているEnemyが、止まって構え、決めた間隔で連射と小休止を繰り返すことを確かめる。
				//! @detail 弾倉を撃ち切ると決めた秒数で替え、当たった数が「狙いの良さ」の合計と合い、
				//! ダメージが毎回同じでないことも確かめる。
				GunBurst,
				GunFarCrouch,	//!< 遠くでしゃがんでいるPlayerには、当たりにくいことを確かめる。
				GunCoverAim,	//!< 低い物陰でしゃがむと狙えず、立つと頭だけ狙え、物陰が無ければ胴を狙えることを確かめる。
				GunAllyInLine,	//!< 仲間が射線にいる間は撃たず、どくと撃つことを確かめる。
				GunNoise,		//!< 銃声を聞いた巡回中の仲間が、調べに来る（捜索になる）ことを確かめる。
				HideSeenShot,	//!< 隠れる瞬間を見られると、隠れ場所の中でも撃たれて体力が減ることを確かめる。
				//! 撃たれると体力が減って撃たれた向きが残り、決めた秒数は戻らず、その後に戻り始め、無敵の間は減らないことを確かめる。
				HealthRegenDelay,
				//! 見た目の人型の背丈（立ち・しゃがみ）と、歩き・走りでモーションの進む速さが実際の速さと合う
				//! （足が滑らない）ことを確かめる。
				FigureHeight,
				//! 構えたまま後ろ・前へ歩くと、その向きへ進むモーションを使い、進む距離と向きが実際と合う
				//! （足が滑らない）ことを確かめる。
				AimWalkFeet,
				CoverEnter,		//!< 壁へ押し続けるとカバーに入り、肩を壁に付けて壁に沿った向きを向くことを確かめる。
				CoverEnterNearEdge,	//!< 壁の端の近くで押しても、体が全部壁の陰に入る所まで寄ってカバーに入ることを確かめる。
				//! カバー中は壁に沿って動いて進む向きを向き（足音なし）、体が全部壁の陰に入る所で止まることを確かめる。
				CoverSlide,
				CoverEdgeAim,	//!< 壁の端で構えると体を端の外へ出して撃て、離すと元の位置のカバーへ戻ることを確かめる。
				CoverMiddleAim,	//!< 壁の途中で構えるとカバーを抜けることを確かめる。
				//! 壁の途中で構えてカバーを抜け、離して壁へ押し続けると、構える前と同じ向きで入り直すことを確かめる。
				CoverReenterFacing,
				CoverTurn,		//!< カバー中に向きを変える時、壁の側を向かずに壁と反対側を回ることを確かめる。
				//! カバー中に向きを変えると、視点の寄せる側が、Fキーの切り替えよりゆっくり、折り返さずに反対へ移ることを確かめる。
				CoverTurnCamera,
				//! カバーで止まった所から反対へ短く入力しても、見た目の体が壁の外を向いたままで、向きが飛ばないことを確かめる。
				CoverTurnBody,
				//! 高い壁のカバーで壁に沿って動く間も、見た目の体が壁の外を向いたまま横歩きし、
				//! モーションの進む距離と向きが実際と合うことを確かめる。
				CoverSneakBody,
				CoverEdgeHidden,	//!< 壁の端でカバーしている間は壁の向こうのEnemyに見つからず、体を出すと見つかることを確かめる。
				//! 低い物陰ではしゃがんでカバーし、構えると立ち上がり、離すとしゃがみに戻り、離れる方へ入力すると抜けることを確かめる。
				CoverLowExit,
				CoverCornerInner,	//!< 内側の角でさらに押すと、前の壁へ移って向きを変えることを確かめる。
				CoverCornerOuter,	//!< 箱の角でさらに押すと、角を回って側面へ移り、同じ入力を続けても抜けないことを確かめる。
				CoverNarrow,	//!< 体の幅と変わらない細い物にはカバーに入らず、同じ物を体より広くすると入ることを確かめる。
				CoverBarrels,	//!< 小物の樽1本にはカバーに入らず、2本を隙間なく並べると入ることを確かめる。
				//! 構えていない時も視点が横へ寄り、側を替えると反対へ移り、距離（見える広さ）は変わらないことを確かめる。
				ShoulderSwitch,
				ChaseEscape,	//!< 戦闘態勢のEnemyに追われてから走ると、Enemyとの距離が開くことを確かめる。
				NoiseRange,		//!< 足音の物音が、決めた半径の内側には届き、外側には届かないことを確かめる。
				NoiseSilent,	//!< 物音が出ていないことを確かめる。
				CrouchStep,		//!< しゃがみ歩きは、物音を出さずに、歩きより小さい足音だけを鳴らすことを確かめる。
				StepCount,		//!< 足音を鳴らす回数（間隔）と、消音中は実際には鳴らないことを確かめる。
				//! 歩くEnemyの足音が、聞こえる距離の内で足が床に着くたびに鳴り、カメラから見た左右へ振り分けられることを確かめる。
				EnemyStepSound,
				Investigate,	//!< 物音を聞いたEnemyが、音の地点へ捜索しに行き、見回して、警戒を経て巡回へ戻ることを確かめる。
				MuteCheck,		//!< 自己検証の間、音を一度も鳴らしていないことを確かめる。
				//! 足音のWAVを読み込め、音声の出力先も作れていることを確かめる（鳴らさない）。
				//! @detail PlayerとEnemyの足音が、歩き・走りとも2本以上あり、続けて同じ音を選ばず、どの音も選ばれることも確かめる。
				//! Playerの麻酔銃が発射音を読めていることも確かめる（組み立ての後で渡すパスを、読み落とさないか）。
				SoundAsset,
				//! ビヘイビアツリーで、優先の高い枝の条件が成り立つとそちらへ移り、走っていた行動を中断して片付けることを確かめる（計算だけ）。
				//! @detail 条件が崩れると元の枝へ戻り、木を最初からにすると走っている行動を中断することも確かめる。
				BehaviorTreeSwitch,
				//! 決めたマス目（壁に扉が1つ・部屋の中に柱）から、部屋を2つ・出入口を1つと見分ける事を確かめる（計算だけ）。
				//! @detail 柱のそばの隙間を出入口にしない事も確かめる。当たり判定は使わない。
				NavRegions,
				//! 見えているPlayerとの間に低い箱を挟む所へ移り、しゃがんで隠れては立って撃つ事を確かめる（実際のEnemy）。
				//! @detail 隠れている間は撃たず、Playerから頭が見えず、弾倉を隠れている間に替える事も確かめる。
				CoverFight,
				//! 撃ち合っている物陰が、Playerに回り込まれて役に立たなくなると、そこに隠れ続けない事を確かめる。
				CoverFlanked,
				//! Playerの向こう（外れた弾が飛ぶ先）に仲間がいる間は撃たず、どくと撃つ事を確かめる（挟み撃ちの誤射を防ぐ）。
				GunAllyBeyond,
				//! 出口が1つの小部屋の中のPlayerを2体が知り、近い1体が確かめに行く間、もう1体（見張り役）が
				//! Playerより先に着ける扉の外に立ち、部屋の中を向いて構えて待ち続ける事を確かめる。
				//! @detail 見えない設定にして、立ち位置だけを見る。
				TacticsHoldExit,
				//! 確かめる役を1人にしない設定で、同じ所で見失った2体が、追跡で探す地点を、同じ時に同じ所にしない（手分けする）事を確かめる。
				TacticsSplitSearch,
				//! 壁の向こうのPlayerを知った2体が、壁の両端に分かれて回り込み、連携を切ると同じ側から回る事を確かめる。
				//! @detail 見ている仲間がいる時と同じに、検証の側から居場所の叫びを間隔ごとに叫び、知っている位置を新しく保つ。
				TacticsFlank,
				//! 同じ置き方で、壁を回った後もPlayerが見えないままの時、2体が「追う」と「回り込む」を行き来しない事を確かめる。
				//! @detail 先に追うと決めた方は追い続け、回り込んだ方は着いた後に回り込みへ戻らない。
				//! 見ている仲間がいる時と同じに、検証の側から居場所の叫びを間隔ごとに叫ぶ。
				TacticsFlankSteady,
				//! 同じ所で見失った2体のうち、最後に知った所にいちばん近い1体だけが確かめる役になってそこへ着き、
				//! もう1体は見張り役になって、近づかずに構えて見張る事を確かめる。
				//! @detail 声が届いて受け持ちが決まるまでの様子見の間に、走り続けない事も確かめる。
				TacticsLostRoles,
				//! 同じ置き方で最後まで待ち、確かめる役が戦闘扱いを解くと、見つからないの知らせで見張り役も同じ時に解き、
				//! 見張り役は警戒→巡回、確かめる役は捜索→警戒→巡回と戻る事を確かめる。
				TacticsLostAllClear,
				//! 同じ置き方で、受け持ちが決まった後に確かめる役を眠らせると、宣言が忘れられた所で
				//! もう1体が確かめる役を引き継ぎ、最後に知った所へ着く事を確かめる。
				TacticsLostHandover,
				//! 同じ置き方で、受け持ちが決まった後に、新しい居場所の叫びと、それより古い見つからないの知らせを続けて届け、
				//! 見張り役が古い知らせで戦闘扱いを解かない事を確かめる。
				TacticsLostStaleAllClear,
				//! 立ち位置の計算が、Playerより先に着ける出口を押さえ、先に決めた仲間の出口は譲る事を確かめる（計算だけ）。
				//! @detail 仲間と違う向きから回り込み、同じ入力なら仲間の宣言の順に関わらず同じ答えを返す事も確かめる。
				TacticsChoice,
				//! 見失った後に確かめる役を決める計算が、名乗った道のりの小さい方（同じなら番号の小さい方）を選ぶ事を確かめる（計算だけ）。
				//! @detail 離れた所を知っている仲間と、名乗っていない仲間とは比べず、宣言の順に左右されない事も確かめる。
				TacticsClaim,
				//! 決めたマス目と高さ（箱・柱・端の空いた高い壁）から、物陰を正しく作る事を確かめる（計算だけ）。
				//! @detail 箱の周りに低い物陰、壁の端に身を出す点のある高い物陰を作り、柱の脇には作らない。
				NavCoverPoints,
				//! 物陰の選び方が、Playerとの間に箱を挟む面を選ぶ事を確かめる（計算だけ）。
				//! @detail 同じ入力なら仲間の宣言の順に関わらず同じ答えで、先に決めた仲間の物陰と、
				//! 仲間が射線に入る物陰を選ばない事も確かめる。
				CoverChoice,
				//! 1点からの長さ（ダイクストラ）が、引いた経路の長さと合い、打ち切り・床の外は届かない事を確かめる（計算だけ）。
				NavDistanceField,
				//! Enemyの声が、決めた遅れの後に、届く半径の内側にだけ届き、届いたフレームの間だけ読めることを確かめる（計算だけ）。
				CalloutDelivery,
				//! 描画を軽くするために明かりを省く計算が、光の届く所を落とさないことを確かめる（計算だけ。描かない）。
				LightCulling,
				OverlayImages,	//!< 倒れた時の結果の表示（見出し・メニュー）の画像を、全部読めていることを確かめる。
				//! 物理ベースの材質（法線・ORM・発光の画像、.mtl の金属・粗さ）を、素材から読めていることを確かめる（描かない）。
				MaterialTextures,
				HideEnter,		//!< 隠れ場所の正面で隠れられることを確かめる。
				HideTooFar,		//!< 隠れ場所から遠いと隠れられないことを確かめる。
				//! 隠れ場所にカバーしたまま隠れても、正面に立って隠れる（カバーの位置へ戻されない）ことを確かめる。
				HideFromCover,
				HideExitSeen,	//!< 隠れ場所から出ると正面に姿が戻り、またEnemyに見つかることを確かめる。
				HideSeenEntering,	//!< 隠れる瞬間を見ていたEnemyには、すぐ見つかることを確かめる。
				HideEnterMoment,	//!< 見られたかは、前のフレームではなく隠れるその瞬間の視線で決まることを確かめる。
				//! 見られずに隠れていれば、追ってきたEnemyがそばまで来ても見つからず、決着しないことを確かめる。
				HideNotCaught,
				GoalCorner,		//!< 目標地点の角の斜め外側では、体が触れるまでクリアにならないことを確かめる。
				Clear,			//!< 目標地点に触れた瞬間にクリアになり、止まって結果が出ることを確かめる。
				//! 体力が尽きると倒れて決着し、操作が止まって伏せた姿勢になることを確かめる。
				//! @detail 倒れるモーションで体が床まで下がり、画面が暗い赤へ沈み、
				//! 決めた秒数だけ待ってから結果とリトライの案内が出ることも確かめる。
				Down,
				TranqNoAim,		//!< 構えていないと麻酔銃を撃てないことを確かめる。
				//! 構えて撃つと正面のEnemyに当たって眠り、弾が減り、発射音が出て、眠る間は見ないことを確かめる。
				TranqHit,
				TranqWake,		//!< 眠ったEnemyが決めた秒数で起き、撃たれた位置の方を向いて警戒になることを確かめる。
				TranqMiss,		//!< 外れた弾が当たった位置で着弾音を出すことを確かめる。
				TranqCooldown,	//!< 次の発射まで間隔があき、弾が0なら撃てないことを確かめる。
				TranqHidden,	//!< 隠れている間は構えられず、撃てないことを確かめる。
				//! 構えると麻酔銃が手に出て前を向き、左手が添えられ、離すと消える。Enemyはライフルを両手で持つ
				WeaponModel,
				//! 構えて視点を下・上へ向けると、上半身が曲がって銃口も下・上を向き、視点の向きに近いことを確かめる。
				WeaponAimPitch,
				//! 構えたまま歩いて視点を速く回しても、体がカメラの向きから遅れず、
				//! 構え始めは今までどおりの速さで向き直ることを確かめる。
				AimFastTurn,
				//! 構えたまま歩き出す・止まる・前後左右へ向きを変えても、銃の向きがかくっと変わらないことを確かめる。
				AimSteadyArms,
				//! 構え中は視点の上下が上半身の曲がる範囲で止まり、銃口も視点を向き、離すとふだんの範囲まで動くことを確かめる。
				CameraAimPitchLimit,
				CameraAimFraming,	//!< 構えると視点が上がって画角が狭まり（ズーム）、離すと戻ることを確かめる。
			//! 見る高さが、立ち→しゃがみ→匍匐の順に低くなり、しゃがんで構えるとしゃがんだ構えの高さになることを確かめる。
			//! @detail しゃがんで歩いてもしゃがみの高さのまま、しゃがんで構えたまま歩くと、
			//! 止まって構えた時より少し高くなることも確かめる。
			CameraPosture,
				CameraSmoothing,	//!< 視点の回転と追従が、飛ばずに滑らかに追い付き、置き直しでは一瞬で合うことを確かめる。
				TranqAllyNotice,	//!< 眠っているEnemyを見たEnemyが、そのそばまで捜索しに行くことを確かめる（眠り1回に1度）。
				EnemyCautionReturn,	//!< 警戒（警戒態勢）の間に見失うと、捜索にならずに巡回へ戻ることを確かめる。
				//! 視認係数が捜索の値を超えると引き上げられ、見えた位置へ歩いて行き、着くまで下がらないことを確かめる。
				EnemySearchApproach,
				//! 警戒・捜索を経て発見になり、100になって立ち止まり、決めた秒数の後に戦闘態勢になることを確かめる。
				EnemyDiscoverReact,
				EnemyDiscoverSleep,	//!< 発見の反応中に眠らせると、戦闘態勢にならず、仲間へも伝わらないことを確かめる。
				//! 自分の目で見て戦闘態勢になると、発見の叫びが決めた遅れの後に届き、半径内の仲間は戦闘態勢になることを確かめる。
				//! @detail 半径の外の仲間はならないことも確かめる。
				EnemyAlertRadius,
				//! 眠っている仲間・止めた仲間は、発見の叫びが届く所にいても戦闘態勢にならないことを確かめる。
				//! @detail 止めを解いても、居場所の叫びだけでは戦闘態勢にならないことも確かめる。
				EnemyAlertDeaf,
				//! 見ている1体の居場所の叫びで、見えていない仲間も少し遅れて位置を知って100のままになることを確かめる。
				//! @detail 叫びが止むと、最後に聞いてから決めた秒数の後に下がり始めることも確かめる。
				EnemySharedSight,
				//! 記憶の「たぶんこの辺り」の半径が、知ってからの時間で広がり、上限で止まることを確かめる（計算だけ）。
				MemoryUncertainty,
				//! 見失うと、戦闘態勢→追跡→捜索→警戒→巡回の順に、決めた秒数で戻ることを確かめる。
				EnemyCoolDown,
				EnemyRediscover,	//!< 追跡の間に見つけると、発見の反応を挟まずに100の戦闘態勢へ戻ることを確かめる。
				//! 見回しの間は体の向きが変わらず、頭を向けた側の物が見え（反対側は見えず）、見た目の銃も同じ側へ回ることを確かめる。
				EnemyLookAround,
				//! 向きを変える時は緩やかに回り始め、頭が先に行き先を向き、速さの上限を超えず、
				//! 行き過ぎずに行き先で止まることを確かめる。
				EnemyTurnSettle,
				//! その場で90°向きを変える間は足を踏み替えて回るモーションを再生することを確かめる。
				//! @detail 床に着いている足の向きと位置が変わらない（滑らない）ことも確かめる。
				EnemyTurnFeet,
				//! 経路探索のメッシュが作られ、区画の間の壁の両側が通れてつながり、壁の上は通れないことを確かめる（計算だけ）。
				NavMeshBuilt,
				//! 壁の向こうへの経路が壁を回り込み（直線より長い）、どの区間も通れない所を通らないことを確かめる（計算だけ）。
				NavPathDetour,
				EnemyPathNoise,		//!< 壁の向こうの物音へ、壁を回り込んで阻まれずに歩いて着くことを確かめる。
				//! 床の無い所への経路は失敗し、そこの物音を聞いたEnemyは歩き出さずに、
				//! その場で次の行動（見回し）へ移ることを確かめる。
				EnemyPathUnreachable,
				//! 低い箱越しにPlayerが見える戦闘態勢で、箱を押し続けずに回り込んで、
				//! 体が触れる手前まで近づくことを確かめる（不具合G15）。
				EnemyPathAroundBox,
				//! 2体を同じ地点へ向かわせても、体が重ならない（間が一定以上あく）ことを確かめる（不具合G16）。
				EnemySeparation,
				EnemyArriveEase,	//!< 歩き出しは加速し、行き先の手前で減速して、行き先を行き過ぎずに止まることを確かめる。
				//! 壁を回り込む時に、進む向きが角で急に変わらず（丸く回り）、通れない所へ入らないことを確かめる。
				EnemyCornerRound,
				//! Ctrlの短押しでしゃがみ・立ち、長押しで伏せ、伏せる途中は動けないことを確かめる。
				//! @detail 匍匐中は構えられず足音が出ず、短押しでしゃがみへ起き、Shiftで走ると立ち上がってから走ることも確かめる。
				ProneControl,
			//! 壁に阻まれて進めない間も、入力があれば走る・這うモーションが続き、入力をやめると止まることを確かめる。
			MotionBlocked,
			//! 壁に付いた所から、1フレームで進める一番長い距離だけ壁の中へ置いても、
			//! 手前へ押し戻される（壁を抜けない）ことを確かめる。
			WallStep,
			//! 匍匐で壁へ這い寄ると頭が壁の手前で止まり、壁際で伏せると見た目の体が壁から離れる向きへずれることを確かめる。
			//! @detail 壁際で向きを変える（壁の方を向く・ほぼ反対を向く）と、頭や足が壁に入らないよう
			//! 体が壁から離れながら回り切ることも確かめる。
			ProneWall,
			//! 匍匐中にSを押すと、向きを保ったまま足から下がる（這う動きは逆に再生）ことを確かめる。
			//! @detail A/Dを足すと下がりながら回り、足が壁の手前で止まることも確かめる。
			ProneBack,
			};

			//! 自己検証の項目1つ。
			struct Case {
				std::string Name;					//!< 項目名（結果の行とログに出す。`--selftest-only=` で絞る時にも使う）
				CaseKind Kind = CaseKind::Fill;		//!< 項目の種類
				std::function<void()> Setup;		//!< 配置。無ければ何も置かない
				float Expected = 0.0f;	//!< 期待する値。Speedは速さ、NoiseRangeは半径。Fillは配置から計算する。
				float Tolerance = 0.0f;				//!< Expectedの許す誤差
			};

			//  自己検証の項目を、走らせる順に全部作る。
			void BuildCases();
			//  今の項目を始める。前の項目の後始末をしてから配置し、記録を初めに戻す。
			void StartCase();
			//  今の項目を1フレーム進め、合否が決まれば項目を終える。
			//! @param [in] deltaTime 前のフレームからの経過秒数
			void UpdateCase(float deltaTime);
			//  今の項目の結果を記録して、次の項目へ進める。
			//! @param [in] passed 合格したか
			//! @param [in] detail 結果の説明（測った値など）
			void FinishCase(bool passed, const std::string& detail);
			//  全項目の結果と合否のまとめを selftest_result.txt とログへ出し、ゲームを閉じる。
			void FinishAll();

			//  麻酔銃の項目で、構えてから撃とうとする。
			//! @param [in] deltaTime 使わない
			//! @retval true  撃てた（このフレームで直前の1発が確定している）。撃つと段階を進める
			//! @retval false まだ撃てていない。撃てないまま決めた秒数を過ぎた時は、項目を不合格で終えている
			bool AimAndFire(float deltaTime);

			//--------------------------------------------------------------
			//! @name 配置の補助
			//! @detail yawは+Zを0とした向き（ラジアン）。
			//--------------------------------------------------------------
			//!@{

			//  回り込みの項目の置き方（2体を壁の南に置き、北のPlayerをすぐ知らせる）。
			//! @param [in] useTactics 連携（出口を押さえる・回り込む）を使うか
			void PlaceFlankers(bool useTactics);
			//  物陰の項目の置き方（EnemyBとPlayerの間に低い箱。EnemyBは物陰を使い、撃つ）。
			void PlaceCoverFight();
			//  index番目のEnemyを置き直し、向きと、止めるかを決める。
			//! @param [in] index    Targets::Enemiesの添字
			//! @param [in] position 置く位置
			//! @param [in] yaw      向き（ラジアン。+Zを0とする）
			//! @param [in] halted   trueで、移動も向き直りも状態の変化もしないよう止める
			void PlaceEnemy(std::size_t index, const Engine::Vector3& position, float yaw, bool halted);
			//  EnemyAとEnemyBを部屋の隅で外壁へ向けて止め、検証の邪魔をさせない。
			void ParkEnemies();
			//  全員のEnemyの足音を鳴らそうとした回数の合計を返す。
			//! @return 鳴らそうとした回数の合計
			std::uint64_t CountEnemySteps() const noexcept;
			//  index番目のEnemyの射程を、最初に読んだ値へ戻す。
			//! @param [in] index Targets::Enemiesの添字。最初に読んだ値が無ければ何もしない
			void UseGun(std::size_t index);
			//  Playerを置き直し、しゃがむかを決める。
			//! @param [in] position  置く位置
			//! @param [in] crouching trueでしゃがませる
			void PlacePlayer(const Engine::Vector3& position, bool crouching);
			//  低い物陰を置く。
			//! @param [in] position 置く位置
			void PlaceLowCover(const Engine::Vector3& position);
			//  検証用の物陰・箱・樽・小部屋の仮の壁を、全部床の下へ退かす。
			void HideLowCover();
			//  出口が1つの小部屋を、仮の壁で組む。
			void PlaceExitRoom();

			//!@}

			//  見失った後の受け持ちの項目の置き方（2体を最後に知らせる所から違う距離に置き、同じ所を知らせて見失わせる）。
			void PlaceLostPair();
			//  見失った後の受け持ちの項目で、受け持ち・位置・構え・状態の移り変わりを記録する（毎フレーム呼ぶ）。
			void TrackLostRoles();

			//  検証の側から、Enemyの声（居場所の叫び・見つからないの知らせ）を1つ叫ぶ。
			//! @param [in] kind         声の種類（CalloutManager::Kindの番号）
			//! @param [in] subject      知らせるPlayerの位置（叫ぶ位置も同じ所）
			//! @param [in] observedTime 知った時刻（CalloutManagerの時計）
			void EmitTestCallout(std::uint8_t kind, const Engine::Vector3& subject, float observedTime);
			//  Playerを見ている仲間がいる時と同じに、居場所の叫びを間隔ごとに叫ぶ（毎フレーム呼ぶ）。
			//! @param [in] subject   知らせるPlayerの位置
			//! @param [in] deltaTime 前のフレームからの秒数
			void UpdateAllySighting(const Engine::Vector3& subject, float deltaTime);

			//  全員のEnemyの視認係数を0へ戻す。
			void ResetAllVisibility();
			//  index番目のEnemyとPlayerの水平な距離を返す。
			//! @param [in] index Targets::Enemiesの添字
			//! @return 水平な距離
			float GetEnemyDistance(std::size_t index) const noexcept;
			//  企画書「警備兵の視界（初版の値）」「走る・しゃがむ（初版の値）」から、視認係数が0から100になるまでの秒数を求める。
			//! @param [in] distance EnemyとPlayerの距離
			//! @return 視認係数が0から100になるまでの秒数（Playerの今の姿勢・走りで変わる）
			float ExpectedFillSeconds(float distance) const noexcept;

			Targets m_targets;					//!< 検証に使う参照の一覧
			std::vector<Case> m_cases;			//!< 走らせる項目（走らせる順）
			std::vector<std::string> m_results;	//!< 終えた項目の結果の行
			std::size_t m_caseIndex = 0;		//!< 今の項目の添字
			bool m_isCaseStarted = false;		//!< 今の項目を配置し終えたか
			bool m_isFinished = false;			//!< 全項目を終えたか
			float m_caseTime = 0.0f;			//!< 今の項目を始めてからの秒数
			int m_phase = 0;					//!< 今の項目の段階
			float m_phaseTime = 0.0f;			//!< 今の段階を始めてからの秒数
			float m_recordedDistance = 0.0f;	//!< 項目ごとに覚える値（距離・速さ・秒数など。項目ごとに使い回す）
			// 体力の項目。段階を始めた時の体力と、段階ごとに戻った量（[0]止まる・歩く、[1]走る、[2]壁へ走り込む）。
			float m_healthMark = 0.0f;			//!< 体力の項目：段階を始めた時の体力（ほかの項目でも値を覚えるのに使い回す）
			float m_healthGains[3] = {};		//!< 体力の項目：段階ごとに戻った量
			float m_recordedSide = 0.0f;		//!< 構えた時の、視点の肩の側（右が正。ほかの項目でも値を覚えるのに使い回す）
			Engine::Vector3 m_startPosition = Engine::Vector3::Zero;	//!< 項目を始めた時のPlayerの位置
			std::uint64_t m_startStepCount = 0;	//!< 項目を始めた時の、Playerの足音を鳴らそうとした回数
			//! 音をモーションに合わせる項目。項目を始めた時の、見た目の足が床に着いた回数。
			std::uint32_t m_startFootContacts = 0;
			// 測り始めた時の、音を鳴らそうとした回数（[0]1つ目の音、[1]2つ目の音）と、鳴らした時刻（まだなら負）。
			// 弾倉は[0]外す音・[1]入れる音、倒れる音は[0]膝・[1]体。
			std::uint32_t m_soundMarks[2] = {};				//!< 測り始めた時の、音を鳴らそうとした回数
			float m_soundTimes[2] = { -1.0f, -1.0f };		//!< 音を鳴らした時刻（まだなら負）
			std::uint64_t m_startPlayRequests = 0;	//!< 項目を始めた時の、AudioManagerへの再生の要求の回数
			std::uint64_t m_startPlayed = 0;		//!< 項目を始めた時の、AudioManagerが実際に鳴らした回数
			//! 項目を始めた時の、Enemyの足音を鳴らそうとした回数（全員の合計）。
			//! @detail Playerの足音の再生の要求を数える項目で差し引く。
			std::uint64_t m_startEnemySteps = 0;
			// Enemyの足音の項目。前のフレームまでに見た鳴らした回数と、鳴らすたびに確かめた左右のずれの最大・音量の範囲。
			std::uint64_t m_enemyStepsSeen = 0;		//!< Enemyの足音の項目：前のフレームまでに見た鳴らした回数
			float m_enemyPanMaxError = 0.0f;		//!< Enemyの足音の項目：鳴らした左右のずれの最大
			float m_enemyPanMinAbs = 1.0f;			//!< Enemyの足音の項目：鳴らした左右の大きさの最小
			bool m_enemyVolumeOk = true;			//!< Enemyの足音の項目：音量がずっと0〜1の範囲か
			float m_minimumDistance = 0.0f;			//!< 項目ごとに覚える最小の値（距離など。項目ごとに使い回す）
			// 項目ごとのフレーム数と、1フレームの経過時間の最大（遅いフレームが結果に効いたかを見る）。
			int m_caseFrames = 0;					//!< 今の項目のフレーム数
			float m_caseMaxDeltaTime = 0.0f;		//!< 今の項目の、1フレームの経過時間の最大
			// 物音を調べる項目。項目を始めた時のEnemyの状態、調べている間に一番近づいた距離、調べ終えた時の記録。
			int m_investigateStartState = 0;		//!< 物音を調べる項目：項目を始めた時のEnemyの状態
			float m_investigateMinimum = 0.0f;		//!< 物音を調べる項目：調べている間に音の地点へ一番近づいた距離
			float m_investigateEndDistance = 0.0f;	//!< 物音を調べる項目：調べ終えた時の、音の地点までの距離
			float m_investigateTargetGap = 0.0f;	//!< 物音を調べる項目：行き先と音の地点のずれ
			bool m_investigateArrived = false;		//!< 物音を調べる項目：着いたか（阻まれていないか）
			int m_investigateRetargets = 0;			//!< 物音を調べる項目：行き先を変えた回数
			Engine::Vector3 m_noisePosition = Engine::Vector3::Zero;	//!< 項目で出した物音の位置
			bool m_toggleResult = false;			//!< 隠れ場所の出入りを頼んだ結果（ほかの項目でも真偽を覚えるのに使い回す）
			// 壁の端で構える項目。壁に沿って進む向き（東が+1、西が-1）と、構えを離して戻る間に体が進む向きから一番それた時の内積。
			float m_edgeDirection = 1.0f;			//!< 壁の端で構える項目：壁に沿って進む向き（東が+1、西が-1）
			float m_minimumFacingDot = 1.0f;		//!< 壁の端で構える項目：構えを離して戻る間に、体が進む向きから一番それた時の内積
			//! 構えている間に銃を向ける側（0なら壁の方＝北へまっすぐ、+1なら東寄り、-1なら西寄りへ45°）。
			float m_aimSide = 0.0f;
			bool m_isToggleInUpdateRequested = false;	//!< 次のUpdateで隠れ場所に出入りする（Eキーと同じ時）
			bool m_isEarlyFireBlocked = false;	//!< 発射の間隔の少し手前で、撃てなかったか
			bool m_sawChase = false;			//!< Enemyが戦闘態勢になったのを見たか
			// 麻酔銃の項目。カメラの向き、撃つ前の発射回数と時刻、眠りの記録。
			float m_viewYaw = 0.0f;					//!< 麻酔銃の項目：カメラのヨー
			float m_viewPitch = 0.0f;				//!< 麻酔銃の項目：カメラのピッチ
			std::uint32_t m_startShotCount = 0;		//!< 項目を始めた時の、麻酔銃の発射回数
			std::uint32_t m_requestShotCount = 0;	//!< 撃つ要求を出した時の、麻酔銃の発射回数
			float m_maximumAwareness = 0.0f;		//!< 項目ごとに覚える最大の値（視認係数など。項目ごとに使い回す）
			float m_shotTime = 0.0f;				//!< 麻酔銃の項目：撃つ要求を出して待っている間は負（ほかの項目でも値を覚えるのに使い回す）
			std::string m_note;						//!< 結果に添える説明（段階ごとに書き足す）
			float m_warmupTime = 0.0f;				//!< 起動してから、最初の項目を始めるまでに待った時間。
			// カメラの滑らかさの項目。回す前の視点の向き、動かした量、ここまでの確認が全部通っているか。
			float m_cameraStartYaw = 0.0f;			//!< カメラの滑らかさの項目：回す前の視点の向き
			//! 構えの腕の項目。直近のフレームの時刻と銃の向き（古い順）。
			std::vector<std::pair<float, Engine::Vector3>> m_weaponDirectionHistory;
			float m_cameraMoved = 0.0f;				//!< カメラの滑らかさの項目：Playerを動かした量
			bool m_isCameraSmoothOk = true;			//!< カメラの滑らかさの項目：ここまでの確認が全部通っているか
			// カバーで向きを変える滑らかさの項目。直前のフレームの値（寄せる側、または見た目の体のヨー）、1秒あたりの変化の最大、
			// 壁の外向きからのずれの最大、Fキーの切り替えなら着いている時刻での寄せる側、変化の向きが途中で逆にならなかったか。
			float m_turnPrevious = 0.0f;		//!< 直前のフレームの値（寄せる側、または見た目の体のヨー）
			float m_turnMaxSpeed = 0.0f;		//!< 1秒あたりの変化の最大
			float m_turnMaxDeviation = 0.0f;	//!< 壁の外向きからのずれの最大
			float m_turnEarlySide = 0.0f;		//!< Fキーの切り替えなら着いている時刻での、寄せる側
			bool m_hasTurnEarlySide = false;	//!< m_turnEarlySideを記録したか
			bool m_isTurnMonotonic = true;		//!< 変化の向きが途中で逆にならなかったか
			// モーションの進み方を実際の動きと比べる項目（構えて歩く・カバーで横歩きする）。測っているか、モーションの進んだ距離、
			// 1フレームごとの実際に動いた向きとモーションの進む向きのずれの最大（ラジアン）、直前のフレームの位置、ここまで全部合っているか。
			bool m_isMotionMeasuring = false;	//!< 測っているか
			float m_motionTravelled = 0.0f;		//!< モーションの進んだ距離
			float m_motionMaxAngle = 0.0f;		//!< 実際に動いた向きとモーションの進む向きのずれの最大（ラジアン）
			Engine::Vector3 m_motionPrevious = Engine::Vector3::Zero;	//!< 直前のフレームの位置
			bool m_isMotionOk = true;			//!< ここまで全部合っているか
			// 匍匐の操作の項目。段階ごとの確認が全部通っているか、伏せる・起きる途中の位置、途中で動いた距離の最大。
			bool m_isProneOk = true;			//!< 匍匐の操作の項目：段階ごとの確認が全部通っているか
			Engine::Vector3 m_pronePosition = Engine::Vector3::Zero;	//!< 匍匐の操作の項目：伏せる・起きる途中の位置
			float m_proneLockedMove = 0.0f;		//!< 匍匐の操作の項目：伏せる・起きる途中で動いた距離の最大
			bool m_sawReversedCrawl = false;	//!< 足から下がる項目で、這う動きが逆に再生されているのを見たか。
			// Enemyの状態の項目。通った状態、段階ごとの時刻、項目が変えるEnemyの調整値（項目の始めに元へ戻す）。
			bool m_enemySawCaution = false;		//!< Enemyの状態の項目：警戒を通ったか
			bool m_enemySawSearch = false;		//!< Enemyの状態の項目：捜索を通ったか
			bool m_enemySawDiscovered = false;	//!< Enemyの状態の項目：発見を通ったか
			bool m_enemyLevelsOk = true;		//!< Enemyの状態の項目：警戒態勢などの段階が、ここまで期待どおりか
			float m_enemyMarkTime = 0.0f;		//!< Enemyの状態の項目：段階が移った時刻
			float m_enemyDurations[4] = {};		//!< Enemyの状態の項目：段階ごとの秒数
			float m_enemyMinimumVisibility = 0.0f;	//!< Enemyの状態の項目：視認係数の最小
			// 声の項目。仲間が最後に覚えた「送った側が見た時刻」と、それが変わった（新しい声を聞いた）時の、区間の始めからの秒数。
			float m_sharedLastObserved = 0.0f;	//!< 声の項目：仲間が最後に覚えた「送った側が見た時刻」
			float m_sharedLastHeard = 0.0f;		//!< 声の項目：新しい声を聞いた時の、区間の始めからの秒数
			//! Enemyごとの、項目が変える調整値の最初に読んだ値（項目の始めに、この値へ戻す）。
			struct EnemyDefaults {
				float PatrolSpeed = 0.0f;	//!< 巡回の速さ
				float ChaseSpeed = 0.0f;	//!< 追う速さ
				float AlertRadius = 0.0f;	//!< 発見の叫びが届く半径
				float HoldDistance = 0.0f;	//!< 射程
			};
			//! 銃の項目の記録（項目の始めに初期値へ戻す）。
			struct GunRecord {
				std::uint32_t SeenShots = 0;	//!< 数えた発数
				float QualitySum = 0.0f;		//!< 「狙いの良さ」の合計
				float FirstShotTime = -1.0f;	//!< 最初の1発の時刻（まだなら負）
				float LastShotTime = -1.0f;		//!< 最後の1発の時刻（まだなら負）
				float MinDamage = 1.0e9f;		//!< 当たった時のダメージの最小
				float MaxDamage = 0.0f;			//!< 当たった時のダメージの最大
				// 外れて壁・床に当たった発の数と、そのうち面の向きがおかしい（長さが1でない・撃った側を向いていない）発の数。
				int SurfaceHits = 0;	//!< 外れて壁・床に当たった発の数
				int BadNormals = 0;		//!< そのうち面の向きがおかしい（長さが1でない・撃った側を向いていない）発の数
			};
			GunRecord m_gun;	//!< 銃の項目の記録
			//  銃の項目で、今の発数までの記録を進める。
			//! @param [in] gun 記録するEnemyの銃
			void TrackGunShots(const EnemyGun& gun);
			std::vector<EnemyDefaults> m_enemyDefaults;	//!< Enemyごとの、調整値の最初に読んだ値（[0]=EnemyA、[1]=EnemyB）
			//! 経路探索の項目。壁を回り込んだ時に、壁の真ん中の線から横へ離れた最大。
			float m_navMaxDetour = 0.0f;
			// 回り込みの項目。2体それぞれが壁の線（z 375）を越えた時のX、越えたか、前のフレームのZ、連携ありの結果。
			float m_flankCrossX[2] = {};		//!< 回り込みの項目：壁の線を越えた時のX
			bool m_flankCrossed[2] = {};		//!< 回り込みの項目：壁の線を越えたか
			float m_flankPreviousZ[2] = {};		//!< 回り込みの項目：前のフレームのZ
			bool m_flankSplit = false;			//!< 回り込みの項目：連携ありで、2体が両端に分かれたか
			float m_flankFirstX[2] = {};		//!< 回り込みの項目：連携ありの1回目に、壁の線を越えた時のX
			//! 回り込みの項目：次に、見ている仲間の代わりの居場所の叫びを叫ぶまでの秒数（0以下ならすぐ叫ぶ）。
			float m_allySightingTimer = 0.0f;
			//! 見失った後の受け持ちの項目の記録（配置で初期値へ戻す）。添字はTargets::Enemiesの物。
			struct LostRecord {
				bool HasPendingMark = false;		//!< 様子見の始め（見失った扱いになる時刻）の位置を覚えたか
				Engine::Vector3 PendingMark[2];		//!< 様子見の始めの位置
				float PendingMove[2] = {};			//!< 様子見の始めから受け持ちが決まるまでに動いた距離の最大
				float DecideTime = -1.0f;			//!< 2体の受け持ちが決まった時刻（まだなら負）
				int FirstInvestigator = -1;			//!< 最初に確かめる役になった添字（まだなら負）
				int Investigator = -1;				//!< 今の確かめる役の添字（まだなら負）
				int Nearest = -1;					//!< 受け持ちが決まった時に、最後に知った所へ近かった添字
				float DecideDistance[2] = {};		//!< 受け持ちが決まった時の、最後に知った所までの距離
				int MaxInvestigators = 0;			//!< 同時に確かめる役だった数の最大
				int InvestigatorChanges = 0;		//!< 確かめる役が替わった回数
				float WatchStartDistance = 0.0f;	//!< 見張り始めた時の、見張り役から最後に知った所までの距離
				float WatchMinDistance = 1.0e9f;	//!< 見張っている間の、見張り役から最後に知った所までの距離の最小
				int WatchFrames = 0;				//!< 見張っていたフレーム数
				int WatchNotAimingFrames = 0;		//!< そのうち構えていなかったフレーム数
				float InvestigatorMinDistance = 1.0e9f;	//!< 今の確かめる役から最後に知った所までの距離の最小
				float ArriveTime = -1.0f;			//!< 今の確かめる役が最後に知った所へ着いた時刻（まだなら負）
				std::vector<int> States[2];			//!< それぞれの状態の移り変わり（初めの状態から。State の番号）
				float EndTime[2] = { -1.0f, -1.0f };	//!< それぞれが戦闘扱いを解いた時刻（まだなら負）
				bool EndAfterCombat[2] = {};		//!< それぞれが戦闘扱いを解いた直後に、戦闘明けの扱いだったか
				float MarkTime = -1.0f;				//!< 項目ごとの時刻の印（眠らせた・声を叫んだ時刻。まだなら負）
				float MarkObservedTime = 0.0f;		//!< 項目ごとに覚える、知った時刻（古い見つからないの知らせに載せる）
				float HandoverTime = -1.0f;			//!< 確かめる役を引き継いだ時刻（まだなら負）
				bool StaleFallback = false;			//!< 古い知らせを叫んだ後に、どちらかが戦闘扱いを解いたか
			};
			LostRecord m_lostRecord;	//!< 見失った後の受け持ちの項目の記録
			// 役を行き来しない項目。2体それぞれの、役（追う・回り込む）が替わった回数と、前に見た役（まだなら負）。
			int m_steadyRoleChanges[2] = {};		//!< 役を行き来しない項目：役が替わった回数
			int m_steadyLastRole[2] = { -1, -1 };	//!< 役を行き来しない項目：前に見た役（まだなら負）
			// 出口を押さえる項目。押さえ始めた時刻（まだなら負）と、押さえている間の向きの内積の最小。
			float m_exitHoldStart = -1.0f;	//!< 出口を押さえる項目：押さえ始めた時刻（まだなら負）
			float m_exitMinFacing = 1.0f;	//!< 出口を押さえる項目：押さえている間の向きの内積の最小
			// 物陰の項目。段階の移り変わりの数、隠れている間に撃った数、隠れている間にPlayerから頭が見えたフレーム、
			// 隠れている間に弾倉を替えたか・身を出している間に替え始めたか、前のフレームの段階と撃った回数、回り込んだ時刻。
			int m_coverHides = 0;					//!< 物陰の項目：隠れた回数
			int m_coverExposes = 0;					//!< 物陰の項目：身を出した回数
			std::uint32_t m_coverHiddenShots = 0;	//!< 物陰の項目：隠れている間に撃った数
			int m_coverHeadSeenFrames = 0;			//!< 物陰の項目：隠れている間にPlayerから頭が見えたフレーム数
			int m_coverHiddenFrames = 0;			//!< 物陰の項目：隠れていたフレーム数
			bool m_coverReloadHidden = false;		//!< 物陰の項目：隠れている間に弾倉を替えたか
			int m_coverLastPhase = -1;				//!< 物陰の項目：前のフレームの段階
			std::uint32_t m_coverLastShots = 0;		//!< 物陰の項目：前のフレームまでに撃った回数
			float m_coverFlankTime = -1.0f;			//!< 物陰の項目：回り込んだ時刻（まだなら負）
			Engine::Vector3 m_coverOldPosition = Engine::Vector3::Zero;		//!< 物陰の項目：回り込まれる前の物陰の位置
			Engine::Vector3 m_coverFirstChoice = Engine::Vector3::Zero;		//!< 物陰の項目：最初に選んだ物陰の位置
			Engine::Vector3 m_coverLastChoice = Engine::Vector3::Zero;		//!< 物陰の項目：最後に選んだ物陰の位置
			int m_coverChoices = 0;					//!< 物陰の項目：物陰を選んだ回数
			// 手分けして探す項目。2体が同時に探す地点を宣言していた間の、地点どうしの距離の最小と、その時間・
			// それぞれが選んだ地点の数と、最後に選んだ地点。
			float m_splitMinDistance = 0.0f;		//!< 手分けして探す項目：地点どうしの距離の最小
			float m_splitTogetherSeconds = 0.0f;	//!< 手分けして探す項目：2体が同時に探す地点を宣言していた秒数
			//! そのうち、地点どうしが重なっていた（同じ所を探すと宣言していた）秒数。
			float m_splitOverlapSeconds = 0.0f;
			int m_splitPicks[2] = {};					//!< 手分けして探す項目：それぞれが選んだ地点の数
			Engine::Vector3 m_splitLastPoint[2] = {};	//!< 手分けして探す項目：それぞれが最後に選んだ地点
			bool m_navSawTarget = false;	//!< 箱を回り込む項目：戦闘態勢でPlayerが見えていたか
			bool m_navStaticOk = false;		//!< 行けない所の項目：経路が失敗を返したか
			std::uint32_t m_navStartPlanCount = 0;	//!< 項目を始めた時の、EnemyBが経路を引いた回数
			//! 歩き方（ステアリング）の項目の記録（項目の始めに初期値へ戻す）。
			struct SteerRecord {
				float StartTime = -1.0f;		//!< 歩き出した時刻（まだなら負）
				float EarlySpeed = 0.0f;		//!< 歩き出してから少しの間の速さの最大
				float PeakSpeed = 0.0f;			//!< 速さの最大
				float PreviousSpeed = 0.0f;		//!< 直前のフレームの速さ
				float LastSpeed = -1.0f;		//!< 着く直前のフレームの速さ
				float MaxAcceleration = 0.0f;	//!< 1秒あたりの速さの変わり方の最大
				float Overshoot = 0.0f;			//!< 着いたとみなす距離より行き先へ近づいた量の最大
				float MaxTurnRate = 0.0f;		//!< 進む向きの1秒あたりの変わり方の最大（度）
				int BlockedFrames = 0;			//!< 通れない所にいたフレームの数
				bool HasDirection = false;		//!< PreviousDirectionが使えるか
				bool HasPosition = false;		//!< PreviousPositionが使えるか
				Engine::Vector3 PreviousPosition = Engine::Vector3::Zero;	//!< 直前のフレームの位置
				Engine::Vector3 PreviousDirection = Engine::Vector3::Zero;	//!< 直前のフレームの進む向き
				float FinishTime = -1.0f;		//!< 2体とも向かい終えた時刻
			};
			SteerRecord m_steer;	//!< 歩き方の項目の記録
			//! 見回し・向き替えの項目の記録（項目の始めに初期値へ戻す）。
			//! @detail 添字の[0]は+Xの側（右）、[1]は-Xの側（左）。
			struct LookTurnRecord {
				float StartYaw = 0.0f;			//!< 見回しを始めた時の体の向き
				float BaseWeaponOffset = 0.0f;	//!< 見回しを始めた時の、体から見た銃口のヨー
				bool HasBaseWeapon = false;		//!< BaseWeaponOffsetを記録したか
				float BodyDrift = 0.0f;			//!< 見回しの間の、体の向きのずれの最大
				float MaxLook[2] = {};			//!< 各側へ頭を向けた角度の最大
				bool SideSeen[2] = {};			//!< 各側へ頭を向けた時に、同じ側の点が見えたか
				bool OppositeSeen = false;		//!< 頭を向けた時に、反対側の点が見えてしまったか
				float WeaponFollow[2] = {};		//!< 各側で、銃が頭と同じ側へ回った割合の最大
				float TargetYaw = 0.0f;			//!< 向き替えの行き先の向き
				float Sign = 1.0f;				//!< 向き替えで回る側
				float PreviousYaw = 0.0f;		//!< 直前のフレームの体の向き
				float Overshoot = 0.0f;			//!< 行き先を反対へ越えた量の最大
				float PeakSpeed = 0.0f;			//!< 回る速さの最大
				float EarlySpeed = 0.0f;		//!< 回り始めの速さの最大
				float HeadLead = 0.0f;			//!< 回り始めに頭が行き先の側へ先に向いた角度の最大
				float SettleError = -1.0f;		//!< 向き終えたかを見る時の、行き先とのずれ（まだ見ていなければ負）
			};
			LookTurnRecord m_lookTurn;	//!< 見回し・向き替えの項目の記録
			//! その場で向きを変える間の、足1つの1フレームぶんの記録。
			//! @detail 回り始めからの秒数・床からの高さ・向き（つま先の方。+Zを0、+Xの側へ正）・位置を、
			//! 旋回のモーションへ混ぜ終えた後のフレームごとに残す。
			struct FootSample {
				float Time = 0.0f;		//!< 回り始めからの秒数
				float Height = 0.0f;	//!< 床からの高さ
				float Yaw = 0.0f;		//!< 向き（つま先の方。+Zを0、+Xの側へ正）
				Engine::Vector3 Position = Engine::Vector3::Zero;	//!< 位置
			};
			//! その場で向きを変える間の足の記録（項目の始めに空にする）。添字の[0]は左足、[1]は右足。
			std::vector<FootSample> m_footSamples[2];
			float m_turnStartYaw = 0.0f;		//!< その場で回り始めた時の体の向き
			float m_turnElapsed = -1.0f;		//!< その場で回り始めてからの秒数（まだ回り始めていなければ負）
			int m_turnClipFrames = 0;			//!< 測ったフレームのうち、旋回のモーションを再生していたフレームの数
			int m_turnMeasuredFrames = 0;		//!< 測ったフレームの数
			int m_failedCount = 0;				//!< 不合格だった項目の数
		};
	} // namespace Component
} // namespace Game
