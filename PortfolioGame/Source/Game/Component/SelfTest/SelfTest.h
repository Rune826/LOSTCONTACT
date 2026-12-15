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

		// 実際のゲームの中で、鬼の視認係数と状態・主人公の速さ・戦闘態勢の鬼からの逃走・捕獲を決まった配置で測り、
		// 企画書の初版値どおりかを確かめる自己検証。起動引数に --selftest を付けたDebugビルドだけで動く。
		// 自己検証の間は消音（AudioManager）なので、足音は数えるだけで一度も鳴らさない。
		// 結果は実行フォルダの selftest_result.txt とコンソールへ出し、全項目が終わるとゲームを閉じる。
		// 主人公・鬼・ステージ進行・低い物陰は別GameObjectの非所有参照。Sceneはこれを最初に破棄する。
		class SelfTest final : public Engine::Component::Component {
		public:
			struct EnemyRefs {
				EnemyController* Controller = nullptr;
				EnemyVision* Vision = nullptr;
				Engine::Component::Transform* Body = nullptr;
				EnemyGun* Gun = nullptr;
				EnemyFootsteps* Footsteps = nullptr;
			};

			struct Targets {
				Engine::Component::Transform* Player = nullptr;
				PlayerController* PlayerControl = nullptr;
				PlayerFootsteps* Footsteps = nullptr;
				PlayerHiding* Hiding = nullptr;
				PlayerHealth* Health = nullptr;
				PlayerDamageScreen* DamageScreen = nullptr;
				PlayerTranquilizer* Tranquilizer = nullptr;
				CharacterFigure* PlayerFigure = nullptr;
				PlayerCover* Cover = nullptr;
				PlayerCamera* Camera = nullptr;
				std::vector<EnemyRefs> Enemies;	// [0]=鬼A（検証中は端へ退かす）、[1]=鬼B（検証に使う）
				StageFlow* Stage = nullptr;
				Engine::Component::Transform* LowCover = nullptr;	// 低い物陰。使わない間は床の下へ退かす
				Engine::Component::Transform* CornerBox = nullptr;	// 角を回り込む確認用の高い箱。使わない間は床の下へ退かす
				Engine::Component::Transform* BarrelA = nullptr;	// 小物の樽（ステージと同じ作り）。使わない間は床の下へ退かす
				Engine::Component::Transform* BarrelB = nullptr;	// 2本目の樽
				// 出口を押さえる確認用の小部屋の仮の壁（南・北・西の扉の南・西の扉の北の順）。使わない間は床の下へ退かす。
				std::vector<Engine::Component::Transform*> RoomWalls;
				// 物陰で撃ち合う確認用の低い箱（幅80・高さ60・厚さ40）。使わない間は床の下へ退かす。
				Engine::Component::Transform* CoverCrate = nullptr;
			};

			// 起動引数に --selftest が付いているか。
			static bool IsRequested() noexcept;

			explicit SelfTest(Targets targets) noexcept;

			void Init() override;
			// Eキーで隠れるのと同じ時（Updateの中、主人公のLateUpdateより前）に頼まれた操作をする。
			void Update(float deltaTime) override;
			void LateUpdate(float deltaTime) override;
			void Uninit() override;

		private:
			enum class CaseKind {
				Fill,			// 視認係数が0から100になるまでの秒数を測る（鬼は止めたまま。状態は変わらない）。
				NoFill,			// 一定時間、視認係数が上がらないことを確かめる。
				Speed,			// 主人公の移動の速さを測る。
				HealthRegenStill,	// 止まっている間、体力が決めた速さで戻ることを確かめる。
				HealthRegenMoving,	// 歩くと戻りが遅くなり、走るとほとんど戻らず、壁へ走り込んで進めない間も走っている扱いになることを確かめる。
				DamageScreen,	// 撃たれると画面が赤く光って撃たれた音を鳴らそうとし、縁の赤みが体力に合った広がりへ寄り、体力が戻ると消えることを確かめる。
				GunBurst,		// 戦闘態勢で見えている警備兵が、止まって構え、決めた間隔で連射と小休止を繰り返し、弾倉を撃ち切ると決めた秒数で替え、
								// 当たった数が「狙いの良さ」の合計と合い、ダメージが毎回同じでないことを確かめる。
				GunFarCrouch,	// 遠くでしゃがんでいる主人公には、当たりにくいことを確かめる。
				GunCoverAim,	// 低い物陰でしゃがむと狙えず、立つと頭だけ狙え、物陰が無ければ胴を狙えることを確かめる。
				GunAllyInLine,	// 仲間が射線にいる間は撃たず、どくと撃つことを確かめる。
				GunNoise,		// 銃声を聞いた巡回中の仲間が、調べに来る（捜索になる）ことを確かめる。
				HideSeenShot,	// 隠れる瞬間を見られると、隠れ場所の中でも撃たれて体力が減ることを確かめる。
				HealthRegenDelay,	// 撃たれると体力が減って撃たれた向きが残り、決めた秒数は戻らず、その後に戻り始め、無敵の間は減らないことを確かめる。
				FigureHeight,	// 見た目の人型の背丈（立ち・しゃがみ）と、歩き・走りでモーションの進む速さが実際の速さと合う（足が滑らない）ことを確かめる。
				AimWalkFeet,	// 構えたまま後ろ・前へ歩くと、その向きへ進むモーションを使い、進む距離と向きが実際と合う（足が滑らない）ことを確かめる。
				CoverEnter,		// 壁へ押し続けるとカバーに入り、肩を壁に付けて壁に沿った向きを向くことを確かめる。
				CoverEnterNearEdge,	// 壁の端の近くで押しても、体が全部壁の陰に入る所まで寄ってカバーに入ることを確かめる。
				CoverSlide,		// カバー中は壁に沿って動いて進む向きを向き（足音なし）、体が全部壁の陰に入る所で止まることを確かめる。
				CoverEdgeAim,	// 壁の端で構えると体を端の外へ出して撃て、離すと元の位置のカバーへ戻ることを確かめる。
				CoverMiddleAim,	// 壁の途中で構えるとカバーを抜けることを確かめる。
				CoverReenterFacing,	// 壁の途中で構えてカバーを抜け、離して壁へ押し続けると、構える前と同じ向きで入り直すことを確かめる。
				CoverTurn,		// カバー中に向きを変える時、壁の側を向かずに壁と反対側を回ることを確かめる。
				CoverTurnCamera,	// カバー中に向きを変えると、視点の寄せる側が、Fキーの切り替えよりゆっくり、折り返さずに反対へ移ることを確かめる。
				CoverTurnBody,	// カバーで止まった所から反対へ短く入力しても、見た目の体が壁の外を向いたままで、向きが飛ばないことを確かめる。
				CoverSneakBody,	// 高い壁のカバーで壁に沿って動く間も、見た目の体が壁の外を向いたまま横歩きし、モーションの進む距離と向きが実際と合うことを確かめる。
				CoverEdgeHidden,	// 壁の端でカバーしている間は壁の向こうの鬼に見つからず、体を出すと見つかることを確かめる。
				CoverLowExit,	// 低い物陰ではしゃがんでカバーし、構えると立ち上がり、離すとしゃがみに戻り、離れる方へ入力すると抜けることを確かめる。
				CoverCornerInner,	// 内側の角でさらに押すと、前の壁へ移って向きを変えることを確かめる。
				CoverCornerOuter,	// 箱の角でさらに押すと、角を回って側面へ移り、同じ入力を続けても抜けないことを確かめる。
				CoverNarrow,	// 体の幅と変わらない細い物にはカバーに入らず、同じ物を体より広くすると入ることを確かめる。
				CoverBarrels,	// 小物の樽1本にはカバーに入らず、2本を隙間なく並べると入ることを確かめる。
				ShoulderSwitch,	// 構えていない時も視点が横へ寄り、側を替えると反対へ移り、距離（見える広さ）は変わらないことを確かめる。
				ChaseEscape,	// 戦闘態勢の鬼に追われてから走ると、鬼との距離が開くことを確かめる。
				NoiseRange,		// 足音の物音が、決めた半径の内側には届き、外側には届かないことを確かめる。
				NoiseSilent,	// 物音が出ていないことを確かめる。
				CrouchStep,		// しゃがみ歩きは、物音を出さずに、歩きより小さい足音だけを鳴らすことを確かめる。
				StepCount,		// 足音を鳴らす回数（間隔）と、消音中は実際には鳴らないことを確かめる。
				EnemyStepSound,	// 歩く警備兵の足音が、聞こえる距離の内で足が床に着くたびに鳴り、カメラから見た左右へ振り分けられることを確かめる。
				Investigate,	// 物音を聞いた鬼が、音の地点へ捜索しに行き、見回して、警戒を経て巡回へ戻ることを確かめる。
				MuteCheck,		// 自己検証の間、音を一度も鳴らしていないことを確かめる。
				SoundAsset,		// 足音のWAVを読み込め、音声の出力先も作れていることを確かめる（鳴らさない）。
								// 主人公と警備兵の足音が、歩き・走りとも2本以上あり、続けて同じ音を選ばず、どの音も選ばれることも確かめる。
								// 主人公の麻酔銃が発射音を読めていることも確かめる（組み立ての後で渡すパスを、読み落とさないか）。
				BehaviorTreeSwitch,	// ビヘイビアツリーで、優先の高い枝の条件が成り立つとそちらへ移り、走っていた行動を中断して片付け、
									// 条件が崩れると元の枝へ戻り、木を最初からにすると走っている行動を中断することを確かめる（計算だけ）。
				NavRegions,			// 決めたマス目（壁に扉が1つ・部屋の中に柱）から、部屋を2つ・出入口を1つと見分け、柱のそばの隙間を
									// 出入口にしない事を確かめる（計算だけ。当たり判定は使わない）。
				CoverFight,			// 見えている主人公との間に低い箱を挟む所へ移り、しゃがんで隠れては立って撃ち、隠れている間は撃たず、
									// 主人公から頭が見えず、弾倉を隠れている間に替える事を確かめる（実際の警備兵）。
				CoverFlanked,		// 撃ち合っている物陰が、主人公に回り込まれて役に立たなくなると、そこに隠れ続けない事を確かめる。
				GunAllyBeyond,		// 主人公の向こう（外れた弾が飛ぶ先）に仲間がいる間は撃たず、どくと撃つ事を確かめる（挟み撃ちの誤射を防ぐ）。
				TacticsHoldExit,	// 出口が1つの小部屋の中の主人公を知った警備兵が、主人公より先に着ける扉の外に立ち、部屋の中を向いて
									// 構えて待ち続ける事を確かめる（見えない設定にして、立ち位置だけを見る）。
				TacticsSplitSearch,	// 同じ所で見失った2体が、追跡で探す地点を、同じ時に同じ所にしない（手分けする）事を確かめる。
				TacticsFlank,		// 壁の向こうの主人公を知った2体が、壁の両端に分かれて回り込み、連携を切ると同じ側から回る事を確かめる。
				TacticsFlankSteady,	// 同じ置き方で、壁を回った後も主人公が見えないままの時、2体が「追う」と「回り込む」を行き来しない
									// （先に追うと決めた方は追い続け、回り込んだ方は着いた後に回り込みへ戻らない）事を確かめる。
				TacticsChoice,		// 立ち位置の計算が、主人公より先に着ける出口を押さえ、先に決めた仲間の出口は譲り、
									// 仲間と違う向きから回り込み、同じ入力なら仲間の宣言の順に関わらず同じ答えを返す事を確かめる（計算だけ）。
				NavCoverPoints,		// 決めたマス目と高さ（箱・柱・端の空いた高い壁）から、箱の周りに低い物陰、壁の端に身を出す点のある
									// 高い物陰を作り、柱の脇には作らない事を確かめる（計算だけ）。
				CoverChoice,		// 物陰の選び方が、主人公との間に箱を挟む面を選び、同じ入力なら仲間の宣言の順に関わらず同じ答えで、
									// 先に決めた仲間の物陰と、仲間が射線に入る物陰を選ばない事を確かめる（計算だけ）。
				NavDistanceField,	// 1点からの長さ（ダイクストラ）が、引いた経路の長さと合い、打ち切り・床の外は届かない事を確かめる（計算だけ）。
				CalloutDelivery,	// 警備兵の声が、決めた遅れの後に、届く半径の内側にだけ届き、届いたフレームの間だけ読めることを確かめる（計算だけ）。
				LightCulling,	// 描画を軽くするために明かりを省く計算が、光の届く所を落とさないことを確かめる（計算だけ。描かない）。
				OverlayImages,	// 倒れた時の結果の表示（見出し・メニュー）の画像を、全部読めていることを確かめる。
				MaterialTextures,	// 物理ベースの材質（法線・ORM・発光の画像、.mtl の金属・粗さ）を、素材から読めていることを確かめる（描かない）。
				HideEnter,		// 隠れ場所の正面で隠れられることを確かめる。
				HideTooFar,		// 隠れ場所から遠いと隠れられないことを確かめる。
				HideFromCover,	// 隠れ場所にカバーしたまま隠れても、正面に立って隠れる（カバーの位置へ戻されない）ことを確かめる。
				HideExitSeen,	// 隠れ場所から出ると正面に姿が戻り、また鬼に見つかることを確かめる。
				HideSeenEntering,	// 隠れる瞬間を見ていた鬼には、すぐ見つかることを確かめる。
				HideEnterMoment,	// 見られたかは、前のフレームではなく隠れるその瞬間の視線で決まることを確かめる。
				HideNotCaught,	// 見られずに隠れていれば、追ってきた鬼がそばまで来ても見つからず、決着しないことを確かめる。
				GoalCorner,		// 目標地点の角の斜め外側では、体が触れるまでクリアにならないことを確かめる。
				Clear,			// 目標地点に触れた瞬間にクリアになり、止まって結果が出ることを確かめる。
				Down,			// 体力が尽きると倒れて決着し、操作が止まって伏せた姿勢になり、倒れるモーションで体が床まで下がり、
								// 画面が暗い赤へ沈み、決めた秒数だけ待ってから結果とリトライの案内が出ることを確かめる。
				TranqNoAim,		// 構えていないと麻酔銃を撃てないことを確かめる。
				TranqHit,		// 構えて撃つと正面の鬼に当たって眠り、弾が減り、発射音が出て、眠る間は見ないことを確かめる。
				TranqWake,		// 眠った鬼が決めた秒数で起き、撃たれた位置の方を向いて警戒になることを確かめる。
				TranqMiss,		// 外れた弾が当たった位置で着弾音を出すことを確かめる。
				TranqCooldown,	// 次の発射まで間隔があき、弾が0なら撃てないことを確かめる。
				TranqHidden,	// 隠れている間は構えられず、撃てないことを確かめる。
				WeaponModel,	// 構えると麻酔銃が手に出て前を向き、左手が添えられ、離すと消える。警備兵はライフルを両手で持つ
				WeaponAimPitch,	// 構えて視点を下・上へ向けると、上半身が曲がって銃口も下・上を向き、視点の向きに近いことを確かめる。
				AimFastTurn,	// 構えたまま歩いて視点を速く回しても、体がカメラの向きから遅れず、構え始めは今までどおりの速さで向き直ることを確かめる。
				AimSteadyArms,	// 構えたまま歩き出す・止まる・前後左右へ向きを変えても、銃の向きがかくっと変わらないことを確かめる。
				CameraAimPitchLimit,	// 構え中は視点の上下が上半身の曲がる範囲で止まり、銃口も視点を向き、離すとふだんの範囲まで動くことを確かめる。
				CameraAimFraming,	// 構えると視点が上がって画角が狭まり（ズーム）、離すと戻ることを確かめる。
			CameraPosture,	// 見る高さが、立ち→しゃがみ→匍匐の順に低くなり、しゃがんで構えるとしゃがんだ構えの高さになり、
							// しゃがんで歩いてもしゃがみの高さのまま、しゃがんで構えたまま歩くと、止まって構えた時より少し高くなることを確かめる。
				CameraSmoothing,	// 視点の回転と追従が、飛ばずに滑らかに追い付き、置き直しでは一瞬で合うことを確かめる。
				TranqAllyNotice,	// 眠っている鬼を見た鬼が、そのそばまで捜索しに行くことを確かめる（眠り1回に1度）。
				EnemyCautionReturn,	// 警戒（警戒態勢）の間に見失うと、捜索にならずに巡回へ戻ることを確かめる。
				EnemySearchApproach,	// 視認係数が捜索の値を超えると引き上げられ、見えた位置へ歩いて行き、着くまで下がらないことを確かめる。
				EnemyDiscoverReact,	// 警戒・捜索を経て発見になり、100になって立ち止まり、決めた秒数の後に戦闘態勢になることを確かめる。
				EnemyDiscoverSleep,	// 発見の反応中に眠らせると、戦闘態勢にならず、仲間へも伝わらないことを確かめる。
				EnemyAlertRadius,	// 自分の目で見て戦闘態勢になると、発見の叫びが決めた遅れの後に届き、半径内の仲間は戦闘態勢になり、
									// 半径の外の仲間はならないことを確かめる。
				EnemyAlertDeaf,		// 眠っている仲間・止めた仲間は、発見の叫びが届く所にいても戦闘態勢にならず、
									// 止めを解いても、居場所の叫びだけでは戦闘態勢にならないことを確かめる。
				EnemySharedSight,	// 見ている1体の居場所の叫びで、見えていない仲間も少し遅れて位置を知って100のままで、
									// 叫びが止むと、最後に聞いてから決めた秒数の後に下がり始めることを確かめる。
				MemoryUncertainty,	// 記憶の「たぶんこの辺り」の半径が、知ってからの時間で広がり、上限で止まることを確かめる（計算だけ）。
				EnemyCoolDown,		// 見失うと、戦闘態勢→追跡→捜索→警戒→巡回の順に、決めた秒数で戻ることを確かめる。
				EnemyRediscover,	// 追跡の間に見つけると、発見の反応を挟まずに100の戦闘態勢へ戻ることを確かめる。
				EnemyLookAround,	// 見回しの間は体の向きが変わらず、頭を向けた側の物が見え（反対側は見えず）、見た目の銃も同じ側へ回ることを確かめる。
				EnemyTurnSettle,	// 向きを変える時は緩やかに回り始め、頭が先に行き先を向き、速さの上限を超えず、行き過ぎずに行き先で止まることを確かめる。
				EnemyTurnFeet,		// その場で90°向きを変える間は足を踏み替えて回るモーションを再生し、床に着いている足の向きと位置が変わらない（滑らない）ことを確かめる。
				NavMeshBuilt,		// 経路探索のメッシュが作られ、区画の間の壁の両側が通れてつながり、壁の上は通れないことを確かめる（計算だけ）。
				NavPathDetour,		// 壁の向こうへの経路が壁を回り込み（直線より長い）、どの区間も通れない所を通らないことを確かめる（計算だけ）。
				EnemyPathNoise,		// 壁の向こうの物音へ、壁を回り込んで阻まれずに歩いて着くことを確かめる。
				EnemyPathUnreachable,	// 床の無い所への経路は失敗し、そこの物音を聞いた鬼は歩き出さずに、その場で次の行動（見回し）へ移ることを確かめる。
				EnemyPathAroundBox,	// 低い箱越しに主人公が見える戦闘態勢で、箱を押し続けずに回り込んで、体が触れる手前まで近づくことを確かめる（不具合G15）。
				EnemySeparation,	// 2体を同じ地点へ向かわせても、体が重ならない（間が一定以上あく）ことを確かめる（不具合G16）。
				EnemyArriveEase,	// 歩き出しは加速し、行き先の手前で減速して、行き先を行き過ぎずに止まることを確かめる。
				EnemyCornerRound,	// 壁を回り込む時に、進む向きが角で急に変わらず（丸く回り）、通れない所へ入らないことを確かめる。
				ProneControl,	// Ctrlの短押しでしゃがみ・立ち、長押しで伏せ、伏せる途中は動けず、匍匐中は構えられず足音が出ず、
								// 短押しでしゃがみへ起き、Shiftで走ると立ち上がってから走ることを確かめる。
			MotionBlocked,	// 壁に阻まれて進めない間も、入力があれば走る・這うモーションが続き、入力をやめると止まることを確かめる。
			WallStep,		// 壁に付いた所から、1フレームで進める一番長い距離だけ壁の中へ置いても、手前へ押し戻される（壁を抜けない）ことを確かめる。
			ProneWall,		// 匍匐で壁へ這い寄ると頭が壁の手前で止まり、壁際で伏せると見た目の体が壁から離れる向きへずれ、
							// 壁際で向きを変える（壁の方を向く・ほぼ反対を向く）と、頭や足が壁に入らないよう体が壁から離れながら回り切ることを確かめる。
			ProneBack,		// 匍匐中にSを押すと、向きを保ったまま足から下がり（這う動きは逆に再生）、A/Dを足すと下がりながら回り、
							// 足が壁の手前で止まることを確かめる。
			};

			struct Case {
				std::string Name;
				CaseKind Kind = CaseKind::Fill;
				std::function<void()> Setup;
				float Expected = 0.0f;	// Speedは速さ、NoiseRangeは半径。Fillは配置から計算する。
				float Tolerance = 0.0f;
			};

			void BuildCases();
			void StartCase();
			void UpdateCase(float deltaTime);
			void FinishCase(bool passed, const std::string& detail);
			void FinishAll();

			// 麻酔銃の項目で、構えてから撃とうとする。構えの切り替えが終わるまで待ち、撃つと段階を進める。
			// 撃てたらtrue（このフレームで直前の1発が確定している）。
			bool AimAndFire(float deltaTime);

			// 配置の補助。yawは+Zを0とした向き（ラジアン）。
			// 回り込みの項目の置き方（2体を壁の南に置き、北の主人公をすぐ知らせる）。useTacticsで連携を使うか決める。
			void PlaceFlankers(bool useTactics);
			// 物陰の項目の置き方（鬼Bと主人公の間に低い箱。鬼Bは物陰を使い、撃つ）。
			void PlaceCoverFight();
			void PlaceEnemy(std::size_t index, const Engine::Vector3& position, float yaw, bool halted);
			void ParkEnemies();
			// 全員の警備兵の足音を鳴らそうとした回数の合計。
			std::uint64_t CountEnemySteps() const noexcept;
			// 鬼の射程を、最初に読んだ値へ戻す（項目の始めは0＝撃たない。銃の項目が配置の中で呼ぶ）。
			void UseGun(std::size_t index);
			void PlacePlayer(const Engine::Vector3& position, bool crouching);
			void PlaceLowCover(const Engine::Vector3& position);
			void HideLowCover();
			// 出口が1つの小部屋を、仮の壁で組む（HideLowCoverで片付ける）。
			void PlaceExitRoom();
			void ResetAllVisibility();
			float GetEnemyDistance(std::size_t index) const noexcept;
			// 企画書「警備兵の視界（初版の値）」「走る・しゃがむ（初版の値）」から、視認係数が0から100になるまでの秒数を求める。
			float ExpectedFillSeconds(float distance) const noexcept;

			Targets m_targets;
			std::vector<Case> m_cases;
			std::vector<std::string> m_results;
			std::size_t m_caseIndex = 0;
			bool m_isCaseStarted = false;
			bool m_isFinished = false;
			float m_caseTime = 0.0f;
			int m_phase = 0;
			float m_phaseTime = 0.0f;
			float m_recordedDistance = 0.0f;
			// 体力の項目。段階を始めた時の体力と、段階ごとに戻った量（[0]止まる・歩く、[1]走る、[2]壁へ走り込む）。
			float m_healthMark = 0.0f;
			float m_healthGains[3] = {};
			float m_recordedSide = 0.0f;		// 構えた時の、視点の肩の側（右が正）
			Engine::Vector3 m_startPosition = Engine::Vector3::Zero;
			std::uint64_t m_startStepCount = 0;
			// 音をモーションに合わせる項目。項目を始めた時の、見た目の足が床に着いた回数。
			std::uint32_t m_startFootContacts = 0;
			// 測り始めた時の、音を鳴らそうとした回数（[0]1つ目の音、[1]2つ目の音）と、鳴らした時刻（まだなら負）。
			// 弾倉は[0]外す音・[1]入れる音、倒れる音は[0]膝・[1]体。
			std::uint32_t m_soundMarks[2] = {};
			float m_soundTimes[2] = { -1.0f, -1.0f };
			std::uint64_t m_startPlayRequests = 0;
			std::uint64_t m_startPlayed = 0;
			// 項目を始めた時の、警備兵の足音を鳴らそうとした回数（全員の合計）。主人公の足音の再生の要求を数える項目で差し引く。
			std::uint64_t m_startEnemySteps = 0;
			// 警備兵の足音の項目。前のフレームまでに見た鳴らした回数と、鳴らすたびに確かめた左右のずれの最大・音量の範囲。
			std::uint64_t m_enemyStepsSeen = 0;
			float m_enemyPanMaxError = 0.0f;
			float m_enemyPanMinAbs = 1.0f;
			bool m_enemyVolumeOk = true;
			float m_minimumDistance = 0.0f;
			// 項目ごとのフレーム数と、1フレームの経過時間の最大（遅いフレームが結果に効いたかを見る）。
			int m_caseFrames = 0;
			float m_caseMaxDeltaTime = 0.0f;
			// 物音を調べる項目。項目を始めた時の鬼の状態、調べている間に一番近づいた距離、調べ終えた時の記録。
			int m_investigateStartState = 0;
			float m_investigateMinimum = 0.0f;
			float m_investigateEndDistance = 0.0f;
			float m_investigateTargetGap = 0.0f;
			bool m_investigateArrived = false;
			int m_investigateRetargets = 0;
			Engine::Vector3 m_noisePosition = Engine::Vector3::Zero;
			bool m_toggleResult = false;
			// 壁の端で構える項目。壁に沿って進む向き（東が+1、西が-1）と、構えを離して戻る間に体が進む向きから一番それた時の内積。
			float m_edgeDirection = 1.0f;
			float m_minimumFacingDot = 1.0f;
			// 構えている間に銃を向ける側（0なら壁の方＝北へまっすぐ、+1なら東寄り、-1なら西寄りへ45°）。
			float m_aimSide = 0.0f;
			bool m_isToggleInUpdateRequested = false;	// 次のUpdateで隠れ場所に出入りする（Eキーと同じ時）
			bool m_isEarlyFireBlocked = false;	// 発射の間隔の少し手前で、撃てなかったか
			bool m_sawChase = false;
			// 麻酔銃の項目。カメラの向き、撃つ前の発射回数と時刻、眠りの記録。
			float m_viewYaw = 0.0f;
			float m_viewPitch = 0.0f;
			std::uint32_t m_startShotCount = 0;
			std::uint32_t m_requestShotCount = 0;
			float m_maximumAwareness = 0.0f;
			float m_shotTime = 0.0f;
			std::string m_note;
			// 起動してから、最初の項目を始めるまでに待った時間。
			float m_warmupTime = 0.0f;
			// カメラの滑らかさの項目。回す前の視点の向き、動かした量、ここまでの確認が全部通っているか。
			float m_cameraStartYaw = 0.0f;
			// 構えの腕の項目。直近のフレームの時刻と銃の向き（古い順）。
			std::vector<std::pair<float, Engine::Vector3>> m_weaponDirectionHistory;
			float m_cameraMoved = 0.0f;
			bool m_isCameraSmoothOk = true;
			// カバーで向きを変える滑らかさの項目。直前のフレームの値（寄せる側、または見た目の体のヨー）、1秒あたりの変化の最大、
			// 壁の外向きからのずれの最大、Fキーの切り替えなら着いている時刻での寄せる側、変化の向きが途中で逆にならなかったか。
			float m_turnPrevious = 0.0f;
			float m_turnMaxSpeed = 0.0f;
			float m_turnMaxDeviation = 0.0f;
			float m_turnEarlySide = 0.0f;
			bool m_hasTurnEarlySide = false;
			bool m_isTurnMonotonic = true;
			// モーションの進み方を実際の動きと比べる項目（構えて歩く・カバーで横歩きする）。測っているか、モーションの進んだ距離、
			// 1フレームごとの実際に動いた向きとモーションの進む向きのずれの最大（ラジアン）、直前のフレームの位置、ここまで全部合っているか。
			bool m_isMotionMeasuring = false;
			float m_motionTravelled = 0.0f;
			float m_motionMaxAngle = 0.0f;
			Engine::Vector3 m_motionPrevious = Engine::Vector3::Zero;
			bool m_isMotionOk = true;
			// 匍匐の操作の項目。段階ごとの確認が全部通っているか、伏せる・起きる途中の位置、途中で動いた距離の最大。
			bool m_isProneOk = true;
			Engine::Vector3 m_pronePosition = Engine::Vector3::Zero;
			float m_proneLockedMove = 0.0f;
			// 足から下がる項目で、這う動きが逆に再生されているのを見たか。
			bool m_sawReversedCrawl = false;
			// 鬼の状態の項目。通った状態、段階ごとの時刻、項目が変える鬼の調整値（項目の始めに元へ戻す）。
			bool m_enemySawCaution = false;
			bool m_enemySawSearch = false;
			bool m_enemySawDiscovered = false;
			bool m_enemyLevelsOk = true;
			float m_enemyMarkTime = 0.0f;
			float m_enemyDurations[4] = {};
			float m_enemyMinimumVisibility = 0.0f;
			// 声の項目。仲間が最後に覚えた「送った側が見た時刻」と、それが変わった（新しい声を聞いた）時の、区間の始めからの秒数。
			float m_sharedLastObserved = 0.0f;
			float m_sharedLastHeard = 0.0f;
			struct EnemyDefaults {
				float PatrolSpeed = 0.0f;
				float ChaseSpeed = 0.0f;
				float AlertRadius = 0.0f;
				float HoldDistance = 0.0f;
			};
			// 銃の項目の記録（項目の始めに初期値へ戻す）。数えた発数、「狙いの良さ」の合計、最初・最後の1発の時刻、当たった時のダメージの最小・最大。
			struct GunRecord {
				std::uint32_t SeenShots = 0;
				float QualitySum = 0.0f;
				float FirstShotTime = -1.0f;
				float LastShotTime = -1.0f;
				float MinDamage = 1.0e9f;
				float MaxDamage = 0.0f;
				// 外れて壁・床に当たった発の数と、そのうち面の向きがおかしい（長さが1でない・撃った側を向いていない）発の数。
				int SurfaceHits = 0;
				int BadNormals = 0;
			};
			GunRecord m_gun;
			// 銃の項目で、今の発数までの記録を進める。
			void TrackGunShots(const EnemyGun& gun);
			std::vector<EnemyDefaults> m_enemyDefaults;
			// 経路探索の項目。壁を回り込んだ時に、壁の真ん中の線から横へ離れた最大と、戦闘態勢で主人公が見えていたか。
			float m_navMaxDetour = 0.0f;
			// 回り込みの項目。2体それぞれが壁の線（z 375）を越えた時のX、越えたか、前のフレームのZ、連携ありの結果。
			float m_flankCrossX[2] = {};
			bool m_flankCrossed[2] = {};
			float m_flankPreviousZ[2] = {};
			bool m_flankSplit = false;
			float m_flankFirstX[2] = {};
			// 役を行き来しない項目。2体それぞれの、役（追う・回り込む）が替わった回数と、前に見た役（まだなら負）。
			int m_steadyRoleChanges[2] = {};
			int m_steadyLastRole[2] = { -1, -1 };
			// 出口を押さえる項目。押さえ始めた時刻（まだなら負）と、押さえている間の向きの内積の最小。
			float m_exitHoldStart = -1.0f;
			float m_exitMinFacing = 1.0f;
			// 物陰の項目。段階の移り変わりの数、隠れている間に撃った数、隠れている間に主人公から頭が見えたフレーム、
			// 隠れている間に弾倉を替えたか・身を出している間に替え始めたか、前のフレームの段階と撃った回数、回り込んだ時刻。
			int m_coverHides = 0;
			int m_coverExposes = 0;
			std::uint32_t m_coverHiddenShots = 0;
			int m_coverHeadSeenFrames = 0;
			int m_coverHiddenFrames = 0;
			bool m_coverReloadHidden = false;
			int m_coverLastPhase = -1;
			std::uint32_t m_coverLastShots = 0;
			float m_coverFlankTime = -1.0f;
			Engine::Vector3 m_coverOldPosition = Engine::Vector3::Zero;
			Engine::Vector3 m_coverFirstChoice = Engine::Vector3::Zero;
			Engine::Vector3 m_coverLastChoice = Engine::Vector3::Zero;
			int m_coverChoices = 0;
			// 手分けして探す項目。2体が同時に探す地点を宣言していた間の、地点どうしの距離の最小と、その時間・
			// それぞれが選んだ地点の数と、最後に選んだ地点。
			float m_splitMinDistance = 0.0f;
			float m_splitTogetherSeconds = 0.0f;
			// そのうち、地点どうしが重なっていた（同じ所を探すと宣言していた）秒数。
			float m_splitOverlapSeconds = 0.0f;
			int m_splitPicks[2] = {};
			Engine::Vector3 m_splitLastPoint[2] = {};
			bool m_navSawTarget = false;
			bool m_navStaticOk = false;
			std::uint32_t m_navStartPlanCount = 0;	// 項目を始めた時の、鬼Bが経路を引いた回数
			// 歩き方（ステアリング）の項目の記録（項目の始めに初期値へ戻す）。
			struct SteerRecord {
				float StartTime = -1.0f;		// 歩き出した時刻（まだなら負）
				float EarlySpeed = 0.0f;		// 歩き出してから少しの間の速さの最大
				float PeakSpeed = 0.0f;			// 速さの最大
				float PreviousSpeed = 0.0f;		// 直前のフレームの速さ
				float LastSpeed = -1.0f;		// 着く直前のフレームの速さ
				float MaxAcceleration = 0.0f;	// 1秒あたりの速さの変わり方の最大
				float Overshoot = 0.0f;			// 着いたとみなす距離より行き先へ近づいた量の最大
				float MaxTurnRate = 0.0f;		// 進む向きの1秒あたりの変わり方の最大（度）
				int BlockedFrames = 0;			// 通れない所にいたフレームの数
				bool HasDirection = false;
				bool HasPosition = false;
				Engine::Vector3 PreviousPosition = Engine::Vector3::Zero;
				Engine::Vector3 PreviousDirection = Engine::Vector3::Zero;
				float FinishTime = -1.0f;		// 2体とも向かい終えた時刻
			};
			SteerRecord m_steer;
			// 見回し・向き替えの項目の記録（項目の始めに初期値へ戻す）。添字の[0]は+Xの側（右）、[1]は-Xの側（左）。
			struct LookTurnRecord {
				float StartYaw = 0.0f;			// 見回しを始めた時の体の向き
				float BaseWeaponOffset = 0.0f;	// 見回しを始めた時の、体から見た銃口のヨー
				bool HasBaseWeapon = false;
				float BodyDrift = 0.0f;			// 見回しの間の、体の向きのずれの最大
				float MaxLook[2] = {};			// 各側へ頭を向けた角度の最大
				bool SideSeen[2] = {};			// 各側へ頭を向けた時に、同じ側の点が見えたか
				bool OppositeSeen = false;		// 頭を向けた時に、反対側の点が見えてしまったか
				float WeaponFollow[2] = {};		// 各側で、銃が頭と同じ側へ回った割合の最大
				float TargetYaw = 0.0f;			// 向き替えの行き先の向き
				float Sign = 1.0f;				// 向き替えで回る側
				float PreviousYaw = 0.0f;
				float Overshoot = 0.0f;			// 行き先を反対へ越えた量の最大
				float PeakSpeed = 0.0f;			// 回る速さの最大
				float EarlySpeed = 0.0f;		// 回り始めの速さの最大
				float HeadLead = 0.0f;			// 回り始めに頭が行き先の側へ先に向いた角度の最大
				float SettleError = -1.0f;		// 向き終えたかを見る時の、行き先とのずれ（まだ見ていなければ負）
			};
			LookTurnRecord m_lookTurn;
			// その場で向きを変える間の足の記録（項目の始めに空にする）。添字の[0]は左足、[1]は右足。
			// 回り始めからの秒数・床からの高さ・向き（つま先の方。+Zを0、+Xの側へ正）・位置を、旋回のモーションへ混ぜ終えた後のフレームごとに残す。
			struct FootSample {
				float Time = 0.0f;
				float Height = 0.0f;
				float Yaw = 0.0f;
				Engine::Vector3 Position = Engine::Vector3::Zero;
			};
			std::vector<FootSample> m_footSamples[2];
			float m_turnStartYaw = 0.0f;		// その場で回り始めた時の体の向き
			float m_turnElapsed = -1.0f;		// その場で回り始めてからの秒数（まだ回り始めていなければ負）
			int m_turnClipFrames = 0;			// 測ったフレームのうち、旋回のモーションを再生していたフレームの数
			int m_turnMeasuredFrames = 0;
			int m_failedCount = 0;
		};
	} // namespace Component
} // namespace Game
