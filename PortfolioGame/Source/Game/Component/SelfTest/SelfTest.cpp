//! @file SelfTest.cpp
//! @brief SelfTestコンポーネント（自己検証の項目）の実装

#include "SelfTest.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <fstream>
#include <limits>
#include <utility>

#include "../EnemyController/EnemyController.h"
#include "../EnemyFootsteps/EnemyFootsteps.h"
#include "../EnemyGun/EnemyGun.h"
#include "../EnemyVision/EnemyVision.h"
#include "../CharacterFigure/CharacterFigure.h"
#include "../PlayerCamera/PlayerCamera.h"
#include "../PlayerController/PlayerController.h"
#include "../PlayerCover/PlayerCover.h"
#include "../PlayerDamageScreen/PlayerDamageScreen.h"
#include "../PlayerFootsteps/PlayerFootsteps.h"
#include "../PlayerHealth/PlayerHealth.h"
#include "../PlayerHiding/PlayerHiding.h"
#include "../PlayerTranquilizer/PlayerTranquilizer.h"
#include "../../Manager/NavigationManager/NavigationManager.h"
#include "../../../Engine/Navigation/NavMeshBuilder/NavMeshBuilder.h"
#include "../../../Engine/Navigation/NavMeshCoverPoints/NavMeshCoverPoints.h"
#include "../../../Engine/Navigation/NavMeshRegions/NavMeshRegions.h"
#include "../EnemyController/EnemyCover/EnemyCover.h"
#include "../EnemyController/EnemyTactics/EnemyTactics.h"
#include "../../Manager/NoiseManager/NoiseManager.h"
#include "../../Manager/CalloutManager/CalloutManager.h"
#include "../StageFlow/StageFlow.h"
#include "../../Core/FrameTime.h"
#include "../StageResultOverlay/StageResultOverlay.h"
#include "../../../Engine/Application/Application.h"
#include "../../../Engine/Collision/CollisionTypes.h"
#include "../../../Engine/Component/Animator/Animator.h"
#include "../../../Engine/Component/Collider/LayerMask.h"
#include "../../../Engine/Component/SkinnedModelRenderer/SkinnedModelRenderer.h"
#include "../../../Engine/Resource/Animation/AnimationClipResource.h"
#include "../../../Engine/Component/LocalLight/LocalLight.h"
#include "../../../Engine/Renderer/Renderer.h"
#include "../../../Engine/Manager/ColliderManager/ColliderManager.h"
#include "../../../Engine/Component/Transform/Transform.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Manager/AudioManager/AudioManager.h"
#include "../../../Engine/Manager/AnimationManager/AnimationManager.h"
#include "../../../Engine/Manager/ModelManager/ModelManager.h"
#include "../../../Engine/Resource/Model/ModelResource.h"
#include "../../../Engine/Resource/Model/SkinnedModelResource/SkinnedModelResource.h"
#include "../../../Engine/Manager/InputManager/InputManager.h"
#include "../../../Engine/Resource/Sound/SoundResource.h"
#include "../../../Engine/Utility/Debug/Debug.h"
#include "../../../Engine/Utility/GameUI/GameUI.h"
#include "../../../Engine/Utility/LaunchOptions/LaunchOptions.h"
#include "../../Utility/DiagnosticRun/DiagnosticRun.h"
#include "../../Utility/SoundVariations/SoundVariations.h"
#include "../../../Engine/AI/BehaviorTree.h"

namespace Game {
	namespace Component {
		namespace {
			constexpr const wchar_t* SelfTestArgument = L"--selftest";	//!< 自己検証を頼む起動引数
			constexpr const char* ResultFileName = "selftest_result.txt";	//!< 結果を書き出すファイル（実行フォルダ）
			//! 読み込めるかを確かめる足音のWAV。
			constexpr const char* FootstepSoundPath = "Assets/Sounds/Footstep_Player_Run_1.wav";
			//! 何本かから選んで鳴らす足音の、番号を除いた名前（CharacterPrefabs.cpp と同じ名前）。
			//! @detail どれも2本以上あるはず。
			constexpr const char* FootstepVariationStems[] = {
				"Assets/Sounds/Footstep_Player_Walk", "Assets/Sounds/Footstep_Player_Run",
				"Assets/Sounds/Footstep_Enemy_Walk", "Assets/Sounds/Footstep_Enemy_Run",
			};
			constexpr int FootstepVariationPicks = 60;	//!< 足音を選ばせる回数。
			constexpr std::size_t EnemyA = 0;	//!< Targets::EnemiesでのEnemyAの添字（検証中は端へ退かす）
			constexpr std::size_t EnemyB = 1;	//!< Targets::EnemiesでのEnemyBの添字（検証に使う）

			// 企画書の初版値。検証側でも書いておき、実装の値がずれたら失敗として気づけるようにする。
			constexpr float SpecViewDistance = 600.0f;		//!< 企画書の初版値：視界の距離
			constexpr float SpecNearDistance = 150.0f;		//!< 企画書の初版値：近いとみなす距離
			constexpr float SpecNearFillSeconds = 0.9f;		//!< 企画書の初版値：近い距離で視認係数が0から100になる秒数
			constexpr float SpecFarFillSeconds = 3.6f;		//!< 企画書の初版値：視界の端で視認係数が0から100になる秒数
			constexpr float SpecCrouchMultiplier = 0.5f;	//!< 企画書の初版値：しゃがんだ時の視認係数の上がる倍率
			constexpr float SpecRunMultiplier = 1.5f;		//!< 企画書の初版値：走った時の視認係数の上がる倍率
			constexpr float SpecWalkSpeed = 90.0f;			//!< 企画書の初版値：歩く速さ（毎秒）
			constexpr float SpecRunSpeed = 240.0f;			//!< 企画書の初版値：走る速さ（毎秒）
			constexpr float SpecCrouchSpeed = 60.0f;		//!< 企画書の初版値：しゃがみ歩きの速さ（毎秒）
			// 企画書「匍匐（初版の値）」：毎秒30、視認係数の上がる倍率0.25倍、長押し0.3秒。
			constexpr float SpecProneSpeed = 30.0f;			//!< 企画書「匍匐（初版の値）」：匍匐の速さ（毎秒）
			constexpr float SpecProneMultiplier = 0.25f;	//!< 企画書「匍匐（初版の値）」：視認係数の上がる倍率
			constexpr float SpecProneHoldSeconds = 0.3f;	//!< 企画書「匍匐（初版の値）」：伏せる長押しの秒数
			// 匍匐の操作の項目で、短押しの長さと、押した・離した結果を見るまで待つ秒数。
			constexpr float ProneTapSeconds = 0.1f;		//!< 匍匐の操作の項目：短押しの長さ（秒）
			constexpr float ProneCrawlSeconds = 1.0f;	//!< 匍匐の操作の項目：匍匐で這わせる秒数
			constexpr float ProneTimeout = 4.0f;		//!< 匍匐の操作の項目：押した・離した結果を待つ上限（秒）
			constexpr float ProneLockedMoveTolerance = 0.5f;	//!< 伏せる・起きる途中に動いてよい距離（押し戻しのずれ）。
			// 匍匐と壁の項目。区画の間の壁（Z=225、X=75～225）の南で測る。壁までの距離は、伏せた体と同じ高さ（12）のレイで測る
			// （壁の面は高さで少し違う）。見た目の体と壁の間の隙間とずらせる量は、PlayerControllerと同じ。
			constexpr float ProneWallRayHeight = 12.0f;	//!< 匍匐と壁の項目：壁までの距離を測るレイの高さ（伏せた体と同じ）
			constexpr float ProneWallClearance = 3.0f;	//!< 匍匐と壁の項目：見た目の体と壁の間の隙間（PlayerControllerと同じ）
			constexpr float ProneWallMaxShift = 30.0f;	//!< 匍匐と壁の項目：見た目の体をずらせる量（PlayerControllerと同じ）
			//! 壁際で伏せる所の、壁までの距離（体の前の長さ約63より短く、ずらせば収まる）。
			constexpr float ProneWallLieDistance = 45.0f;
			constexpr float ProneWallCrawlSeconds = 3.0f;	//!< 匍匐と壁の項目：北の壁へ這い寄る秒数
			constexpr float ProneWallSettleSeconds = 0.6f;	//!< 匍匐と壁の項目：壁際で伏せてから落ち着くまで待つ秒数
			constexpr float ProneWallTurnSeconds = 1.5f;	//!< 匍匐と壁の項目：壁際で向きを変え終えるまで待つ秒数
			// 壁沿いでほぼ反対へ向きを変える段階。入力の北向きの成分（西へ1に対して）と、回り終えるまで待つ秒数（約170°、毎秒180°）。
			constexpr float ProneDetourForwardInput = 0.2f;	//!< ほぼ反対へ向きを変える段階：入力の北向きの成分（西へ1に対して）
			constexpr float ProneDetourSeconds = 2.5f;		//!< ほぼ反対へ向きを変える段階：回り終えるまで待つ秒数
			// 足から下がる項目。開けた所で北を向いて伏せ、Sだけで1秒、S＋Dで0.5秒下がる。その後、区画の間の壁（Z=225）の南で
			// 南を向いて伏せ、壁の方（足の側）へ下がり続ける。下がる速さの許容は、匍匐の速さの項目と同じ5%。
			const Engine::Vector3 ProneBackOpenStart(300.0f, 0.0f, 100.0f);	//!< 足から下がる項目：開けた所で伏せる位置
			const Engine::Vector3 ProneBackWallStart(150.0f, 0.0f, 120.0f);	//!< 足から下がる項目：壁の南で伏せる位置
			constexpr float ProneBackSeconds = 1.0f;			//!< 足から下がる項目：Sだけで下がる秒数
			constexpr float ProneBackTurnSeconds = 0.5f;		//!< 足から下がる項目：S＋Dで下がる秒数
			constexpr float ProneBackWallSeconds = 3.0f;		//!< 足から下がる項目：壁の方へ下がり続ける秒数
			constexpr float ProneBackSpeedTolerance = 0.05f;	//!< 足から下がる項目：下がる速さの許容（割合）
			//! S＋Dで0.5秒下がった時に、頭が左へ振れている角度の下限（向きを変える速さ180°/秒なら約90°）。
			constexpr float ProneBackMinTurnDegrees = 60.0f;
			constexpr float SpecWalkNoiseRadius = 100.0f;		//!< 企画書の初版値：歩きの足音の物音の半径
			constexpr float SpecRunNoiseRadius = 250.0f;		//!< 企画書の初版値：走りの足音の物音の半径
			constexpr float SpecHearingReactSeconds = 0.5f;		//!< 企画書の初版値：物音を聞いてから反応するまでの秒数

			// 実時間のフレームで測るため、2フレームぶんの誤差を許す。
			constexpr float FillTolerance = 0.04f;		//!< 視認係数が満ちる秒数の許す誤差（2フレームぶん）
			constexpr float NoFillSeconds = 3.0f;		//!< 視認係数が上がらないことを見る秒数
			constexpr float SpeedMeasureSeconds = 1.0f;	//!< 移動の速さを測る秒数
			// 体力の項目。始める時の体力、戻った量を測る秒数、速さが変わり終わるのを待つ秒数、戻る速さの許す誤差（割合と、足す量）。
			constexpr float HealthTestStart = 40.0f;		//!< 体力の項目：始める時の体力
			constexpr float HealthMeasureSeconds = 1.0f;	//!< 体力の項目：戻った量を測る秒数
			constexpr float HealthSettleSeconds = 0.3f;		//!< 体力の項目：速さが変わり終わるのを待つ秒数
			constexpr float HealthRateTolerance = 0.05f;	//!< 体力の項目：戻る速さの許す誤差（割合）
			constexpr float HealthGainSlack = 0.15f;		//!< 体力の項目：戻る速さの許す誤差（足す量）
			// 撃たれる項目で減らす量と、撃った相手の位置。戻り始めるまでの秒数（PlayerHealthのコードの初期値）と、その許す誤差。
			constexpr float HealthTestDamage = 30.0f;						//!< 撃たれる項目：減らす量
			const Engine::Vector3 HealthTestSource(300.0f, 0.0f, 400.0f);	//!< 撃たれる項目：撃った相手の位置
			constexpr float SpecHealthRegenDelay = 4.0f;	//!< 撃たれる項目：戻り始めるまでの秒数（PlayerHealthのコードの初期値）
			constexpr float HealthDelayTolerance = 0.05f;	//!< 撃たれる項目：戻り始めるまでの秒数の許す誤差
			constexpr float HealthDelayTimeout = 8.0f;		//!< 撃たれる項目：戻り始めるのを待つ上限（秒）
			// 画面の項目。与えるダメージ（体力の最大に対する割合）、縁の赤みが落ち着くのを待つ秒数、広がりの許す誤差。
			constexpr float ScreenTestDamageRatio = 0.7f;	//!< 画面の項目：与えるダメージ（体力の最大に対する割合）
			constexpr float ScreenSettleSeconds = 2.5f;		//!< 画面の項目：縁の赤みが落ち着くのを待つ秒数
			constexpr float ScreenAmountTolerance = 0.03f;	//!< 画面の項目：縁の赤みの広がりの許す誤差
			// 銃の項目の配置。撃つEnemyB、近い的（距離150）、遠い的（距離350。射程380の内側）、射線に立つ仲間、銃声を聞く仲間。
			const Engine::Vector3 GunShooterPosition(300.0f, 0.0f, 0.0f);	//!< 銃の項目：撃つEnemyBの位置
			const Engine::Vector3 GunTargetNear(300.0f, 0.0f, 150.0f);		//!< 銃の項目：近い的（Player）の位置
			const Engine::Vector3 GunTargetFar(300.0f, 0.0f, 350.0f);		//!< 銃の項目：遠い的（Player）の位置
			const Engine::Vector3 GunAllyBetween(300.0f, 0.0f, 75.0f);		//!< 銃の項目：射線に立つ仲間の位置
			//! 銃の項目：Playerのすぐ向こう（外れた弾が、床に当たる前に届く所）に立つ仲間の位置。
			const Engine::Vector3 GunAllyBeyond(300.0f, 0.0f, 220.0f);
			const Engine::Vector3 GunListenerPosition(500.0f, 0.0f, 250.0f);	//!< 銃の項目：銃声を聞く仲間の位置
			// 銃の項目の打ち切りの秒数、連射の時間・弾倉を替える秒数の許す誤差、当たった数と「狙いの良さ」の合計の許す差。
			constexpr float GunTimeout = 16.0f;			//!< 銃の項目の打ち切りの秒数
			constexpr float GunTimingTolerance = 0.15f;	//!< 連射の時間・弾倉を替える秒数の許す誤差
			constexpr float GunHitTolerance = 1.01f;	//!< 当たった数と「狙いの良さ」の合計の許す差
			// 遠くでしゃがんだ時に数える発数と、その時の「狙いの良さ」の平均の上限。
			constexpr std::uint32_t GunFarShots = 12;	//!< 遠くでしゃがんだ時に数える発数
			constexpr float GunFarMaxQuality = 0.4f;	//!< 遠くでしゃがんだ時の「狙いの良さ」の平均の上限
			// 仲間が射線にいる間に待つ秒数、どいてから撃つまでの上限、銃声を聞いてから捜索になるまでの上限。
			constexpr float GunAllyWatchSeconds = 2.0f;		//!< 仲間が射線にいる間に待つ秒数
			constexpr float GunAllyClearTimeout = 2.0f;		//!< 仲間がどいてから撃つまでの上限（秒）
			constexpr float GunNoiseReactTimeout = 1.5f;	//!< 銃声を聞いてから捜索になるまでの上限（秒）
			constexpr float HideSeenShotTimeout = 8.0f;	//!< 見られて隠れた後、撃たれて体力が減るまでの上限（秒）。
			// 倒れる項目。結果を出し始めるどれだけ手前で体と画面を見るか、その時の頭の高さの上限（倒れていれば床の近く）、画面の暗い赤の下限。
			constexpr float DownCheckMargin = 0.1f;		//!< 倒れる項目：結果を出し始めるどれだけ手前で体と画面を見るか（秒）
			constexpr float DownMaxHeadHeight = 45.0f;	//!< 倒れる項目：その時の頭の高さの上限
			constexpr float DownMinScreenFade = 0.5f;	//!< 倒れる項目：その時の画面の暗い赤の下限
			// 企画書「見た目（初版の値）」の背丈90と、「走る・しゃがむ（初版の値）」のしゃがんだ背丈55。
			constexpr float SpecFigureHeight = 90.0f;			//!< 企画書「見た目（初版の値）」の背丈
			constexpr float SpecCrouchFigureHeight = 55.0f;		//!< 企画書「走る・しゃがむ（初版の値）」のしゃがんだ背丈
			constexpr float FigureHeightTolerance = 2.0f;		//!< 立ちの背丈の許す誤差
			constexpr float CrouchFigureHeightTolerance = 4.0f;	//!< しゃがんだ背丈の許す誤差
			constexpr float FigureSettleSeconds = 0.4f;			//!< 姿勢・構えを変えてから落ち着くまで待つ秒数
			constexpr float FigureWalkSeconds = 1.0f;			//!< 歩き・走りの1段階の秒数
			// 歩き・走りで、動き出してから速さが落ち着くまで待つ秒数と、モーションの進む距離と実際に動いた距離の差の許容（割合）。
			constexpr float FigureMotionSettleSeconds = 0.3f;		//!< 動き出してから速さが落ち着くまで待つ秒数
			constexpr float FigureMotionMismatchTolerance = 0.08f;	//!< モーションの進む距離と実際に動いた距離の差の許容（割合）
			// 企画書「カバー（初版の値）」。検証用の部屋の、区画の間の壁（Z=225、X=75〜225）の南の面を使う。
			// 背中と壁の隙間は、胴の高さから北へ飛ばしたレイで壁の面を測って確かめる。
			const Engine::Vector3 CoverStartPosition(150.0f, 0.0f, 195.0f);	//!< カバーの項目：Playerが壁へ押し始める位置
			constexpr float SpecCoverPushSeconds = 0.2f;	//!< 企画書「カバー（初版の値）」：壁へ押し続けてカバーに入るまでの秒数（今は使っていない）
			constexpr float SpecCoverSideSpeed = 60.0f;		//!< 企画書「カバー（初版の値）」：カバー中に壁に沿って動く速さ
			constexpr float CoverEarlyCheckSeconds = 0.1f;		//!< まだカバーに入っていないはずの時刻（押し始めてからの秒数）
			constexpr float CoverEnteredCheckSeconds = 0.7f;	//!< もうカバーに入っているはずの時刻（押し始めてからの秒数）
			constexpr float CoverGapTolerance = 2.0f;			//!< 背中と壁の隙間の許す誤差
			constexpr float CoverSlideSettleSeconds = 0.15f;	//!< 壁に沿って動き出してから、速さを測り始めるまで待つ秒数
			constexpr float CoverSlideMeasureSeconds = 0.5f;	//!< 壁に沿って動く速さを測る秒数
			constexpr float CoverSlideTotalSeconds = 4.0f;		//!< 壁の端まで動かし続ける秒数
			// 壁の東の端（X=225、柱あり）。体（半径15）が全部隠れる所で止まるので、中心は端より半径ほど内側になる。
			constexpr float CoverEdgeMinX = 195.0f;	//!< 壁の東の端で止まった時の、Playerの中心のXの下限
			constexpr float CoverEdgeMaxX = 218.0f;	//!< 壁の東の端で止まった時の、Playerの中心のXの上限
			constexpr float CoverFigureEdgeInset = 1.0f;	//!< 見た目の体の端を確かめるレイを、端から少し内側で飛ばす量（PlayerCoverと同じ）。
			// 壁の東の端（X=225付近）の近くから押し始める位置と、東寄りの入力（壁へ向かう向きから約17度）。
			const Engine::Vector3 CoverNearEdgeStartPosition(218.0f, 0.0f, 195.0f);	//!< 壁の東の端の近くから押し始める位置
			constexpr float CoverNearEdgeLateralInput = 0.3f;	//!< 壁の東の端の近くで押す時の、東寄りの入力
			//! 企画書「カバー（初版の値）」：端で構えると体を端の外へ出す距離。
			//! @detail 出す距離32、0.15秒。
			constexpr float SpecCoverLeanDistance = 32.0f;
			// 角の回り込み。内側の角は部屋の南西の隅（南の外壁に入って西へ動く）、外側の角は高い箱（60×110×60）の南東の角。
			const Engine::Vector3 CornerInnerStartPosition(20.0f, 0.0f, -45.0f);	//!< 内側の角の項目：Playerを置く位置
			const Engine::Vector3 CornerBoxCenter(300.0f, 0.0f, 330.0f);			//!< 高い箱（と樽）を置く位置
			const Engine::Vector3 CornerOuterStartPosition(300.0f, 0.0f, 282.0f);	//!< 外側の角の項目：Playerを置く位置
			constexpr float CornerCheckSeconds = 4.0f;	//!< 角の項目：押し続けてから結果を見るまでの秒数
			// 細い物へのカバー。高い箱（60×110×60）を0.7倍に縮めて幅42（体は陰に入るが、カバーできる幅45には足りない）にし、南から押す。
			// 細いままで押し続ける秒数と、元の幅へ戻してから押し続ける秒数。
			constexpr float NarrowCoverScale = 0.7f;		//!< 細い物の項目：高い箱を縮める倍率
			constexpr float NarrowCoverPushSeconds = 1.0f;	//!< 細い物の項目：細いままで押し続ける秒数
			constexpr float WideCoverPushSeconds = 1.0f;	//!< 細い物の項目：元の幅へ戻してから押し続ける秒数
			//! 樽の項目：2本の樽を並べる間隔。
			//! @detail 1本目を高い箱と同じ所へ置いて南から押し、次に2本目を東隣へ隙間なく並べて、2本の真ん中へ押す。
			//! 並べる間隔は、ステージの下書きと同じ29（樽の幅30より少し詰めて、当たり判定を重ねる）。
			constexpr float BarrelPairSpacing = 29.0f;
			// 肩越しの寄せ方。置いてから落ち着くまで待つ秒数と、側を替えてから移り切るまで待つ秒数。
			// 視点が横へ寄っているとみなす、カメラの横のずれの下限。距離が変わっていないとみなす許容。
			// 落ち着くまでの秒数は、直前の項目がカバーで左へ寄せたままでも、右へ戻り切る長さにする（カバーを出た時の戻りは、ゆっくり移る）。
			constexpr float ShoulderSettleSeconds = 1.5f;		//!< 肩越しの項目：置いてから落ち着くまで待つ秒数
			constexpr float ShoulderSwitchWaitSeconds = 0.7f;	//!< 肩越しの項目：側を替えてから移り切るまで待つ秒数
			constexpr float ShoulderMinLateral = 5.0f;			//!< 視点が横へ寄っているとみなす、カメラの横のずれの下限
			constexpr float ShoulderDistanceTolerance = 1.0f;	//!< カメラの距離が変わっていないとみなす許容
			// 回った先の位置の許容（箱の東の面から体の半径＋隙間 = 345.5）。
			constexpr float CornerOuterExpectedX = 330.0f + 15.0f + 0.5f;	//!< 外側の角を回った先の、PlayerのXの期待値
			constexpr float CornerPositionTolerance = 1.5f;					//!< 外側の角を回った先の位置の許容
			constexpr float CoverLeanCheckSeconds = 0.4f;	//!< 壁の端で構える・離してから、結果を見るまで待つ秒数
			// 企画書「カバー（初版の値）」：カバー中は腰を落とす（見た目の背丈が立ちの90より低い）。
			// 立ちの背丈の許容（90 ± 2）より確かに低いことを見る（腰の深さ0.3で約85）。
			constexpr float CoverMaxFigureHeight = 87.0f;	//!< カバー中の見た目の背丈の上限
			constexpr float CoverMinFigureHeight = 55.0f;	//!< カバー中の見た目の背丈の下限
			constexpr float CoverTurnMaxWallFacing = 0.1f;	//!< 向きを変える間に、壁の方（北）を向いてよい上限（正面と北の内積）。
			constexpr float CoverTurnSeconds = 0.6f;		//!< カバー中に向きを変える項目：反対へ入力し続ける秒数
			// カバーで向きを変える滑らかさ。壁に沿って動かす秒数、止まってから視点・姿勢が落ち着くまで待つ秒数、
			// 向きを変えてから視点が寄り切るまで・体が落ち着くまで待つ秒数、反対へ短く入力する秒数。
			constexpr float CoverTurnMoveSeconds = 0.3f;		//!< 向きを変える滑らかさ：壁に沿って動かす秒数
			constexpr float CoverTurnSettleSeconds = 1.5f;		//!< 向きを変える滑らかさ：止まってから視点・姿勢が落ち着くまで待つ秒数
			constexpr float CoverTurnCameraWaitSeconds = 1.5f;	//!< 向きを変える滑らかさ：向きを変えてから視点が寄り切るまで待つ秒数
			constexpr float CoverTurnBodyWaitSeconds = 1.2f;	//!< 向きを変える滑らかさ：向きを変えてから体が落ち着くまで待つ秒数
			constexpr float CoverTurnTapSeconds = 0.1f;			//!< 向きを変える滑らかさ：反対へ短く入力する秒数
			//! 視点の寄せる側が、Fキーの切り替えなら着いている時刻でも、まだ届いていないはずの割合。
			//! @detail 視点の寄せる側は、Fキーの切り替えなら着いている時刻でも、まだこれより手前（移っている途中）。
			constexpr float CoverTurnEarlySideLimit = 0.9f;
			//! 視点の寄せる側が移る速さの上限（Fキーの切り替えの速さに対する割合）。
			//! @detail 一番速い時でも、Fキーの切り替えの速さ（右から左までを寄せる側を替える秒数で移る）のこの割合より遅い。
			constexpr float CoverTurnCameraSpeedRatio = 0.6f;
			// 見た目の体の向きが、壁の外向きからずれてよい上限（向きを変えている間と、落ち着いた後）。
			// 向きを変えている間は、短く歩くぶんだけ進む向きへ体が振れる（実測で約25°）。真横（90°）の半分までを上限にする。
			constexpr float CoverTurnMaxBodyDeviation = DirectX::XMConvertToRadians(45.0f);		//!< 向きを変えている間のずれの上限
			constexpr float CoverTurnSettledBodyDeviation = DirectX::XMConvertToRadians(5.0f);	//!< 落ち着いた後のずれの上限
			//! モーションの進む向きと、実際に動いた向きのずれの上限（構えて歩く・カバーで横歩きする）。
			//! @detail 構えて歩く向きは入力の向きへ約0.1秒で寄せるので、測り始め（動き出して0.3秒）にはほぼ合っている。
			constexpr float MotionDirectionTolerance = DirectX::XMConvertToRadians(15.0f);
			// カバーで横歩きする項目。入ってから止まって背中を付け切るまで待つ秒数と、西へ動く秒数。
			constexpr float CoverSneakSettleSeconds = 1.0f;	//!< カバーで横歩きする項目：入ってから背中を付け切るまで待つ秒数
			constexpr float CoverSneakMoveSeconds = 0.9f;	//!< カバーで横歩きする項目：西へ動く秒数
			//! 壁の向こう（北東）からPlayerの止まる所を向いて立つEnemyの位置。
			//! @detail 端で止まったPlayerへの視線は壁の端に掛かる。
			const Engine::Vector3 CoverWatcherPosition(250.0f, 0.0f, 330.0f);
			constexpr float CoverHiddenWatchSeconds = 1.0f;	//!< 壁の端で止まってから、見つからないことを見続ける秒数
			constexpr float CoverSpottedTimeout = 1.5f;		//!< 体を出してから見つかるまでの上限（秒）
			constexpr float ChaseStartTimeout = 3.0f;	//!< 逃走の項目：戦闘態勢になるまで待つ上限（秒）
			constexpr float EscapeRunSeconds = 2.0f;	//!< 逃走の項目：走る秒数
			constexpr float EscapeMinimumGain = 60.0f;	//!< 逃走の項目：Enemyとの距離が開くべき量の下限
			//! Enemyが「体が触れる手前まで近づいた」とみなす距離の余裕。
			//! @detail 戦闘態勢で止まる距離に、この余裕を足す。
			constexpr float CloseApproachMargin = 5.0f;
			constexpr float NoiseRangeMargin = 5.0f;	//!< 物音の半径は、内側・外側へこの距離だけずらした点で確かめる。
			constexpr float NoiseCheckDelay = 0.2f;		//!< 物音の項目：結果を見るまで待つ秒数
			constexpr float StepMeasureSeconds = 1.6f;	//!< 足音の項目：足音を数える秒数
			// Enemyの足音の項目。歩かせる秒数と、鳴らした左右と、カメラの実際の位置から求めた左右とのずれの許し
			// （カメラとEnemyのLateUpdateの順で、1フレームぶん向きがずれる分）。
			constexpr float EnemyStepMeasureSeconds = 4.0f;	//!< Enemyの足音の項目：歩かせる秒数
			constexpr float EnemyStepPanTolerance = 0.15f;	//!< Enemyの足音の項目：鳴らした左右の許すずれ
			constexpr float CollapseSoundTolerance = 0.05f;	//!< 倒れる音を鳴らした時刻の、許す誤差（秒。3フレームぶん）。
			constexpr float InvestigateTimeout = 30.0f;			//!< 捜索の項目の打ち切りの秒数
			constexpr float InvestigateArriveTolerance = 25.0f;	//!< 音の地点へ着いたとみなす距離
			// 隠れ場所の検証は、西の外壁の前で東を向く隠れ場所（中心(-45,300)）を使う。正面の立ち位置は(-5,300)。
			const Engine::Vector3 LockerFront(-5.0f, 0.0f, 300.0f);	//!< 隠れ場所の正面の立ち位置
			//! 隠れ場所の項目で、EnemyBを置く位置。
			//! @detail EnemyBは正面から東へ150離れた所で、西（隠れ場所の方）を向いて立つ。
			const Engine::Vector3 LockerWatcherPosition(145.0f, 0.0f, 300.0f);
			constexpr float SpecUseDistance = 60.0f;	//!< 企画書の初版値：隠れ場所を使える距離
			constexpr float HideCheckDelay = 0.05f;		//!< 隠れる操作をしてから、結果を見るまで待つ秒数
			constexpr float MomentWaitSeconds = 0.05f;	//!< 隠れる瞬間の項目で、背を向けたEnemyの視界が更新されるのを待つ秒数。
			constexpr float HideWaitBeforeExit = 0.5f;	//!< 隠れてから出るまで待つ秒数
			constexpr float SeenEnteringTimeout = 0.3f;	//!< 隠れる瞬間の項目などで、見つかるのを待つ上限（秒）
			constexpr float NotCaughtWatchSeconds = 6.0f;	//!< 見られずに隠れた後、見つからないことを見続ける秒数
			// 目標地点は中心(600,600)・一辺60。Player（半径15）を南から北へ歩かせ、Z=555で体が触れるはず。
			const Engine::Vector3 ClearStartPosition(600.0f, 0.0f, 500.0f);	//!< クリアの項目：Playerを置く位置
			constexpr float SpecGoalTouchZ = 600.0f - 30.0f - 15.0f;		//!< クリアの項目：体が目標地点に触れるはずのZ
			constexpr float GoalTouchTolerance = 2.5f;						//!< クリアの項目：触れたZの許す誤差
			constexpr float ClearTimeout = 3.0f;							//!< クリアの項目の打ち切りの秒数
			// 目標地点（中心 (600,600)、半幅30）の南東の角の斜め外側。体（半径15）は (44,-44) では触れず（角まで 19.8）、
			// (40,-40) では触れる（角まで 14.1）。
			const Engine::Vector3 GoalCornerApartPosition(644.0f, 0.0f, 556.0f);	//!< 目標地点の角の項目：触れない位置
			const Engine::Vector3 GoalCornerTouchPosition(640.0f, 0.0f, 560.0f);	//!< 目標地点の角の項目：触れる位置
			constexpr float GoalCornerWaitSeconds = 0.3f;	//!< 目標地点の角の項目：クリアになるかを見る秒数
			constexpr float CameraFollowTolerance = 0.01f;	//!< カメラの注視点とPlayerの位置の、水平なずれの許容。
			constexpr float ResultFadeWait = 0.6f;			//!< 倒れる項目：結果を出し始めてから、暗転し終わったかを見るまでに足す秒数
			//! クリアしてからクリア画面へ切り替え始めるまでの秒数を、前後どれだけ離して確かめるか。
			constexpr float ClearSceneCheckMargin = 0.1f;
			// 企画書「麻酔銃（初版の値）」。
			constexpr int SpecTranquilizerAmmo = 3;				//!< 企画書「麻酔銃（初版の値）」：弾の数
			constexpr float SpecSleepSeconds = 30.0f;			//!< 企画書「麻酔銃（初版の値）」：眠る秒数
			constexpr float SpecShotNoiseRadius = 150.0f;		//!< 企画書「麻酔銃（初版の値）」：発射音の物音の半径
			constexpr float SpecImpactNoiseRadius = 300.0f;		//!< 企画書「麻酔銃（初版の値）」：着弾音の物音の半径
			constexpr float SpecFireInterval = 1.0f;			//!< 企画書「麻酔銃（初版の値）」：発射の間隔（秒）
			constexpr float SpecWakeVisibility = 20.0f;			//!< 企画書「麻酔銃（初版の値）」：起きた時の視認係数
			//! 構えの肩越し視点で、注視点を右へずらす量。
			//! @detail 構えの肩越し視点は注視点を右へ19ずらすので、まっすぐ北を向いて撃つと弾はPlayerのX+19を通る。
			constexpr float AimShoulderOffset = 19.0f;
			//! 構え始めてから撃つまで待つ秒数。
			//! @detail 構えの切り替え（0.25秒）が終わるまで待ってから撃つ。
			constexpr float AimSettleSeconds = 0.4f;
			constexpr float ShotTimeout = 0.3f;			//!< 撃つ要求を出してから、撃てるまで待つ上限（秒）
			constexpr float SleepWatchSeconds = 2.0f;	//!< 眠ったEnemyが見ないことを見続ける秒数
			constexpr float SleepTolerance = 0.1f;		//!< 眠る秒数の許す誤差
			//! 起きてから、撃たれた方を向いたかを見る秒数。
			//! @detail 向きを変える時は加速・減速するので、180°の振り向きに約0.9秒かかる。
			constexpr float WakeTurnCheckSeconds = 1.2f;
			constexpr float WakeFacingTolerance = 0.18f;	//!< 撃たれた方を向いたとみなす向きのずれ（約10度）
			constexpr float FireBlockedCheckSeconds = 0.5f;	//!< 撃てないことを見る秒数
			constexpr float SecondFireDelay = 1.05f;		//!< 1発目から2発目の要求を出すまでの秒数
			//! 発射の間隔（1秒）の、この秒数だけ手前では撃てないことを確かめる（直後の SecondFireDelay では撃てる）。
			//! @detail 要求は次のフレームに処理されるので、余裕は、1フレームで進める時間の上限（0.05秒）より大きくする。
			//! 同じにしていた頃は、要求を出すフレームが1回引っ掛かっただけで、処理される時にちょうど間隔が明けて
			//! 「撃ててしまった」になった（銃の間隔は合っている）。
			constexpr float CooldownMargin = 0.15f;
			//! 隠れ場所の使える距離（60）の、この距離だけ内側では入れ、外側では入れないことを確かめる。
			constexpr float HideDistanceMargin = 5.0f;
			constexpr float EmptyFireDelay = 2.3f;			//!< 1発目から、弾が0の時の要求を出すまでの秒数
			constexpr float AllyNoticeTimeout = 0.5f;		//!< 眠っている仲間に気づくまで待つ上限（秒）
			constexpr float AllyInvestigateTimeout = 15.0f;	//!< 眠っている仲間のそばへ着くまで待つ上限（秒）
			constexpr float AllyArriveTolerance = 65.0f;	//!< 眠っている仲間のそばへ着いたとみなす距離
			constexpr float AllyRepeatWatchSeconds = 3.0f;	//!< 着いた後、向かい直さないことを見る秒数
			// 麻酔銃の検証の立ち位置。Player(300,150)から北を向き、北へ150の所（X+30）にEnemyを置く。
			const Engine::Vector3 ShooterPosition(300.0f, 0.0f, 150.0f);	//!< 麻酔銃の検証：Playerの位置
			const Engine::Vector3 TargetEnemyPosition(300.0f + AimShoulderOffset, 0.0f, 300.0f);	//!< 麻酔銃の検証：撃たれるEnemyの位置
			//! 床を撃つときの見下ろす角度（約34度）。
			//! @detail Playerの100ほど前の床に当たる。
			constexpr float FloorShotPitch = 0.6f;	// 約34度

			// 企画書「警備兵の状態と視認係数」「視認係数の上がり方と下がり方（初版の値）」「警備兵の連携」。
			// 戦闘態勢の後は、100で3秒 + 80まで毎秒5、50まで毎秒3、25まで毎秒2.5、0まで毎秒12.5で下がる。
			constexpr float SpecSearchThreshold = 25.0f;		//!< 捜索になる視認係数（これより下は警戒）
			constexpr float SpecSearchVisibility = 40.0f;		//!< 捜索になった時に引き上げる視認係数
			constexpr float SpecPursuitThreshold = 80.0f;		//!< 戦闘態勢から追跡へ移る視認係数
			constexpr float SpecCombatEndThreshold = 50.0f;		//!< 追跡から捜索へ移る視認係数
			constexpr float SpecDiscoverReactSeconds = 0.7f;	//!< 発見してから戦闘態勢になるまでの秒数
			constexpr float SpecCombatHoldSeconds = 3.0f;		//!< 見失ってから、100のまま下がり始めるまでの秒数
			constexpr float SpecCautionDecay = 12.5f;			//!< 警戒の間に、見えていないと1秒で下がる視認係数
			constexpr float SpecSearchDecay = 3.0f;				//!< 捜索の間に、見えていないと1秒で下がる視認係数
			constexpr float SpecCombatDecay = 5.0f;				//!< 戦闘態勢の間に、見えていないと1秒で下がる視認係数
			constexpr float SpecPursuitDecay = 3.0f;			//!< 追跡の間に、見えていないと1秒で下がる視認係数
			constexpr float SpecAfterCombatDecay = 2.5f;		//!< 戦闘態勢の後の捜索の間に、見えていないと1秒で下がる視認係数
			// Enemyの状態の項目の立ち位置。EnemyBは(300,150)で北を向き、Playerは北へ150の(300,300)。壁のない列で、約1.2秒で戦闘態勢になる。
			const Engine::Vector3 AlertWatcherPosition(300.0f, 0.0f, 150.0f);	//!< Enemyの状態の項目：EnemyBの位置
			const Engine::Vector3 AlertPlayerPosition(300.0f, 0.0f, 300.0f);	//!< Enemyの状態の項目：Playerの位置
			//! 見失わせる時にPlayerを退かす所（EnemyBの行き先・見て回る地点から離れていて、捕まらない）。
			const Engine::Vector3 AlertPlayerAwayPosition(100.0f, 0.0f, 100.0f);
			// 仲間（EnemyA）を置く所。伝える半径を200に縮めて、EnemyBから150（内側）と250（外側）で確かめる。
			constexpr float AlertTestRadius = 200.0f;	//!< 発見の叫びが届く半径（検証用に縮めた値）
			const Engine::Vector3 AlertAllyInsidePosition(450.0f, 0.0f, 150.0f);	//!< 叫びが届く半径の内側の仲間の位置
			const Engine::Vector3 AlertAllyOutsidePosition(550.0f, 0.0f, 150.0f);	//!< 叫びが届く半径の外側の仲間の位置
			constexpr float EnemyStateTimeout = 4.0f;	//!< Enemyの状態の項目で、状態が移るのを待つ上限（秒）
			constexpr float CautionCutVisibility = 10.0f;	//!< 警戒で、視認係数がここまで上がってから見失わせる。
			// 状態が移るまでの秒数の許容（実時間のフレームで測るので、長い区間ほど広めに取る）。
			constexpr float StateShortTolerance = 0.15f;	//!< 短い区間の、状態が移るまでの秒数の許容
			constexpr float StateLongTolerance = 0.4f;		//!< 長い区間の、状態が移るまでの秒数の許容
			constexpr float DiscoverReactTolerance = 0.06f;	//!< 発見の反応の秒数の許容
			// 位置の共有の項目。Playerを歩かせて見ている秒数、見えなくしてから下がり始めを見るまでの秒数、知っている位置のずれの許容。
			constexpr float SharedWatchSeconds = 4.0f;			//!< 位置の共有の項目：Playerを歩かせて見ている秒数
			constexpr float SharedLostExtraSeconds = 1.5f;		//!< 位置の共有の項目：見えなくしてから下がり始めを見るまでの秒数（足す分）
			constexpr float SharedPositionTolerance = 10.0f;	//!< 位置の共有の項目：知っている位置のずれの許容
			// 見回し・向き替えの項目でEnemyBを置く所（北・東・西の壁から離れ、斜め前の点への視線を遮る物が無い）と、Playerを退かす所。
			const Engine::Vector3 LookWatcherPosition(200.0f, 0.0f, 350.0f);	//!< 見回し・向き替えの項目：EnemyBを置く所
			const Engine::Vector3 LookPlayerAwayPosition(550.0f, 0.0f, 100.0f);	//!< 見回し・向き替えの項目：Playerを退かす所
			// 見回しの項目。物音を出す所（正面のすぐ前。着いたとみなす距離20の内側なので、歩かずに見回し始める）。
			constexpr float LookNoiseAhead = 10.0f;		//!< 見回しの項目：物音を出す所の、正面からの距離
			constexpr float LookNoiseRadius = 400.0f;	//!< 見回しの項目：出す物音の半径
			// 頭をこの角度以上向けた時に、体の正面から同じ側へLookPointAngle・距離LookPointDistance・胴の高さの点が見えるかを見る。
			// その点は、体の正面の扇形（左右45°）の外にあり、頭の向きの扇形の中にある。
			constexpr float LookCheckAngle = Engine::PI * 30.0f / 180.0f;	//!< 見えるかを見始める、頭を向けた角度
			constexpr float LookPointAngle = Engine::PI * 55.0f / 180.0f;	//!< 見えるかを見る点の、体の正面からの角度
			constexpr float LookPointDistance = 100.0f;						//!< 見えるかを見る点までの距離
			constexpr float LookPointHeight = 45.0f;						//!< 見えるかを見る点の高さ（胴）
			// 見回しの間に体の向きがずれてよい上限と、銃（上半身）が頭と同じ側へ回る割合の下限（背骨で4割を回すので、0.4前後になる）。
			constexpr float LookBodyDriftTolerance = Engine::PI * 0.5f / 180.0f;	//!< 見回しの間に体の向きがずれてよい上限
			constexpr float LookWeaponFollowRatio = 0.25f;	//!< 銃（上半身）が頭と同じ側へ回る割合の下限
			// 見回しが始まるまでと、始まってから終わるまでに待つ上限（見回し1回は約2.6秒）。
			constexpr float LookStartTimeout = 3.0f;		//!< 見回しが始まるまで待つ上限（秒）
			constexpr float LookWatchLimitSeconds = 4.0f;	//!< 見回しが始まってから終わるまで待つ上限（秒）
			// 向き替えの項目。起きた時に向く点（体の正面から+Xの側へ135°・距離200）。
			constexpr float TurnTargetAngle = Engine::PI * 135.0f / 180.0f;	//!< 向き替えの項目：起きた時に向く点の、体の正面からの角度
			constexpr float TurnTargetDistance = 200.0f;	//!< 向き替えの項目：起きた時に向く点までの距離
			constexpr float TurnWakeSleepSeconds = 0.05f;	//!< 向き替えの項目：すぐ起こすために眠らせる秒数
			// 行き先を反対へ越えてよい上限、速さの上限の許容、回り始め（この秒数まで）の速さの上限の割合、
			// 頭が先に向く角度の下限とそれを見る秒数、向き終えたかを見る秒数とずれの上限、頭が戻ったかを見る秒数とずれの上限。
			constexpr float TurnOvershootTolerance = Engine::PI * 0.5f / 180.0f;	//!< 行き先を反対へ越えてよい上限
			constexpr float TurnSpeedTolerance = 1.05f;		//!< 回る速さの上限の許容（倍率）
			constexpr float TurnEarlySeconds = 0.05f;		//!< 回り始めとみなす秒数
			constexpr float TurnEarlySpeedRatio = 0.6f;		//!< 回り始めの速さの上限（速さの上限に対する割合）
			constexpr float TurnHeadLeadAngle = Engine::PI * 15.0f / 180.0f;	//!< 頭が先に向く角度の下限
			constexpr float TurnHeadLeadSeconds = 0.3f;		//!< 頭が先に向いたかを見る秒数
			constexpr float TurnSettleCheckSeconds = 1.2f;	//!< 向き終えたかを見る秒数
			constexpr float TurnSettleTolerance = Engine::PI * 1.0f / 180.0f;	//!< 向き終えた時のずれの上限
			constexpr float TurnHeadReturnSeconds = 1.4f;	//!< 頭が戻ったかを見る秒数
			constexpr float TurnHeadReturnTolerance = Engine::PI * 3.0f / 180.0f;	//!< 頭が戻った時のずれの上限
			// 足を踏み替えて回る項目。起きた時に向く点（体の正面から+Xの側へ90°）。回り始めてからこの秒数（旋回のモーションへ混ぜる約0.1秒）の後から測る。
			constexpr float TurnFeetTargetAngle = Engine::PI * 0.5f;	//!< 足を踏み替えて回る項目：起きた時に向く点の角度
			constexpr float TurnFeetBlendSkipSeconds = 0.15f;	//!< 足を踏み替えて回る項目：回り始めてから測り始めるまでの秒数
			// 足が床に着いているとみなす、その足の一番低い高さからの差（ワールド単位。踏み出す足は約1上がる）と、
			// 着いてから測り始めるまでの秒数（モーションの足は、床の高さまで下りた後も、平らに着くまで少しひねる。その間は数えない）。
			constexpr float TurnFeetGroundTolerance = 0.05f;	//!< 足が床に着いているとみなす、その足の一番低い高さからの差
			constexpr float TurnFeetSettleSeconds = 0.05f;		//!< 足が着いてから測り始めるまでの秒数
			// 床に着いている間に、足の向き・位置が変わってよい上限（待機のまま体を回すと、向きは体と一緒に約90°変わる）。
			constexpr float TurnFeetYawTolerance = Engine::PI * 3.0f / 180.0f;	//!< 床に着いている間に、足の向きが変わってよい上限
			constexpr float TurnFeetSlideTolerance = 0.5f;	//!< 床に着いている間に、足の位置が変わってよい上限
			// 回り終えたとみなす、行き先までの角度の下限（90°から少し手前まで）と、回り終えるまで待つ上限。
			constexpr float TurnFeetMinTurned = Engine::PI * 85.0f / 180.0f;	//!< 回り終えたとみなす、回った角度の下限
			constexpr float TurnFeetTimeout = 3.0f;	//!< 回り終えるまで待つ上限（秒）
			constexpr int TurnFeetMinGroundFrames = 3;	//!< 床に着いている足を数えるのに要る、1つの足あたりのフレーム数の下限。
			constexpr const char* FootBoneNames[2] = { "mixamorig:LeftFoot", "mixamorig:RightFoot" };	//!< 足首の骨の名前（[0]左・[1]右）
			constexpr const char* ToeBoneNames[2] = { "mixamorig:LeftToeBase", "mixamorig:RightToeBase" };	//!< つま先の骨の名前（[0]左・[1]右）

			// 経路探索の項目。検証用の部屋の区画の間の壁（Z=225、X=75〜225）の南と北の点、壁の上の点。南北の点をまっすぐ結ぶと壁を通る。
			const Engine::Vector3 NavWallSouthPoint(150.0f, 0.0f, 150.0f);	//!< 経路探索の項目：壁の南の点
			const Engine::Vector3 NavWallNorthPoint(150.0f, 0.0f, 300.0f);	//!< 経路探索の項目：壁の北の点
			const Engine::Vector3 NavWallPoint(150.0f, 0.0f, 225.0f);		//!< 経路探索の項目：壁の上の点
			constexpr float NavDetourMinRatio = 1.1f;	//!< 経路が壁を回り込んだとみなす、直線の長さに対する割合の下限。
			//! Enemyが壁を回り込んだとみなす、壁の真ん中の線（X=150）から横へ離れた距離の下限（壁の端は真ん中から75）。
			constexpr float NavDetourMinOffset = 75.0f;
			// 床の無い所（部屋の東の外壁のさらに外。通れる所へ寄せてよい距離75より遠い）と、そこの物音を聞くEnemyの位置。
			const Engine::Vector3 NavOffFloorPoint(900.0f, 0.0f, 300.0f);	//!< 床の無い所
			// 回り込みの項目。壁（x 375〜525、z 375）の南の、西寄りに2体を置き、北の西寄りのPlayerを知らせる。
			// 何もしなければ2体とも近い西の端から回る。連携していれば、1体は東の端から回る。
			const Engine::Vector3 FlankEnemyAPosition(400.0f, 0.0f, 250.0f);	//!< 回り込みの項目：EnemyAの位置
			const Engine::Vector3 FlankEnemyBPosition(420.0f, 0.0f, 290.0f);	//!< 回り込みの項目：EnemyBの位置
			const Engine::Vector3 FlankPlayerPosition(430.0f, 0.0f, 480.0f);	//!< 回り込みの項目：Playerの位置
			constexpr float FlankWallZ = 375.0f;		//!< 回り込みの項目：壁の線のZ
			constexpr float FlankWallWest = 375.0f;		//!< 回り込みの項目：壁の西の端のX
			constexpr float FlankWallEast = 525.0f;		//!< 回り込みの項目：壁の東の端のX
			constexpr float FlankTimeout = 10.0f;		//!< 回り込みの項目：2体が壁の線を越えるまで待つ上限（秒）
			constexpr float FlankRepeatTolerance = 5.0f;	//!< 回り込みの項目：同じ置き方で2回回った時の、越えたXの許すずれ
			// 検証の側から叫ぶ声。番号はEnemyの番号（置いた順に1から）と重ならない物、届く半径は検証用の部屋の全体。
			constexpr std::uint32_t TestSpeakerId = 1000;	//!< 検証の側から叫ぶ声の番号
			constexpr float TestCalloutRadius = 2000.0f;	//!< 検証の側から叫ぶ声の届く半径
			//! 役を行き来しない項目で見る秒数。
			//! @detail 回り込みを選ぶのは、推定が6秒より新しい間。戦闘態勢は7秒で追跡へ移る。
			constexpr float FlankSteadySeconds = 6.5f;
			// 手分けして探す項目。2体を並べ、北の同じ所を知らせて見失わせる。探す地点が重なったとみなす距離と、見る時間。
			const Engine::Vector3 SplitEnemyAPosition(250.0f, 0.0f, 150.0f);	//!< 手分けして探す項目：EnemyAの位置
			const Engine::Vector3 SplitEnemyBPosition(350.0f, 0.0f, 150.0f);	//!< 手分けして探す項目：EnemyBの位置
			const Engine::Vector3 SplitKnownPosition(300.0f, 0.0f, 300.0f);	//!< 手分けして探す項目：知らせる所
			constexpr float SplitOverlapDistance = 80.0f;	//!< 手分けして探す項目：探す地点が重なったとみなす距離
			//! 同じ地点を宣言していてよい秒数。
			//! @detail 2体が同じフレームに選ぶと、相手の宣言はまだ聞こえていない（声の遅れ0.4秒）ので、同じ地点を選ぶ事がある。
			//! 声が届いたら、後の方が譲って選び直す。それより長く重なっていれば、譲れていない。
			constexpr float SplitYieldSeconds = 1.0f;
			constexpr float SplitTimeout = 26.0f;	//!< 手分けして探す項目：見る時間の上限（秒）
			// 見失った後の受け持ちの項目。2体を北の同じ所から違う距離（約158と約216。間に壁は無い）に置き、その所を知らせて見失わせる。
			const Engine::Vector3 LostEnemyAPosition(250.0f, 0.0f, 150.0f);	//!< 受け持ちの項目：EnemyAの位置（近い方）
			const Engine::Vector3 LostEnemyBPosition(420.0f, 0.0f, 120.0f);	//!< 受け持ちの項目：EnemyBの位置（遠い方）
			const Engine::Vector3 LostKnownPosition(300.0f, 0.0f, 300.0f);	//!< 受け持ちの項目：知らせる所
			//! 受け持ちの項目：様子見の始めから受け持ちが決まるまでに動いてよい距離。
			//! @detail 走る速さ120から加速度の上限240で止まり切るまでの30に、余裕を足す（走り続けると約0.6秒で70ほど動く）。
			constexpr float LostPendingMaxMove = 35.0f;
			//! 受け持ちの項目：最後に知った所へ着いたとみなす距離（EnemyControllerの20に、止まる時の余裕を足す）。
			constexpr float LostArriveDistance = 25.0f;
			constexpr float LostWatchSeconds = 4.0f;		//!< 受け持ちの項目：受け持ちが決まってから見張りを見続ける秒数
			//! 受け持ちの項目：見張り役が、見張り始めた時より最後に知った所へ近づいてよい距離（止まり切るまでの滑り）。
			constexpr float LostWatchApproachSlack = 15.0f;
			constexpr float LostAimSettleSeconds = 0.1f;	//!< 受け持ちの項目：見張り役になってから構えを見始めるまでの秒数
			constexpr float LostRolesTimeout = 15.0f;		//!< 受け持ちの項目：確かめる役が着くまで待つ上限（秒）
			//! 戦闘扱いを解く項目：確かめる役と見張り役が戦闘扱いを解いた時刻の差の、声の遅れに足す余裕（数フレームぶん）。
			constexpr float LostAllClearFrameSlack = 0.1f;
			constexpr float LostCoolDownTimeout = 45.0f;	//!< 戦闘扱いを解く項目：2体が巡回へ戻るまで待つ上限（秒）
			constexpr float LostHandoverSleepDelay = 0.5f;		//!< 引き継ぎの項目：受け持ちが決まってから確かめる役を眠らせるまでの秒数
			constexpr float LostHandoverSleepSeconds = 60.0f;	//!< 引き継ぎの項目：眠らせる秒数（項目の間は起きない）
			//! 引き継ぎの項目：眠らせてから引き継ぐまでの上限に、宣言を忘れる秒数と声の遅れへ足す余裕。
			constexpr float LostHandoverSlack = 0.3f;
			constexpr float LostHandoverArriveTimeout = 10.0f;	//!< 引き継ぎの項目：引き継いでから最後に知った所へ着くまで待つ上限（秒）
			constexpr float LostStaleSpottedDelay = 0.5f;	//!< 古い知らせの項目：受け持ちが決まってから、新しい居場所を叫ぶまでの秒数
			constexpr float LostStaleGapSeconds = 0.2f;		//!< 古い知らせの項目：居場所の叫びから、古い見つからないの知らせを叫ぶまでの秒数
			constexpr float LostStaleWatchSeconds = 1.0f;	//!< 古い知らせの項目：古い知らせが届いてから、戦闘扱いのままかを見る秒数
			// 出口を押さえる項目。小部屋（PlaceExitRoom）の扉の西にEnemy、部屋の中にPlayer。
			const Engine::Vector3 ExitGuardPosition(330.0f, 0.0f, 530.0f);	//!< 出口を押さえる項目：出口を押さえるEnemyの位置
			//! 出口を押さえる項目：部屋の中でPlayerのすぐ近くにいて、確かめる役になるEnemyの位置。
			//! @detail Playerより先に扉へは着けない（扉まで遠い）ので、出口を押さえる役にはならない。
			const Engine::Vector3 ExitNearPosition(610.0f, 0.0f, 540.0f);
			const Engine::Vector3 ExitPlayerPosition(560.0f, 0.0f, 520.0f);	//!< 出口を押さえる項目：Playerの位置
			constexpr float ExitDoorX = 440.0f;	//!< 小部屋の扉のX
			constexpr float ExitDoorZ = 530.0f;	//!< 小部屋の扉のZ
			constexpr float ExitHoldWatchSeconds = 2.0f;	//!< 押さえ始めてから、構えて待ち続けるかを見る秒数
			constexpr float ExitTimeout = 5.0f;		//!< 押さえ始めるまで待つ上限（秒）
			// 物陰の項目。EnemyBを南に置き、北のPlayerとの間に低い箱を置く。Playerを回り込ませる所。
			const Engine::Vector3 CoverGuardPosition(300.0f, 0.0f, 120.0f);	//!< 物陰の項目：EnemyBの位置
			const Engine::Vector3 CoverCratePosition(300.0f, 0.0f, 250.0f);	//!< 物陰の項目：低い箱の位置
			const Engine::Vector3 CoverPlayerPosition(300.0f, 0.0f, 450.0f);	//!< 物陰の項目：Playerの位置
			//! 物陰の項目で、Playerを回り込ませる所。
			//! @detail EnemyBの物陰（箱の南）との間に、箱も TestRoom の壁も入らない西。EnemyBは物陰で前を向いているので
			//! 自分では気づかない。西のEnemyAが見つけて居場所を叫び、その声でEnemyBが知る。
			const Engine::Vector3 CoverFlankPosition(150.0f, 0.0f, 200.0f);
			const Engine::Vector3 CoverSpotterPosition(100.0f, 0.0f, 120.0f);	//!< 物陰の項目：回り込んだPlayerを見つけるEnemyAの位置
			constexpr float CoverTimeout = 30.0f;	//!< 物陰の項目の打ち切りの秒数
			constexpr float CoverFlankWatchSeconds = 6.0f;	//!< 回り込んでから、隠れ続けないかを見る秒数
			// 1点からの長さの項目。経路より長く出てよい割合と、壁の北へ届かない打ち切りの長さ（直線150より短い）。
			constexpr float NavFieldMaxRatio = 1.15f;	//!< 1点からの長さの項目：経路より長く出てよい割合
			constexpr float NavFieldCutoff = 120.0f;	//!< 1点からの長さの項目：打ち切りの長さ
			const Engine::Vector3 NavOffFloorListener(550.0f, 0.0f, 300.0f);	//!< 床の無い所の物音を聞くEnemyの位置
			constexpr float NavNoiseRadius = 400.0f;	//!< 経路探索の項目で出す物音の半径
			// 物音へ着くまで・行けない所を諦めるまで・箱を回り込むまでに待つ上限。諦める時に動いてよい距離の上限。
			constexpr float NavPathTimeout = 15.0f;			//!< 物音へ着くまで待つ上限（秒）
			constexpr float NavUnreachableTimeout = 2.0f;	//!< 行けない所を諦めるまで待つ上限（秒）
			constexpr float NavUnreachableMaxMove = 5.0f;	//!< 諦める時に動いてよい距離の上限
			constexpr float NavBoxTimeout = 8.0f;			//!< 箱を回り込むまで待つ上限（秒）
			// 箱を回り込む項目。低い物陰（幅80・高さ60・奥行き10）を置く所と、その南のEnemy・北に立つPlayer。
			// 箱をまっすぐ押し続けると、Playerまで 15＋10＋35 = 60 より近づけない。
			const Engine::Vector3 NavBoxCoverPosition(300.0f, 0.0f, 300.0f);	//!< 箱を回り込む項目：低い物陰の位置
			const Engine::Vector3 NavBoxEnemyPosition(300.0f, 0.0f, 240.0f);	//!< 箱を回り込む項目：Enemyの位置
			const Engine::Vector3 NavBoxPlayerPosition(300.0f, 0.0f, 340.0f);	//!< 箱を回り込む項目：Playerの位置
			// 歩き方（ステアリング）の項目。2体の間隔の項目で並べて置く所と、2体が向かう物音、合格とする間の下限、2体とも向かい終えてから見続ける秒数。
			// Enemyは体が触れる距離（半径15の2倍＝30）より近づく一歩を止めるが、2体が同じフレームに動くので、1だけ見込む（これより近いと体が重なる）。
			const Engine::Vector3 SeparationEnemyAPosition(470.0f, 0.0f, 100.0f);	//!< 2体の間隔の項目：EnemyAの位置
			const Engine::Vector3 SeparationEnemyBPosition(530.0f, 0.0f, 100.0f);	//!< 2体の間隔の項目：EnemyBの位置
			const Engine::Vector3 SeparationNoisePosition(500.0f, 0.0f, 300.0f);	//!< 2体の間隔の項目：2体が向かう物音
			constexpr float SeparationMinGap = 29.0f;		//!< 2体の間隔の項目：合格とする間の下限
			constexpr float SeparationWatchSeconds = 1.0f;	//!< 2体の間隔の項目：2体とも向かい終えてから見続ける秒数
			// 加減速の項目。Enemyを置く所と物音（まっすぐ北へ260）、物音の手前で着いたとみなす距離（EnemyControllerと同じ20）。
			// 歩き出してからこの秒数の速さは、歩く速さのこの割合より遅い（いきなり最高の速さにならない）、最高は歩く速さのこの割合以上、
			// 着く直前はこの割合以下、行き先を越えてよい量、速さの変わり方が加速度の上限を超えてよい割合。
			const Engine::Vector3 EaseEnemyPosition(450.0f, 0.0f, 40.0f);	//!< 加減速の項目：Enemyの位置
			const Engine::Vector3 EaseNoisePosition(450.0f, 0.0f, 300.0f);	//!< 加減速の項目：物音の位置
			constexpr float EaseArriveDistance = 20.0f;		//!< 物音の手前で着いたとみなす距離
			constexpr float EaseEarlySeconds = 0.1f;		//!< 歩き出しとみなす秒数
			constexpr float EaseEarlyRatio = 0.6f;			//!< 歩き出しの速さの上限（歩く速さに対する割合）
			constexpr float EasePeakRatio = 0.95f;			//!< 速さの最高の下限（歩く速さに対する割合）
			constexpr float EaseLastRatio = 0.5f;			//!< 着く直前の速さの上限（歩く速さに対する割合）
			constexpr float EaseOvershootTolerance = 0.05f;	//!< 行き先を越えてよい量
			constexpr float EaseAccelerationTolerance = 1.05f;	//!< 速さの変わり方が加速度の上限を超えてよい割合
			// 角を丸く回る項目。進む向きが変わる速さの上限（度/秒。角でいきなり曲がると、1フレームで約90°変わり、毎秒数千度になる）と、
			// 進む向きを測る、1フレームに動いた距離の下限。
			constexpr float CornerMaxTurnRate = 400.0f;	//!< 進む向きが変わる速さの上限（度/秒）
			constexpr float CornerMinMove = 0.05f;		//!< 進む向きを測る、1フレームに動いた距離の下限
			//! Playerの退かし先（経路探索の項目で、Enemyの行き先や視界に入らない所）。
			const Engine::Vector3 NavPlayerAwayPosition(550.0f, 0.0f, 550.0f);

			constexpr float FaceForward = 0.0f;					//!< +Zを向くヨー
			constexpr float FaceBackward = Engine::PI;			//!< -Zを向くヨー
			constexpr float FaceRight = Engine::PI * 0.5f;		//!< +Xを向くヨー
			constexpr float FaceLeft = -Engine::PI * 0.5f;		//!< -Xを向くヨー

			//! 低い物陰を使わない間に退かしておく位置。
			const Engine::Vector3 HiddenCoverPosition(0.0f, -1000.0f, 0.0f);

			//----------------------------------------------------------------------------
			//! printfと同じ書式で、数を最大3つ埋めた文字列を作る。
			//! @param [in] format printfの書式
			//! @param [in] a      1つ目の数
			//! @param [in] b      2つ目の数
			//! @param [in] c      3つ目の数
			//! @return 埋めた文字列（255バイトまで）
			//----------------------------------------------------------------------------
			std::string Format(const char* format, double a, double b = 0.0, double c = 0.0)
			{
				char buffer[256];
				std::snprintf(buffer, sizeof(buffer), format, a, b, c);
				return buffer;
			}

			//! 計算だけの項目で使う、決まった形の床のマスの大きさ。
			constexpr float TwoRoomCell = 5.0f;

			//----------------------------------------------------------------------------
			//! 計算だけの項目で使う、決まった形の床を作る。
			//! @detail 300×200（マス5）で外周は通れない。x 150〜170に南北の壁があり、
			//! z 80〜120だけ扉が開いている（左右の部屋）。左の部屋の中には柱（20四方）が1本ある。
			//! @param [out] mesh    作った経路探索のメッシュ
			//! @param [out] regions 作った部屋と出入口の見分け
			//! @retval true  メッシュを作れた
			//! @retval false メッシュを作れなかった
			//----------------------------------------------------------------------------
			bool BuildTwoRoomGrid(Engine::Navigation::NavMesh& mesh, Engine::Navigation::NavMeshRegions& regions)
			{
				constexpr int Width = 60;
				constexpr int Depth = 40;
				std::vector<unsigned char> walkable(static_cast<std::size_t>(Width * Depth), 1);
				const auto block = [&](int minX, int maxX, int minZ, int maxZ) {
					for (int z = minZ; z < maxZ; ++z) {
						for (int x = minX; x < maxX; ++x) {
							walkable[static_cast<std::size_t>(z * Width + x)] = 0;
						}
					}
				};
				block(0, Width, 0, 1);
				block(0, Width, Depth - 1, Depth);
				block(0, 1, 0, Depth);
				block(Width - 1, Width, 0, Depth);
				block(30, 34, 0, 16);		// 壁（扉の南）
				block(30, 34, 24, Depth);	// 壁（扉の北）
				block(10, 14, 10, 14);		// 柱
				const bool built = Engine::Navigation::NavMeshBuilder::BuildFromGrid(
					walkable, Width, Depth, Engine::Vector2::Zero, TwoRoomCell, 0.0f, 30, mesh);
				regions.Build(mesh, Engine::Navigation::NavMeshRegionSettings{});
				return built;
			}

			//----------------------------------------------------------------------------
			//! 起動引数の `--selftest-only=` に続く文字列を読む。
			//! @return `--selftest-only=` に続く文字列（空白まで。UTF-8）。無ければ空
			//----------------------------------------------------------------------------
			std::string ReadOnlyFilter()
			{
				const std::optional<std::wstring> filter = Engine::LaunchOptions::GetValue(L"--selftest-only=");
				if (!filter || filter->empty()) {
					return {};
				}
				const int wideLength = static_cast<int>(filter->size());
				const int length = WideCharToMultiByte(CP_UTF8, 0, filter->c_str(), wideLength, nullptr, 0, nullptr, nullptr);
				std::string text(static_cast<std::size_t>(length), '\0');
				WideCharToMultiByte(CP_UTF8, 0, filter->c_str(), wideLength, text.data(), length, nullptr, nullptr);
				return text;
			}

			//! ビヘイビアツリーの項目で動かす、小さな持ち主。
			//! @detail 優先の高い行動（条件付き）と、低い行動（中断の片付け付き）を数える。
			struct TreeProbe {
				bool IsHighWanted = false;	//!< trueの間、優先の高い枝の条件が成り立つ
				int HighTicks = 0;			//!< 優先の高い行動を動かした回数
				int LowTicks = 0;			//!< 優先の低い行動を動かした回数
				int LowAborts = 0;			//!< 優先の低い行動を中断して片付けた回数
				//! 優先の高い枝の条件。
				//! @retval true  IsHighWantedがtrue
				//! @retval false IsHighWantedがfalse
				bool IsHigh() const { return IsHighWanted; }
				//! 優先の高い行動。動かした回数を数える。
				//! @return いつもRunning
				Engine::AI::NodeStatus ActHigh(float) { ++HighTicks; return Engine::AI::NodeStatus::Running; }
				//! 優先の低い行動。動かした回数を数える。
				//! @return いつもRunning
				Engine::AI::NodeStatus ActLow(float) { ++LowTicks; return Engine::AI::NodeStatus::Running; }
				//! 優先の低い行動の、中断の片付け。片付けた回数を数える。
				void AbortLow() { ++LowAborts; }
			};

			//----------------------------------------------------------------------------
			//! 2点の水平な距離（Yを無視した距離）を返す。
			//! @param [in] a 1つ目の点
			//! @param [in] b 2つ目の点
			//! @return 水平な距離
			//----------------------------------------------------------------------------
			float HorizontalDistance(const Engine::Vector3& a, const Engine::Vector3& b) noexcept
			{
				return Engine::Vector3(a.x - b.x, 0.0f, a.z - b.z).Length();
			}

			//----------------------------------------------------------------------------
			//! Transformの回転から、水平の向きを求める。
			//! @param [in] body 向きを求めるTransform
			//! @return 水平の向き（ラジアン。+Zを0、+Xの側へ正）
			//----------------------------------------------------------------------------
			float BodyYaw(const Engine::Component::Transform& body) noexcept
			{
				const Engine::Vector3 forward = Engine::Vector3::Transform(Engine::Vector3::UnitZ, body.GetRotation());
				return std::atan2(forward.x, forward.z);
			}

			//----------------------------------------------------------------------------
			//! 水平の向きから、長さ1の水平な向きのベクトルを求める。
			//! @param [in] yaw 水平の向き（ラジアン。+Zを0、+Xの側へ正）
			//! @return 長さ1の水平な向き（Yは0）
			//----------------------------------------------------------------------------
			Engine::Vector3 DirectionOfYaw(float yaw) noexcept
			{
				return Engine::Vector3(std::sin(yaw), 0.0f, std::cos(yaw));
			}
		}

		//----------------------------------------------------------------------------
		//! 起動引数に `--selftest` が付いているかを返す。
		//----------------------------------------------------------------------------
		bool SelfTest::IsRequested() noexcept
		{
			return Engine::LaunchOptions::Has(SelfTestArgument);
		}

		//----------------------------------------------------------------------------
		//! 検証に使うPlayer・Enemy・ステージ進行・物陰への参照を受け取って作る。
		//----------------------------------------------------------------------------
		SelfTest::SelfTest(Targets targets) noexcept
			: m_targets(std::move(targets))
		{
		}

		//----------------------------------------------------------------------------
		//! 項目を作り、検証の間だけの設定（Sceneを切り替えない・手の入力を読まない）をして、Enemyを止める。
		//! @detail 必要な参照が欠けていれば、自己検証を中止してこのコンポーネントを止める。
		//! 起動引数 `--selftest-only=` があれば、名前にその文字列を含む項目だけを残す。
		//----------------------------------------------------------------------------
		void SelfTest::Init()
		{
			if (!m_targets.Player || !m_targets.PlayerControl || !m_targets.Footsteps || !m_targets.Hiding || !m_targets.Health ||
				!m_targets.DamageScreen ||
				!m_targets.Tranquilizer || !m_targets.Camera || !m_targets.PlayerFigure || !m_targets.Cover ||
				m_targets.Enemies.size() < 2 ||
				!m_targets.Stage || !m_targets.LowCover || !m_targets.CornerBox || !m_targets.BarrelA || !m_targets.BarrelB) {
				Game::Utility::DiagnosticRun::Abort("自己検証に必要な主人公・鬼2体・StageFlow・低い物陰が揃っていません。");
				SetActive(false);
				return;
			}
			for (const EnemyRefs& enemy : m_targets.Enemies) {
				if (!enemy.Controller || !enemy.Vision || !enemy.Body || !enemy.Gun) {
					Game::Utility::DiagnosticRun::Abort("自己検証の鬼の参照が欠けています。");
					SetActive(false);
					return;
				}
			}
			BuildCases();
			// --selftest-only=文字列 が付いていれば、名前にその文字列を含む項目だけを残す（変えた所に関係する項目だけを走らせる時に使う）。
			const std::string only = ReadOnlyFilter();
			if (!only.empty()) {
				std::erase_if(m_cases, [&only](const Case& item) { return item.Name.find(only) == std::string::npos; });
				Engine::LogInfo("自己検証を、名前に「" + only + "」を含む " + std::to_string(m_cases.size()) + " 項目に絞ります。");
			}
			// 決着の後に、クリア画面などへSceneを切り替えさせない（検証の途中で、このSceneを壊さない）。
			if (Engine::GameObject* flowOwner = m_targets.Stage->GetOwner()) {
				if (StageResultOverlay* overlay = flowOwner->GetComponent<StageResultOverlay>()) {
					overlay->SetSceneChangeSuppressed(true);
				}
			}
			// 検証の間は、手で触ったキーボード・マウスの入力を読まない（Playerの操作は検証側の差し替え入力だけで決める）。
			Engine::Manager::InputManager::Instance().SetDeviceInputBlocked(true);
			// 開始直後からEnemyを止め、検証の配置を始めるまで勝手に動かないようにする。
			ParkEnemies();
			Engine::LogInfo("自己検証を開始します。");
		}

		//----------------------------------------------------------------------------
		//! 頼まれていれば、隠れ場所に出入りする。
		//! @detail Eキーで隠れるのと同じ時（Updateの中、PlayerのLateUpdateより前）に行う。
		//----------------------------------------------------------------------------
		void SelfTest::Update(float deltaTime)
		{
			(void)deltaTime;
			if (m_isToggleInUpdateRequested) {
				m_isToggleInUpdateRequested = false;
				m_toggleResult = m_targets.Hiding->RequestToggle();
			}
		}

		//----------------------------------------------------------------------------
		//! 今の項目を始める・進める。全項目が終わっていれば、結果を書き出して閉じる。
		//! @detail 起動直後は、フレームの長さが落ち着くまで待ってから始める。
		//! 項目を配置したフレームは測らず、次のフレームから経過時間を数える。
		//----------------------------------------------------------------------------
		void SelfTest::LateUpdate(float deltaTime)
		{
			if (m_isFinished || !IsActive() || !std::isfinite(deltaTime) || deltaTime <= 0.0f) {
				return;
			}
			if (m_caseIndex >= m_cases.size()) {
				FinishAll();
				return;
			}
			// 起動直後は、読み込みの後始末や、コマの出し方の切り替え（間に合わない時に出す間隔を延ばす）で、長いフレームが混ざる。
			// 1フレームの長さで結果がずれる項目（視認係数が100になるまでの秒数など）があるので、落ち着くまで待ってから始める。
			constexpr float WarmupSeconds = 1.5f;
			if (m_warmupTime < WarmupSeconds) {
				m_warmupTime += deltaTime;
				return;
			}
			// 配置したフレームは測らず、次のフレームからEnemyの視界と同じ経過時間を数える。
			if (!m_isCaseStarted) {
				StartCase();
				return;
			}
			m_caseTime += deltaTime;
			++m_caseFrames;
			m_caseMaxDeltaTime = (std::max)(m_caseMaxDeltaTime, deltaTime);
			UpdateCase(deltaTime);
		}

		//----------------------------------------------------------------------------
		//! Playerへの決まった入力と、手の入力を読まない設定を解き、参照と項目を手放す。
		//----------------------------------------------------------------------------
		void SelfTest::Uninit()
		{
			if (m_targets.PlayerControl) {
				m_targets.PlayerControl->ClearScriptedInput();
			}
			Engine::Manager::InputManager::Instance().SetDeviceInputBlocked(false);
			m_targets = Targets{};
			m_cases.clear();
		}

		//----------------------------------------------------------------------------
		//! 自己検証の項目を、走らせる順に全部作る。
		//! @detail 項目ごとに、名前・種類・配置（Setup）・期待する値・許す誤差を決める。
		//----------------------------------------------------------------------------
		void SelfTest::BuildCases()
		{
			// 音は鳴らさず、読み込みと出力先の準備だけを確かめる。
			m_cases.push_back({ "足音のWAVを読み込め、音声の出力先がある。足音は何本かあり、続けて同じ音を選ばない。麻酔銃の発射音も読めている（鳴らさない）", CaseKind::SoundAsset, nullptr });
			m_cases.push_back({ "ツリー：優先の高い枝へ移ると、走っていた行動を中断して片付け、条件が崩れると戻る", CaseKind::BehaviorTreeSwitch, nullptr });
			m_cases.push_back({ "連携：声は決めた遅れの後に、半径の内側にだけ届き、届いたフレームの間だけ読める", CaseKind::CalloutDelivery, nullptr });
			m_cases.push_back({ "連携：知ってからの時間で推定の半径が広がり、上限で止まる", CaseKind::MemoryUncertainty, nullptr });
			// 描画を軽くするための計算（明かりを省く判定）を、いろいろな角度の明かりで確かめる。配置は使わない。
			m_cases.push_back({ "描画：明かりを省く計算が、光の届く所を落とさない", CaseKind::LightCulling, nullptr });
			// 倒れた時の見出しとメニューは画像で描く。読めないと黙って描かれないので確かめる。
			m_cases.push_back({ "表示：倒れた時の見出しとメニューの画像を、全部読めている", CaseKind::OverlayImages, nullptr });
			// 法線・ORM・発光の画像は、色の画像の名前から探して読む。素材の名前や置き場所が変わると、黙って使われなくなるので確かめる。
			m_cases.push_back({ "描画：材質の法線・ORM・発光の画像と、金属・粗さを読めている", CaseKind::MaterialTextures, nullptr });
			// EnemyBを南、Playerを北に置き、間に壁のない列（X=300）で測る。
			m_cases.push_back({ "視認係数・立ち・距離150で0から100まで0.9秒", CaseKind::Fill, [this]() {
				PlaceEnemy(EnemyB, Engine::Vector3(300.0f, 0.0f, 0.0f), FaceForward, true);
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 150.0f), false);
			} });
			m_cases.push_back({ "視認係数・しゃがみ・距離150で1.8秒（0.5倍）", CaseKind::Fill, [this]() {
				PlaceEnemy(EnemyB, Engine::Vector3(300.0f, 0.0f, 0.0f), FaceForward, true);
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 150.0f), true);
			} });
			m_cases.push_back({ "視認係数・匍匐・距離150で3.6秒（0.25倍）", CaseKind::Fill, [this]() {
				PlaceEnemy(EnemyB, Engine::Vector3(300.0f, 0.0f, 0.0f), FaceForward, true);
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 150.0f), false);
				m_targets.PlayerControl->SetProne(true);
			} });
			m_cases.push_back({ "視認係数・立ち・距離590で約3.54秒（距離で補間）", CaseKind::Fill, [this]() {
				PlaceEnemy(EnemyB, Engine::Vector3(300.0f, 0.0f, 0.0f), FaceForward, true);
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 590.0f), false);
			} });
			// 走りは移動入力が要るので、北の外壁へ向かって走り込ませ、位置を止めたまま走らせる。
			m_cases.push_back({ "視認係数・走り・距離約150で約0.6秒（1.5倍）", CaseKind::Fill, [this]() {
				PlaceEnemy(EnemyB, Engine::Vector3(300.0f, 0.0f, 500.0f), FaceForward, true);
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 650.0f), false);
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, true, true);
			} });
			// Enemy(150,300)とPlayer(150,150)の間に、Z=225の壁（X=75～225）がある。
			m_cases.push_back({ "壁の陰では見つからない", CaseKind::NoFill, [this]() {
				PlaceEnemy(EnemyB, Engine::Vector3(150.0f, 0.0f, 300.0f), FaceBackward, true);
				PlacePlayer(Engine::Vector3(150.0f, 0.0f, 150.0f), false);
			} });
			// 高さ60の物陰をPlayerの30手前に置く。立った頭(80)へは視線が通り、しゃがんだ頭(50)・胴へは通らない。
			m_cases.push_back({ "低い物陰・立っていると見つかる", CaseKind::Fill, [this]() {
				PlaceEnemy(EnemyB, Engine::Vector3(300.0f, 0.0f, 0.0f), FaceForward, true);
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 150.0f), false);
				PlaceLowCover(Engine::Vector3(300.0f, 0.0f, 120.0f));
			} });
			m_cases.push_back({ "低い物陰・しゃがむと見つからない", CaseKind::NoFill, [this]() {
				PlaceEnemy(EnemyB, Engine::Vector3(300.0f, 0.0f, 0.0f), FaceForward, true);
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 150.0f), true);
				PlaceLowCover(Engine::Vector3(300.0f, 0.0f, 120.0f));
			} });
			m_cases.push_back({ "鬼の背後では見つからない", CaseKind::NoFill, [this]() {
				PlaceEnemy(EnemyB, Engine::Vector3(300.0f, 0.0f, 300.0f), FaceForward, true);
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 150.0f), false);
			} });
			// 速さは、Enemyを部屋の隅で壁へ向けて止め、PlayerをX=300の列で北へ1秒動かして測る。
			m_cases.push_back({ "歩く速さ90", CaseKind::Speed, [this]() {
				PlaceEnemy(EnemyB, Engine::Vector3(0.0f, 0.0f, 600.0f), FaceLeft, true);
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 100.0f), false);
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, false, true);
			}, SpecWalkSpeed, SpecWalkSpeed * 0.05f });
			m_cases.push_back({ "走る速さ240", CaseKind::Speed, [this]() {
				PlaceEnemy(EnemyB, Engine::Vector3(0.0f, 0.0f, 600.0f), FaceLeft, true);
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 100.0f), false);
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, true, true);
			}, SpecRunSpeed, SpecRunSpeed * 0.05f });
			// 匍匐は体の向き（頭の向き）へだけ進むので、北を向けて伏せさせる。
			m_cases.push_back({ "匍匐の速さ30", CaseKind::Speed, [this]() {
				PlaceEnemy(EnemyB, Engine::Vector3(0.0f, 0.0f, 600.0f), FaceLeft, true);
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 100.0f), false);
				m_targets.Player->SetRotation(Engine::Quaternion::Identity);
				m_targets.PlayerControl->SetProne(true);
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, false, true);
			}, SpecProneSpeed, SpecProneSpeed * 0.05f });
			// 体力。値は、PlayerHealthのコードの初期値（自己検証は調整値を読まない）から計算する。
			m_cases.push_back({ "体力：止まっている間は、決めた速さで戻る", CaseKind::HealthRegenStill, [this]() {
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 100.0f), false);
				m_targets.Health->SetHealth(HealthTestStart);
			} });
			m_cases.push_back({ "体力：歩くと戻りが遅くなり、走るとほとんど戻らない（壁へ走り込んで進めない間も同じ）", CaseKind::HealthRegenMoving, [this]() {
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 100.0f), false);
				m_targets.Health->SetHealth(HealthTestStart);
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, false, true);
			} });
			m_cases.push_back({ "体力：撃たれると減り、決めた秒数は戻らず、その後に戻り始める。無敵の間は減らない", CaseKind::HealthRegenDelay, [this]() {
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 100.0f), false);
			} });
			m_cases.push_back({ "画面：撃たれると赤く光って音を鳴らそうとし、縁の赤みが体力に合った広がりになり、体力が戻ると消える", CaseKind::DamageScreen, [this]() {
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 100.0f), false);
				m_targets.Health->SetInvulnerable(false);
			} });
			// Enemyの銃。EnemyBを南、Playerを北に置き、Playerの位置を伝えて戦闘態勢にする（射程は、配置の中で戻す）。
			// Playerは無敵のまま（当たった数は銃が数える。体力は減らないので、倒れて決着しない）。
			m_cases.push_back({ "銃：止まって構え、4発の連射と小休止を繰り返し、弾倉を撃ち切ると替える。当たる数は狙いの良さどおりで、ダメージは毎回違う", CaseKind::GunBurst, [this]() {
				PlacePlayer(GunTargetNear, false);
				m_targets.PlayerControl->SetScriptedInput(0.0f, 0.0f, false, true);
				PlaceEnemy(EnemyB, GunShooterPosition, FaceForward, false);
				UseGun(EnemyB);
				m_targets.Enemies[EnemyB].Controller->ReceiveAlert(GunTargetNear);
			} });
			m_cases.push_back({ "銃：遠くでしゃがんでいる主人公には、当たりにくい", CaseKind::GunFarCrouch, [this]() {
				PlacePlayer(GunTargetFar, true);
				m_targets.PlayerControl->SetScriptedInput(0.0f, 0.0f, false, true);
				PlaceEnemy(EnemyB, GunShooterPosition, FaceForward, false);
				UseGun(EnemyB);
				m_targets.Enemies[EnemyB].Controller->ReceiveAlert(GunTargetFar);
			} });
			// 視認係数の「低い物陰」の項目と同じ配置（高さ60の物陰を、Playerの30手前に置く）。Enemyは止めたまま、狙える点だけを調べる。
			m_cases.push_back({ "銃：低い物陰でしゃがむと狙えず、立つと頭だけ狙え、物陰が無ければ胴を狙える", CaseKind::GunCoverAim, [this]() {
				PlaceEnemy(EnemyB, GunShooterPosition, FaceForward, true);
				PlacePlayer(GunTargetNear, true);
				PlaceLowCover(GunTargetNear - Engine::Vector3(0.0f, 0.0f, 30.0f));
			} });
			// EnemyAを、EnemyBとPlayerの間に立たせる（止めたまま。体の当たり判定だけがある）。
			m_cases.push_back({ "銃：仲間が射線にいる間は撃たず、どくと撃つ", CaseKind::GunAllyInLine, [this]() {
				PlacePlayer(GunTargetNear, false);
				m_targets.PlayerControl->SetScriptedInput(0.0f, 0.0f, false, true);
				PlaceEnemy(EnemyB, GunShooterPosition, FaceForward, false);
				PlaceEnemy(EnemyA, GunAllyBetween, FaceForward, true);
				UseGun(EnemyB);
				m_targets.Enemies[EnemyB].Controller->ReceiveAlert(GunTargetNear);
			} });
			// EnemyAを、Playerの向こうに立たせる（止めたまま。挟み撃ちで、外れた弾が仲間へ飛ぶ形）。
			m_cases.push_back({ "銃：主人公の向こうに仲間がいる間は撃たず、どくと撃つ", CaseKind::GunAllyBeyond, [this]() {
				PlacePlayer(GunTargetNear, false);
				m_targets.PlayerControl->SetScriptedInput(0.0f, 0.0f, false, true);
				PlaceEnemy(EnemyB, GunShooterPosition, FaceForward, false);
				PlaceEnemy(EnemyA, GunAllyBeyond, FaceBackward, true);
				UseGun(EnemyB);
				m_targets.Enemies[EnemyB].Controller->ReceiveAlert(GunTargetNear);
			} });
			// EnemyAは、離れた所で巡回の状態のまま動かす（Playerは見えない扱い）。EnemyBの銃声を聞くかを見る。
			m_cases.push_back({ "銃：銃声を聞いた巡回中の仲間が、調べに来る", CaseKind::GunNoise, [this]() {
				PlacePlayer(GunTargetNear, false);
				m_targets.PlayerControl->SetScriptedInput(0.0f, 0.0f, false, true);
				PlaceEnemy(EnemyB, GunShooterPosition, FaceForward, false);
				PlaceEnemy(EnemyA, GunListenerPosition, FaceRight, false);
				m_targets.Enemies[EnemyA].Vision->SetTarget(nullptr);
				UseGun(EnemyB);
				m_targets.Enemies[EnemyB].Controller->ReceiveAlert(GunTargetNear);
			} });
			m_cases.push_back({ "Ctrl短押しでしゃがみ・立ち、長押し0.3秒で伏せ、伏せる途中は動けず、匍匐は構えられず無音、短押しでしゃがみへ起き、Shiftで立ち上がって走る",
				CaseKind::ProneControl, [this]() {
				PlaceEnemy(EnemyB, Engine::Vector3(0.0f, 0.0f, 600.0f), FaceLeft, true);
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 100.0f), false);
				m_targets.Player->SetRotation(Engine::Quaternion::Identity);
				m_isProneOk = true;
				m_proneLockedMove = 0.0f;
			} });
			// 北の外壁へ走り込ませる（視認係数・走りの項目と同じ所。位置は止まったまま）。走っている間はカバーに入らない。
			m_cases.push_back({ "壁に阻まれて進めない間も、入力があれば走る・這うモーションが続き、入力をやめると止まる", CaseKind::MotionBlocked, [this]() {
				PlaceEnemy(EnemyB, Engine::Vector3(0.0f, 0.0f, 600.0f), FaceLeft, true);
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 650.0f), false);
				m_targets.Player->SetRotation(Engine::Quaternion::Identity);
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, true, true);
				m_isProneOk = true;
			} });
			// 同じ所で北の外壁に付かせてから、1フレームで進める一番長い距離だけ壁の中へ置く。処理が引っ掛かったフレームの
			// 1歩を、わざと作る（実際に引っ掛けるのは、検証では作れない）。
			m_cases.push_back({ "処理が引っ掛かった時の一番長い1歩でも、走って壁を抜けない", CaseKind::WallStep, [this]() {
				PlaceEnemy(EnemyB, Engine::Vector3(0.0f, 0.0f, 600.0f), FaceLeft, true);
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 650.0f), false);
				m_targets.Player->SetRotation(Engine::Quaternion::Identity);
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, true, true);
			} });
			m_cases.push_back({ "匍匐で壁へ這い寄ると頭が壁の手前で止まり、壁際で伏せると見た目の体が壁から離れ、壁際で向きを変えると体が壁から離れながら回り切る",
				CaseKind::ProneWall, [this]() {
				PlaceEnemy(EnemyB, Engine::Vector3(0.0f, 0.0f, 600.0f), FaceLeft, true);
				PlacePlayer(Engine::Vector3(150.0f, 0.0f, 120.0f), false);
				m_targets.Player->SetRotation(Engine::Quaternion::Identity);
				m_targets.PlayerControl->SetProne(true);
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, false, true);
				m_isProneOk = true;
			} });
			m_cases.push_back({ "匍匐中にSで向きを保って足から下がり（這う動きは逆再生）、S＋Dで下がりながら頭が左へ振れ、足は壁の手前で止まる",
				CaseKind::ProneBack, [this]() {
				PlaceEnemy(EnemyB, Engine::Vector3(0.0f, 0.0f, 600.0f), FaceLeft, true);
				PlacePlayer(ProneBackOpenStart, false);
				m_targets.Player->SetRotation(Engine::Quaternion::Identity);
				m_targets.PlayerControl->SetProne(true);
				m_targets.PlayerControl->SetScriptedInput(-1.0f, 0.0f, false, true);
				m_isProneOk = true;
				m_sawReversedCrawl = false;
			} });
			// 見た目の人型。立って0.4秒、しゃがんで0.4秒で背丈を測り、立って北へ1秒歩き、1秒走る間の足の裏の高さを見る。
			m_cases.push_back({ "見た目の背丈は立ち90・しゃがみ55、歩き・走りのモーションは実際の速さに合い足が滑らない", CaseKind::FigureHeight, [this]() {
				PlaceEnemy(EnemyB, Engine::Vector3(0.0f, 0.0f, 600.0f), FaceLeft, true);
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 100.0f), false);
			} });
			// 構えて北を向き、後ろ（南）・前（北）へ1秒ずつ歩く（左右は横歩きのモーションを使わず、前へ歩く脚に上半身の構えを重ねるので見ない）。
			m_cases.push_back({ "構えたまま後ろ・前へ歩くと、その向きへ進むモーションで、進む距離と向きが実際と合い足が滑らない",
				CaseKind::AimWalkFeet, [this]() {
				PlaceEnemy(EnemyB, Engine::Vector3(0.0f, 0.0f, 600.0f), FaceLeft, true);
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 100.0f), false);
				m_targets.Player->SetRotation(Engine::Quaternion::Identity);
				m_targets.Camera->SetViewAngles(FaceForward, 0.0f);
				m_targets.Tranquilizer->SetScriptedAim(true);
			} });
			// カバー。区画の間の壁の南（壁の面まで22.5）から北へ押し続ける。
			m_cases.push_back({ "壁へ0.2秒押すとカバーに入り、背中を壁に付けて腰を落とし、Transformは壁に沿った向きを向く", CaseKind::CoverEnter, [this]() {
				PlacePlayer(CoverStartPosition, false);
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, false, true);
			} });
			// 壁の東の端の近くで、少し東寄りに北へ押す。東を向いてカバーするので、前へ出た頭・肩まで陰に入る所まで西へ寄って入る。
			m_cases.push_back({ "壁の端の近くで押しても、体が全部隠れる所まで寄ってカバーに入る", CaseKind::CoverEnterNearEdge, [this]() {
				PlacePlayer(CoverNearEdgeStartPosition, false);
				m_targets.PlayerControl->SetScriptedInput(1.0f, CoverNearEdgeLateralInput, false, true);
			} });
			m_cases.push_back({ "カバー中は壁に沿って毎秒60で進む向きを向いて動き、足音を出さず、体が全部隠れる所で止まる", CaseKind::CoverSlide, [this]() {
				PlacePlayer(CoverStartPosition, false);
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, false, true);
			}, SpecCoverSideSpeed, SpecCoverSideSpeed * 0.05f });
			m_cases.push_back({ "壁の端で構えると体を外へ出して撃て、離すと元のカバーへ同じ向きで戻る（東の端）", CaseKind::CoverEdgeAim, [this]() {
				PlacePlayer(CoverStartPosition, false);
				m_edgeDirection = 1.0f;
				m_aimSide = 0.0f;
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, false, true);
			}, SpecCoverLeanDistance });
			m_cases.push_back({ "壁の端で構えると体を外へ出して撃て、離すと元のカバーへ同じ向きで戻る（西の端）", CaseKind::CoverEdgeAim, [this]() {
				PlacePlayer(CoverStartPosition, false);
				m_edgeDirection = -1.0f;
				m_aimSide = 0.0f;
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, false, true);
			}, SpecCoverLeanDistance });
			m_cases.push_back({ "壁の端で体を出して反対の側へ銃を向け、離すと、銃を向けていた側を向いてカバーへ戻る（東の端で西へ向ける）", CaseKind::CoverEdgeAim, [this]() {
				PlacePlayer(CoverStartPosition, false);
				m_edgeDirection = 1.0f;
				m_aimSide = -1.0f;
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, false, true);
			}, SpecCoverLeanDistance });
			m_cases.push_back({ "壁の端でカバーしている間は壁の向こうの鬼に見つからず、体を出すと見つかる", CaseKind::CoverEdgeHidden, [this]() {
				// Enemyは止めたまま、壁の端で止まるPlayer（およそ(215,202)）の方を向かせる。
				const Engine::Vector3 toPlayer = Engine::Vector3(215.0f, 0.0f, 202.0f) - CoverWatcherPosition;
				PlaceEnemy(EnemyB, CoverWatcherPosition, std::atan2(toPlayer.x, toPlayer.z), true);
				PlacePlayer(CoverStartPosition, false);
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, false, true);
			} });
			m_cases.push_back({ "カバー中に向きを変える時は、壁の側を向かずに反対側を回る", CaseKind::CoverTurn, [this]() {
				PlacePlayer(CoverStartPosition, false);
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, false, true);
			} });
			// どちらも、カメラを北へ向けて（画面の右は東）、北の壁へ押して入る。
			m_cases.push_back({ "カバー中に向きを変えると、視点はゆっくり、折り返さずに反対の側へ寄る", CaseKind::CoverTurnCamera, [this]() {
				PlacePlayer(CoverStartPosition, false);
				m_targets.Camera->SetViewAngles(FaceForward, 0.0f);
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, false, true);
			} });
			m_cases.push_back({ "カバーで止まった所から反対へ短く入力しても、体は壁の外を向いたままで、向きが飛ばない", CaseKind::CoverTurnBody, [this]() {
				PlacePlayer(CoverStartPosition, false);
				m_targets.Camera->SetViewAngles(FaceForward, 0.0f);
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, false, true);
			} });
			m_cases.push_back({ "高い壁に沿って動く間も、体は壁の外を向いたまま横歩きし、モーションの進む距離と向きが実際と合う", CaseKind::CoverSneakBody, [this]() {
				PlacePlayer(CoverStartPosition, false);
				m_targets.Camera->SetViewAngles(FaceForward, 0.0f);
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, false, true);
			} });
			m_cases.push_back({ "壁の途中で構えるとカバーを抜ける", CaseKind::CoverMiddleAim, [this]() {
				PlacePlayer(CoverStartPosition, false);
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, false, true);
			} });
			// 低い物陰はPlayerの30先（北）に置く。
			m_cases.push_back({ "低い物陰ではしゃがんでカバーし、構えると立ち上がり、離すとしゃがみに戻り、離れる方へ入力すると抜ける", CaseKind::CoverLowExit, [this]() {
				PlaceLowCover(Engine::Vector3(300.0f, 0.0f, 330.0f));
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 300.0f), false);
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, false, true);
			} });
			// 壁に沿って東（または西）へ少し動いてから、壁へ押したまま構えて抜け、構えを離して入り直す。
			m_cases.push_back({ "壁の途中で構えて抜けた後、離して押し続けると、同じ向きでカバーへ入り直す（東向き）", CaseKind::CoverReenterFacing, [this]() {
				PlacePlayer(CoverStartPosition, false);
				m_edgeDirection = 1.0f;
				m_aimSide = 0.0f;
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, false, true);
			} });
			m_cases.push_back({ "壁の途中で構えて抜けた後、離して押し続けると、同じ向きでカバーへ入り直す（西向き）", CaseKind::CoverReenterFacing, [this]() {
				PlacePlayer(CoverStartPosition, false);
				m_edgeDirection = -1.0f;
				m_aimSide = 0.0f;
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, false, true);
			} });
			m_cases.push_back({ "壁の途中で構えて反対の側へ銃を向け、離して押し続けると、銃を向けていた側を向いて入り直す（東向きで西へ向ける）", CaseKind::CoverReenterFacing, [this]() {
				PlacePlayer(CoverStartPosition, false);
				m_edgeDirection = 1.0f;
				m_aimSide = -1.0f;
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, false, true);
			} });
			m_cases.push_back({ "壁の途中で構えて反対の側へ銃を向け、離して押し続けると、銃を向けていた側を向いて入り直す（西向きで東へ向ける）", CaseKind::CoverReenterFacing, [this]() {
				PlacePlayer(CoverStartPosition, false);
				m_edgeDirection = -1.0f;
				m_aimSide = 1.0f;
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, false, true);
			} });
			// 南の外壁へ少し西寄りに押して入り（西を向く）、西へ動き続けて南西の隅で押し続ける。
			m_cases.push_back({ "内側の角でさらに押すと、前の壁へ移って向きを変える", CaseKind::CoverCornerInner, [this]() {
				PlacePlayer(CornerInnerStartPosition, false);
				m_targets.PlayerControl->SetScriptedInput(-1.0f, -0.3f, false, true);
			} });
			// 高い箱の南の面へ少し東寄りに押して入り（東を向く）、東へ動き続けて角で押し続ける。
			m_cases.push_back({ "高い箱の角でさらに押すと角を回って側面へ移り、同じ入力を続けても抜けない", CaseKind::CoverCornerOuter, [this]() {
				m_targets.CornerBox->SetPosition(CornerBoxCenter);
				PlacePlayer(CornerOuterStartPosition, false);
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.3f, false, true);
			} });
			// 高い箱を幅42へ縮めて、南の面へまっすぐ押す。入らないのを見てから、箱を元の幅60へ戻して押し直す。
			m_cases.push_back({ "細い物（幅42）にはカバーせず、同じ物が幅60ならカバーする", CaseKind::CoverNarrow, [this]() {
				m_targets.CornerBox->SetPosition(CornerBoxCenter);
				m_targets.CornerBox->SetScale(Engine::Vector3(NarrowCoverScale, 1.0f, NarrowCoverScale));
				PlacePlayer(CornerOuterStartPosition, false);
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, false, true);
			} });
			m_cases.push_back({ "樽1本にはカバーせず、2本を並べるとカバーする", CaseKind::CoverBarrels, [this]() {
				m_targets.BarrelA->SetPosition(CornerBoxCenter);
				PlacePlayer(CornerOuterStartPosition, false);
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, false, true);
			} });
			// 部屋の開けた所で北を向いて立つ（カメラの右は東）。構えない。
			m_cases.push_back({ "構えていない時も視点が横へ寄り、側を替えると反対へ移る（距離は変わらない）", CaseKind::ShoulderSwitch, [this]() {
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 200.0f), false);
				m_targets.Camera->SetViewAngles(FaceForward, 0.0f);
			} });
			m_cases.push_back({ "しゃがみの速さ60", CaseKind::Speed, [this]() {
				PlaceEnemy(EnemyB, Engine::Vector3(0.0f, 0.0f, 600.0f), FaceLeft, true);
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 100.0f), true);
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, false, true);
			}, SpecCrouchSpeed, SpecCrouchSpeed * 0.05f });
			// 足音の物音。PlayerをX=300の列で北へ動かし、真横（X方向）へずらした点で届くかを見る。
			m_cases.push_back({ "足音・歩きは半径100に届く", CaseKind::NoiseRange, [this]() {
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 100.0f), false);
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, false, true);
			}, SpecWalkNoiseRadius });
			m_cases.push_back({ "足音・走りは半径250に届く", CaseKind::NoiseRange, [this]() {
				PlacePlayer(Engine::Vector3(100.0f, 0.0f, 100.0f), false);
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, true, true);
			}, SpecRunNoiseRadius });
			m_cases.push_back({ "足音・しゃがみ歩きは小さく鳴り、物音は出ない（消音のまま）", CaseKind::CrouchStep, [this]() {
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 100.0f), true);
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, false, true);
			} });
			m_cases.push_back({ "足音・止まっていると鳴らない", CaseKind::NoiseSilent, [this]() {
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 100.0f), false);
			} });
			// 鳴らすのは、見た目の足が床に着いたフレーム。消音中なので実際には鳴らない。
			m_cases.push_back({ "足音は足が床に着く時に鳴る・歩き（消音のまま）", CaseKind::StepCount, [this]() {
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 100.0f), false);
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, false, true);
			} });
			m_cases.push_back({ "足音は足が床に着く時に鳴る・走り（消音のまま）", CaseKind::StepCount, [this]() {
				PlacePlayer(Engine::Vector3(100.0f, 0.0f, 100.0f), false);
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, true, true);
			} });
			// EnemyBの視界を一時的に切り、物音への反応だけを見る。物音は(300,300)で一度だけ出す。
			// Enemyは北の端で外壁を向いて立ち、振り返って南の物音へ歩く。カメラ（Playerの後ろから北向き）に頭上の「？」が映る。
			m_cases.push_back({ "物音を聞いた鬼は音の地点へ捜索しに行き、見回して巡回へ戻る", CaseKind::Investigate, [this]() {
				m_investigateStartState = static_cast<int>(m_targets.Enemies[EnemyB].Controller->GetState());
				m_investigateMinimum = 1.0e9f;
				m_investigateEndDistance = -1.0f;
				m_investigateTargetGap = -1.0f;
				m_investigateArrived = false;
				m_investigateRetargets = 0;
				PlaceEnemy(EnemyB, Engine::Vector3(300.0f, 0.0f, 600.0f), FaceForward, false);
				// 停止の入力をはっきり与える（足音を出さず、Enemyの行き先を変えない）。
				m_targets.PlayerControl->SetScriptedInput(0.0f, 0.0f, false, true);
				m_targets.Enemies[EnemyB].Vision->SetTarget(nullptr);
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 100.0f), false);
				m_noisePosition = Engine::Vector3(300.0f, 0.0f, 300.0f);
				Game::Manager::NoiseManager::Instance().Emit(m_noisePosition, 400.0f);
			} });
			// Enemyの足音。EnemyBの視界を切り、Playerの東の物音へ歩かせる。Playerは止まったまま、EnemyBはPlayerの東（右前）を通る。
			// 足が床に着くたびに、聞こえる距離の内なら鳴らし（消音中なので数えるだけ）、左右をカメラの実際の位置から求めた向きと比べる。
			m_cases.push_back({ "警備兵の足音は、足が床に着くたびに、遠いほど小さく、カメラから見た左右へ振り分けて鳴る（消音のまま）",
				CaseKind::EnemyStepSound, [this]() {
				m_enemyStepsSeen = m_targets.Enemies[EnemyB].Footsteps ? m_targets.Enemies[EnemyB].Footsteps->GetStepCount() : 0;
				m_enemyPanMaxError = 0.0f;
				m_enemyPanMinAbs = 1.0f;
				m_enemyVolumeOk = true;
				PlaceEnemy(EnemyB, Engine::Vector3(300.0f, 0.0f, 600.0f), FaceForward, false);
				m_targets.PlayerControl->SetScriptedInput(0.0f, 0.0f, false, true);
				m_targets.Enemies[EnemyB].Vision->SetTarget(nullptr);
				PlacePlayer(Engine::Vector3(100.0f, 0.0f, 100.0f), false);
				m_noisePosition = Engine::Vector3(300.0f, 0.0f, 300.0f);
				Game::Manager::NoiseManager::Instance().Emit(m_noisePosition, 400.0f);
			} });
			// 隠れ場所。正面の立ち位置で入り、正面から使える距離（60）より遠いと入れない。
			m_cases.push_back({ "隠れ場所の正面でEを押すと隠れる", CaseKind::HideEnter, [this]() {
				PlacePlayer(LockerFront, false);
				m_toggleResult = m_targets.Hiding->RequestToggle();
			} });
			// 隠れ場所の正面（扉）へ西向きに押してカバーしてから隠れる。カバーの位置は扉から約4.5手前。
			m_cases.push_back({ "隠れ場所にカバーしたまま隠れても、正面に立って隠れる", CaseKind::HideFromCover, [this]() {
				PlacePlayer(LockerFront + Engine::Vector3(5.0f, 0.0f, 0.0f), false);
				m_targets.PlayerControl->SetScriptedInput(0.0f, -1.0f, false, true);
			} });
			m_cases.push_back({ "隠れ場所の正面から使える距離（60）の5内側では隠れられる", CaseKind::HideEnter, [this]() {
				PlacePlayer(LockerFront + Engine::Vector3(SpecUseDistance - HideDistanceMargin, 0.0f, 0.0f), false);
				m_toggleResult = m_targets.Hiding->RequestToggle();
			} });
			m_cases.push_back({ "隠れ場所の正面から使える距離（60）の5外側では隠れられない", CaseKind::HideTooFar, [this]() {
				PlacePlayer(LockerFront + Engine::Vector3(SpecUseDistance + HideDistanceMargin, 0.0f, 0.0f), false);
				m_toggleResult = m_targets.Hiding->RequestToggle();
			}, SpecUseDistance });
			m_cases.push_back({ "隠れている間は、正面の鬼にも見つからない", CaseKind::NoFill, [this]() {
				// 見られずに隠れてから、Enemyを正面に置く（隠れる瞬間の視線で見られたかが決まるので、置く順が逆だと見られた扱いになる）。
				PlacePlayer(LockerFront, false);
				m_targets.Hiding->RequestToggle();
				PlaceEnemy(EnemyB, LockerWatcherPosition, FaceLeft, true);
			} });
			m_cases.push_back({ "隠れている間は、動こうとしても足音が出ない", CaseKind::NoiseSilent, [this]() {
				PlacePlayer(LockerFront, false);
				m_targets.Hiding->RequestToggle();
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, true, true);
			} });
			m_cases.push_back({ "隠れ場所から出ると正面に戻り、また見つかる", CaseKind::HideExitSeen, [this]() {
				// 見られずに隠れてから、Enemyを正面に置く（隠れる瞬間の視線で見られたかが決まるので、置く順が逆だと見られた扱いになる）。
				PlacePlayer(LockerFront, false);
				m_targets.Hiding->RequestToggle();
				PlaceEnemy(EnemyB, LockerWatcherPosition, FaceLeft, true);
			} });
			m_cases.push_back({ "隠れる瞬間を見ていた鬼には、すぐ見つかる", CaseKind::HideSeenEntering, [this]() {
				PlaceEnemy(EnemyB, LockerWatcherPosition, FaceLeft, true);
				PlacePlayer(LockerFront, false);
			} });
			// 隠れるその瞬間の視線で決まるか。EnemyBがPlayerを見ていた（前のフレームは見えていた）直後に背を向けさせて隠れる、
			// 背を向けていた（前のフレームは見えていなかった）直後に振り向かせて隠れる、の2通り。
			m_cases.push_back({ "見られたかは隠れるその瞬間の視線で決まる（前のフレームの結果を使わない）", CaseKind::HideEnterMoment, [this]() {
				PlaceEnemy(EnemyB, LockerWatcherPosition, FaceLeft, true);
				PlacePlayer(LockerFront, false);
			} });
			// EnemyBに見られている状態で隠れる。EnemyBは動かして、発見 → 戦闘態勢 → 隠れ場所へ向けて撃つ、までを見る（Playerの無敵は解く）。
			m_cases.push_back({ "隠れる瞬間を見られると、隠れ場所の中でも撃たれる", CaseKind::HideSeenShot, [this]() {
				PlaceEnemy(EnemyB, LockerWatcherPosition, FaceLeft, false);
				PlacePlayer(LockerFront, false);
				UseGun(EnemyB);
				m_targets.Health->SetInvulnerable(false);
			} });
			// EnemyBは背を向けて立たせ、見られずに隠れた後で、隠れた位置を最後に見たとして追わせる。
			m_cases.push_back({ "見られずに隠れれば、鬼がそばまで来ても見つからない", CaseKind::HideNotCaught, [this]() {
				PlaceEnemy(EnemyB, LockerWatcherPosition, FaceRight, false);
				PlacePlayer(LockerFront, false);
				m_targets.Hiding->RequestToggle();
				m_targets.Enemies[EnemyB].Vision->ForceFullVisibility(LockerFront);
			} });
			// 麻酔銃。Playerは(300,150)で北を向いて構える。EnemyBは北へ150（X+30）に置き、背を向けさせる。
			m_cases.push_back({ "構えていないと麻酔銃は撃てない", CaseKind::TranqNoAim, [this]() {
				PlacePlayer(ShooterPosition, false);
				m_targets.Tranquilizer->SetScriptedAim(false);
				m_targets.Tranquilizer->RequestFire();
			} });
			// 手に持つ銃の見た目。Playerは北を向いて構える（撃たない）。EnemyBは起きたまま、離れた所に立たせる。
			m_cases.push_back({ "構えると麻酔銃が手に出て前を向き、左手が添えられ、離すと消える。警備兵はライフルを両手で持つ", CaseKind::WeaponModel, [this]() {
				PlaceEnemy(EnemyB, TargetEnemyPosition, FaceForward, true);
				PlacePlayer(ShooterPosition, false);
				m_viewYaw = FaceForward;
				m_viewPitch = 0.0f;
				m_targets.Tranquilizer->SetScriptedAim(true);
			} });
			// 構えたまま視点を下へ30°、続けて上へ30°向ける。銃口がそれぞれ下・上を向き、視点の向きに近いか。
			m_cases.push_back({ "構えて視点を下・上へ向けると、上半身が曲がって銃口も視点の向きへ向く", CaseKind::WeaponAimPitch, [this]() {
				PlacePlayer(ShooterPosition, false);
				m_viewYaw = FaceForward;
				m_viewPitch = DirectX::XMConvertToRadians(30.0f);	// 軌道の角度。正はカメラが上から見下ろす（下を向く）
				m_targets.Camera->SetViewAngles(m_viewYaw, m_viewPitch);
				m_targets.Tranquilizer->SetScriptedAim(true);
			} });
			// 構えたまま前へ歩き、体の向きを変える速さの上限（毎秒540°）より速く視点を回す。体がカメラから遅れず、歩くモーションも替わらないか。
			// 続けて、構えを離して後ろを向き、構え直した時は、今までどおりの速さで向き直るか（一瞬で振り向かないか）。
			m_cases.push_back({ "構えたまま歩いて視点を速く回しても体がカメラから遅れず、構え始めは決まった速さで向き直る", CaseKind::AimFastTurn, [this]() {
				PlacePlayer(ShooterPosition, false);
				m_targets.Camera->SetViewAngles(FaceForward, 0.0f);
				m_targets.Tranquilizer->SetScriptedAim(true);
			} });
			// 構えたまま、止まる・前・止まる・後ろ・止まる・右・後ろ・前・止まるの順に入力を替え、替えた直後に銃の向きがかくっと変わらないか。
			m_cases.push_back({ "構えたまま歩き出す・止まる・前後左右へ替えても、銃の向きがかくっと変わらない", CaseKind::AimSteadyArms, [this]() {
				PlacePlayer(ShooterPosition, false);
				m_targets.Camera->SetViewAngles(FaceForward, 0.0f);
				m_targets.Tranquilizer->SetScriptedAim(true);
				m_weaponDirectionHistory.clear();
			} });
			// 構えたまま視点を下の端（80°）へ向け、続けて上へ大きく回す。どちらも上半身の曲がる範囲で止まるか。離すと上の端まで回るか。
			m_cases.push_back({ "構え中は視点の上下が上半身の曲がる範囲で止まり、離すとふだんの範囲まで動く", CaseKind::CameraAimPitchLimit, [this]() {
				PlacePlayer(ShooterPosition, false);
				m_targets.Camera->SetViewAngles(FaceForward, DirectX::XMConvertToRadians(80.0f));
				m_targets.Tranquilizer->SetScriptedAim(true);
			} });
			m_cases.push_back({ "構えると視点が上がってズームし、離すと戻る", CaseKind::CameraAimFraming, [this]() {
				PlacePlayer(ShooterPosition, false);
				m_targets.Camera->SetViewAngles(FaceForward, 0.0f);
				m_targets.Tranquilizer->SetScriptedAim(true);
			} });
			m_cases.push_back({ "見る高さは立ち・しゃがみ・匍匐の順に低くなり、しゃがんで構えるとしゃがんだ構えの高さ、しゃがんで歩いてもしゃがみの高さのまま、構えたまま歩くと少し高くなる",
				CaseKind::CameraPosture, [this]() {
				PlacePlayer(ShooterPosition, false);
				m_targets.Camera->SetViewAngles(FaceForward, 0.0f);
				m_isProneOk = true;
			} });
			m_cases.push_back({ "視点の回転と追従は飛ばずに滑らかに追い付き、置き直しでは一瞬で合う", CaseKind::CameraSmoothing, [this]() {
				PlacePlayer(ShooterPosition, false);
				m_targets.Camera->SetViewAngles(FaceForward, 0.0f);
				m_isCameraSmoothOk = true;
				m_note.clear();
			} });
			m_cases.push_back({ "構えて撃つと鬼に当たって30秒眠り、眠る間は見ない（発射音は半径150・倒れる音を読めている）", CaseKind::TranqHit, [this]() {
				PlaceEnemy(EnemyB, TargetEnemyPosition, FaceForward, true);
				PlacePlayer(ShooterPosition, false);
				m_viewYaw = FaceForward;
				m_viewPitch = 0.0f;
				m_targets.Tranquilizer->SetScriptedAim(true);
			}, SpecShotNoiseRadius });
			m_cases.push_back({ "眠った鬼は30秒で起き、撃たれた方を向いて警戒になる（倒れる音は膝と体が床に着く時に鳴る）", CaseKind::TranqWake, [this]() {
				PlaceEnemy(EnemyB, TargetEnemyPosition, FaceForward, true);
				PlacePlayer(ShooterPosition, false);
				m_viewYaw = FaceForward;
				m_viewPitch = 0.0f;
				m_targets.Tranquilizer->SetScriptedAim(true);
			}, SpecSleepSeconds });
			m_cases.push_back({ "外れた弾は当たった所で着弾音を出す（半径300）", CaseKind::TranqMiss, [this]() {
				PlacePlayer(ShooterPosition, false);
				m_viewYaw = FaceForward;
				m_viewPitch = FloorShotPitch;
				m_targets.Tranquilizer->SetScriptedAim(true);
			}, SpecImpactNoiseRadius });
			m_cases.push_back({ "次の発射まで1秒あき、弾が0なら撃てない", CaseKind::TranqCooldown, [this]() {
				PlacePlayer(ShooterPosition, false);
				m_viewYaw = FaceForward;
				m_viewPitch = FloorShotPitch;
				m_targets.Tranquilizer->SetAmmo(2);
				m_targets.Tranquilizer->SetScriptedAim(true);
			}, SpecFireInterval });
			m_cases.push_back({ "隠れている間は構えられず、撃てない", CaseKind::TranqHidden, [this]() {
				PlacePlayer(LockerFront, false);
				m_targets.Hiding->RequestToggle();
				m_targets.Tranquilizer->SetScriptedAim(true);
				m_targets.Tranquilizer->RequestFire();
			} });
			// EnemyAを(300,450)で眠らせ、EnemyBを(300,150)から北へ向けて動かす。EnemyBの視界の相手は外し、仲間だけを見させる。
			m_cases.push_back({ "眠った鬼を見た鬼は、そばまで捜索しに行く（1回だけ）", CaseKind::TranqAllyNotice, [this]() {
				const Engine::Vector3 sleeperPosition(300.0f, 0.0f, 450.0f);
				PlaceEnemy(EnemyA, sleeperPosition, FaceForward, true);
				m_targets.Enemies[EnemyA].Controller->Sleep(SpecSleepSeconds, sleeperPosition);
				PlaceEnemy(EnemyB, Engine::Vector3(300.0f, 0.0f, 150.0f), FaceForward, false);
				m_targets.Enemies[EnemyB].Vision->SetTarget(nullptr);
				PlacePlayer(Engine::Vector3(100.0f, 0.0f, 100.0f), false);
				m_noisePosition = sleeperPosition;
			} });
			// 目標地点の角。角の斜め外側に止まって置き、触れる所へ置き直す。確かめた後は決着を取り消す。
			m_cases.push_back({ "目標地点の角の斜め外側では、体が触れるまでクリアにならない", CaseKind::GoalCorner, [this]() {
				PlacePlayer(GoalCornerApartPosition, false);
				m_targets.PlayerControl->SetScriptedInput(0.0f, 0.0f, false, true);
			} });
			// 目標地点。クリアを確かめた後は決着を取り消し、残りの項目を続ける。
			m_cases.push_back({ "目標地点に触れるとクリアになり、間を置いてクリア画面へ切り替え始める", CaseKind::Clear, [this]() {
				PlacePlayer(ClearStartPosition, false);
				m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, false, true);
			} });
			// 体力が尽きた時の決着。確かめた後は決着を取り消し、残りの項目を続ける。
			m_cases.push_back({ "体力が尽きると倒れて決着し、倒れる動きと赤く暗くなる画面を見せてから「GAME OVER」が出て、間を置いてメニューが出る（見回しは倒れた瞬間に止まる）", CaseKind::Down, [this]() {
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 300.0f), false);
				m_targets.Health->SetInvulnerable(false);
			} });
			// Enemyの状態（企画書「警備兵の状態と視認係数」）。EnemyBを動かし、Playerは止めたまま見つけさせる。
			// 遠く（距離590）でゆっくり上がる所で警戒にし、視認係数が10になったら見えなくする。
			m_cases.push_back({ "警戒の間に見失うと、捜索にならずに巡回へ戻る（毎秒12.5下がる）", CaseKind::EnemyCautionReturn, [this]() {
				PlaceEnemy(EnemyB, Engine::Vector3(300.0f, 0.0f, 0.0f), FaceForward, false);
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 590.0f), false);
				m_targets.PlayerControl->SetScriptedInput(0.0f, 0.0f, false, true);
			} });
			// 距離400。捜索になった瞬間に見えなくし、見えた位置まで歩いて来るかを見る。
			m_cases.push_back({ "視認係数が25を超えると40になり、見えた位置へ捜索しに来て、着くまで下がらない", CaseKind::EnemySearchApproach, [this]() {
				PlaceEnemy(EnemyB, Engine::Vector3(300.0f, 0.0f, 0.0f), FaceForward, false);
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 400.0f), false);
				m_targets.PlayerControl->SetScriptedInput(0.0f, 0.0f, false, true);
			} });
			m_cases.push_back({ "警戒・捜索を経て発見になり、100で立ち止まって0.7秒後に戦闘態勢になる", CaseKind::EnemyDiscoverReact, [this]() {
				PlaceEnemy(EnemyB, AlertWatcherPosition, FaceForward, false);
				PlacePlayer(AlertPlayerPosition, false);
				m_targets.PlayerControl->SetScriptedInput(0.0f, 0.0f, false, true);
			} });
			// 仲間（EnemyA）は半径の内側に置き、動かず・Playerを見ないようにする。
			m_cases.push_back({ "発見の反応中に眠らせると、戦闘態勢にならず、仲間へも伝わらない", CaseKind::EnemyDiscoverSleep, [this]() {
				PlaceEnemy(EnemyB, AlertWatcherPosition, FaceForward, false);
				PlaceEnemy(EnemyA, AlertAllyInsidePosition, FaceRight, false);
				m_targets.Enemies[EnemyA].Vision->SetTarget(nullptr);
				m_targets.Enemies[EnemyA].Controller->SetPatrolSpeed(0.0f);
				PlacePlayer(AlertPlayerPosition, false);
				m_targets.PlayerControl->SetScriptedInput(0.0f, 0.0f, false, true);
			} });
			m_cases.push_back({ "連携：発見の叫びで、半径内の仲間は遅れて戦闘態勢になり、半径の外の仲間はならない", CaseKind::EnemyAlertRadius, [this]() {
				PlaceEnemy(EnemyB, AlertWatcherPosition, FaceForward, false);
				m_targets.Enemies[EnemyB].Controller->SetAlertRadius(AlertTestRadius);
				PlaceEnemy(EnemyA, AlertAllyInsidePosition, FaceRight, false);
				m_targets.Enemies[EnemyA].Vision->SetTarget(nullptr);
				m_targets.Enemies[EnemyA].Controller->SetPatrolSpeed(0.0f);
				PlacePlayer(AlertPlayerPosition, false);
				m_targets.PlayerControl->SetScriptedInput(0.0f, 0.0f, false, true);
			} });
			// EnemyAは半径の内側で眠らせておく（後で、止めたEnemyAでも確かめる）。
			m_cases.push_back({ "連携：眠っている仲間・止めた仲間は、叫びが届く所にいても戦闘態勢にならない", CaseKind::EnemyAlertDeaf, [this]() {
				PlaceEnemy(EnemyB, AlertWatcherPosition, FaceForward, false);
				PlaceEnemy(EnemyA, AlertAllyInsidePosition, FaceRight, false);
				m_targets.Enemies[EnemyA].Vision->SetTarget(nullptr);
				m_targets.Enemies[EnemyA].Controller->Sleep(SpecSleepSeconds, AlertWatcherPosition);
				PlacePlayer(AlertPlayerPosition, false);
				m_targets.PlayerControl->SetScriptedInput(0.0f, 0.0f, false, true);
			} });
			// EnemyBは南の端から見つけさせ、その場で向きだけ変えて見続ける（追う速さ0。止めると叫ばない）。Playerを北へ歩かせる。
			// EnemyAは声の届く所で動かず、Playerを見ない。
			m_cases.push_back({ "連携：見ている仲間の居場所の叫びで、見えていない仲間も少し遅れて位置を知り、100のまま", CaseKind::EnemySharedSight, [this]() {
				PlaceEnemy(EnemyB, Engine::Vector3(300.0f, 0.0f, 50.0f), FaceForward, false);
				m_targets.Enemies[EnemyB].Controller->SetChaseSpeed(0.0f);
				PlaceEnemy(EnemyA, Engine::Vector3(500.0f, 0.0f, 300.0f), FaceRight, false);
				m_targets.Enemies[EnemyA].Vision->SetTarget(nullptr);
				m_targets.Enemies[EnemyA].Controller->SetPatrolSpeed(0.0f);
				m_targets.Enemies[EnemyA].Controller->SetChaseSpeed(0.0f);
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 200.0f), false);
				m_targets.PlayerControl->SetScriptedInput(0.0f, 0.0f, false, true);
			} });
			m_cases.push_back({ "物陰：見つけると主人公との間に箱を挟む所へ移り、しゃがんで隠れては立って撃ち、弾倉は隠れて替える", CaseKind::CoverFight, [this]() {
				PlaceCoverFight();
			} });
			m_cases.push_back({ "物陰：回り込んだ主人公を仲間の声で知ると、役に立たなくなった物陰から移るか出る", CaseKind::CoverFlanked, [this]() {
				PlaceCoverFight();
			} });
			m_cases.push_back({ "連携：出口が1つの部屋の主人公を2体が知ると、近い1体が確かめに行き、もう1体は先に着ける扉の外に立ち、部屋の中を向いて構えて待つ", CaseKind::TacticsHoldExit, [this]() {
				PlaceExitRoom();
				PlaceEnemy(EnemyA, ExitGuardPosition, FaceRight, false);
				UseGun(EnemyA);
				m_targets.Enemies[EnemyA].Vision->SetTarget(nullptr);
				PlaceEnemy(EnemyB, ExitNearPosition, FaceLeft, false);
				m_targets.Enemies[EnemyB].Vision->SetTarget(nullptr);
				PlacePlayer(ExitPlayerPosition, false);
				m_targets.PlayerControl->SetScriptedInput(0.0f, 0.0f, false, true);
				m_exitHoldStart = -1.0f;
				m_exitMinFacing = 1.0f;
			} });
			m_cases.push_back({ "連携：同じ所で見失った2体は、探す地点を手分けし、同じ時に同じ所を探さない（確かめる役を1人にしない設定）", CaseKind::TacticsSplitSearch, [this]() {
				PlaceEnemy(EnemyA, SplitEnemyAPosition, FaceForward, false);
				PlaceEnemy(EnemyB, SplitEnemyBPosition, FaceForward, false);
				for (const EnemyRefs& each : m_targets.Enemies) {
					// 2体とも最後に知った所を確かめに行く設定（声の届かない2体が、それぞれ確かめる時と同じ）で、手分けを見る。
					each.Controller->SetSingleInvestigatorEnabled(false);
					each.Vision->SetTarget(nullptr);
					each.Controller->ReceiveAlert(SplitKnownPosition);
				}
				PlacePlayer(AlertPlayerAwayPosition, false);
				m_targets.PlayerControl->SetScriptedInput(0.0f, 0.0f, false, true);
				m_splitMinDistance = (std::numeric_limits<float>::max)();
				m_splitTogetherSeconds = 0.0f;
				m_splitOverlapSeconds = 0.0f;
				for (std::size_t index = 0; index < 2; ++index) {
					m_splitPicks[index] = 0;
					m_splitLastPoint[index] = Engine::Vector3(-10000.0f, 0.0f, -10000.0f);
				}
			} });
			m_cases.push_back({ "連携：壁の向こうの主人公を知った2体は、壁の両端に分かれて回り込み、何度でも同じ道を選ぶ（連携を切ると同じ側から回る）", CaseKind::TacticsFlank, [this]() {
				PlaceFlankers(true);
			} });
			m_cases.push_back({ "連携：見えないままの主人公を囲む2体は、追うと回り込むを行き来しない", CaseKind::TacticsFlankSteady, [this]() {
				PlaceFlankers(true);
				for (std::size_t index = 0; index < 2; ++index) {
					// 壁を回った後もPlayerが見えないままにして、立ち位置の決め直しだけを見る。
					m_targets.Enemies[index].Vision->SetTarget(nullptr);
					m_steadyRoleChanges[index] = 0;
					m_steadyLastRole[index] = -1;
				}
			} });
			m_cases.push_back({ "連携：同じ所で見失った2体は、いちばん近い1体だけが最後に知った所へ着き、ほかは近づかずに構えて見張る", CaseKind::TacticsLostRoles, [this]() {
				PlaceLostPair();
			} });
			m_cases.push_back({ "連携：確かめた1体が見つけられないと、同じ時に全員が戦闘扱いを解き、見張りは警戒→巡回へ戻る", CaseKind::TacticsLostAllClear, [this]() {
				PlaceLostPair();
			} });
			m_cases.push_back({ "連携：確かめる役が眠ると、次に近い1体が引き継いで確かめに行く", CaseKind::TacticsLostHandover, [this]() {
				PlaceLostPair();
			} });
			m_cases.push_back({ "連携：見張り役は、見つからないの知らせより新しい居場所を先に聞いていれば、遅れて届いた古い知らせで戦闘扱いを解かない", CaseKind::TacticsLostStaleAllClear, [this]() {
				PlaceLostPair();
			} });
			m_cases.push_back({ "見失うと、戦闘態勢→追跡→捜索→警戒→巡回の順に戻る（7秒・10秒・10秒・2秒）", CaseKind::EnemyCoolDown, [this]() {
				PlaceEnemy(EnemyB, AlertWatcherPosition, FaceForward, false);
				PlacePlayer(AlertPlayerPosition, false);
				m_targets.PlayerControl->SetScriptedInput(0.0f, 0.0f, false, true);
			} });
			m_cases.push_back({ "追跡の間に見つけると、発見の反応を挟まずに100の戦闘態勢へ戻る", CaseKind::EnemyRediscover, [this]() {
				PlaceEnemy(EnemyB, AlertWatcherPosition, FaceForward, false);
				PlacePlayer(AlertPlayerPosition, false);
				m_targets.PlayerControl->SetScriptedInput(0.0f, 0.0f, false, true);
			} });
			// 見回し（企画書「見た目（初版の値）」）。EnemyBの正面のすぐ前で物音を出し、捜索で着いたとみなして、その場で見回させる。
			m_cases.push_back({ "見回しの間は体の向きが変わらず、頭を向けた側の物が見え、銃も同じ側へ回る", CaseKind::EnemyLookAround, [this]() {
				PlaceEnemy(EnemyB, LookWatcherPosition, FaceForward, false);
				m_targets.Enemies[EnemyB].Vision->SetTarget(nullptr);
				PlacePlayer(LookPlayerAwayPosition, false);
				m_targets.PlayerControl->SetScriptedInput(0.0f, 0.0f, false, true);
				m_noisePosition = LookWatcherPosition + DirectionOfYaw(FaceForward) * LookNoiseAhead;
				Game::Manager::NoiseManager::Instance().Emit(m_noisePosition, LookNoiseRadius);
			} });
			// 向き替え。EnemyBを北向きに置いてすぐ起こし、斜め後ろ（135°）の撃たれた位置の方を向かせる。
			m_cases.push_back({ "向きを変える時は緩やかに回り始め、頭が先に向き、行き過ぎずに行き先で止まる", CaseKind::EnemyTurnSettle, [this]() {
				PlaceEnemy(EnemyB, LookWatcherPosition, FaceForward, false);
				m_targets.Enemies[EnemyB].Vision->SetTarget(nullptr);
				PlacePlayer(LookPlayerAwayPosition, false);
				m_targets.PlayerControl->SetScriptedInput(0.0f, 0.0f, false, true);
				m_noisePosition = LookWatcherPosition + DirectionOfYaw(FaceForward + TurnTargetAngle) * TurnTargetDistance;
				m_targets.Enemies[EnemyB].Controller->Sleep(TurnWakeSleepSeconds, m_noisePosition);
			} });
			// その場の向き替え（企画書「見た目（初版の値）」）。EnemyBを北向きに置いてすぐ起こし、真横（右へ90°）の撃たれた位置の方を向かせる。
			m_cases.push_back({ "その場で90°向きを変える間は足を踏み替えて回り、床に着いた足が滑らない", CaseKind::EnemyTurnFeet, [this]() {
				PlaceEnemy(EnemyB, LookWatcherPosition, FaceForward, false);
				m_targets.Enemies[EnemyB].Vision->SetTarget(nullptr);
				PlacePlayer(LookPlayerAwayPosition, false);
				m_targets.PlayerControl->SetScriptedInput(0.0f, 0.0f, false, true);
				m_noisePosition = LookWatcherPosition + DirectionOfYaw(FaceForward + TurnFeetTargetAngle) * TurnTargetDistance;
				m_targets.Enemies[EnemyB].Controller->Sleep(TurnWakeSleepSeconds, m_noisePosition);
			} });
			// 経路探索（企画書「警備兵の捜索と戦闘態勢（初版の値）」：壁や物を回り込んで向かい、行けない所なら次の行動へ移る）。
			m_cases.push_back({ "経路探索のメッシュが作られ、区画の間の壁の両側がつながり、壁の上は通れない", CaseKind::NavMeshBuilt, nullptr });
			m_cases.push_back({ "経路：1点からの長さが、引いた経路の長さと合い、打ち切った先と床の外は届かない", CaseKind::NavDistanceField, nullptr });
			m_cases.push_back({ "経路：壁の扉を出入口と見分けて部屋を2つに分け、柱のそばの隙間は出入口にしない", CaseKind::NavRegions, nullptr });
			m_cases.push_back({ "経路：箱の周りに低い物陰、壁の端に身を出せる高い物陰の候補を作り、柱の脇には作らない", CaseKind::NavCoverPoints, nullptr });
			m_cases.push_back({ "物陰：主人公との間に箱を挟む面を選び、先に決めた仲間の物陰と仲間の射線は避け、宣言の順に左右されない", CaseKind::CoverChoice, nullptr });
			m_cases.push_back({ "連携：先に着ける出口を押さえ、先に決めた仲間には譲り、違う向きから回り込み、宣言の順に左右されない", CaseKind::TacticsChoice, nullptr });
			m_cases.push_back({ "連携：見失った後に確かめる役は、名乗った道のりの小さい方・同じなら番号の小さい方で、離れた所を知る仲間と名乗っていない仲間とは比べない", CaseKind::TacticsClaim, nullptr });
			m_cases.push_back({ "壁の向こうへの経路は壁を回り込み（直線より長い）、どの区間も通れない所を通らない", CaseKind::NavPathDetour, nullptr });
			// EnemyBを壁の南に北向き（壁の方）で置き、視界を切って、壁の北で物音を出す。
			m_cases.push_back({ "壁の向こうの物音へ、壁を回り込んで阻まれずに歩いて着く", CaseKind::EnemyPathNoise, [this]() {
				m_navMaxDetour = 0.0f;
				m_navStartPlanCount = m_targets.Enemies[EnemyB].Controller->GetPathPlanCount();
				PlaceEnemy(EnemyB, NavWallSouthPoint, FaceForward, false);
				m_targets.Enemies[EnemyB].Vision->SetTarget(nullptr);
				PlacePlayer(NavPlayerAwayPosition, false);
				m_targets.PlayerControl->SetScriptedInput(0.0f, 0.0f, false, true);
				m_noisePosition = NavWallNorthPoint;
				Game::Manager::NoiseManager::Instance().Emit(m_noisePosition, NavNoiseRadius);
			} });
			// EnemyBを東の外壁の手前に東向きで置き、視界を切って、外壁の外（床の無い所）で物音を出す。
			m_cases.push_back({ "床の無い所への経路は失敗し、そこの物音を聞いた鬼は歩き出さずにその場で見回しへ移る", CaseKind::EnemyPathUnreachable, [this]() {
				std::vector<Engine::Vector3> points;
				m_navStaticOk = !Game::Manager::NavigationManager::Instance().FindPath(NavOffFloorListener, NavOffFloorPoint, points) &&
					points.empty();
				PlaceEnemy(EnemyB, NavOffFloorListener, FaceRight, false);
				m_targets.Enemies[EnemyB].Vision->SetTarget(nullptr);
				PlacePlayer(NavPlayerAwayPosition, false);
				m_targets.PlayerControl->SetScriptedInput(0.0f, 0.0f, false, true);
				m_noisePosition = NavOffFloorPoint;
				Game::Manager::NoiseManager::Instance().Emit(m_noisePosition, NavNoiseRadius);
			} });
			// 低い箱の南にEnemyB、北に立ったPlayerを置き、Playerの位置を伝えて戦闘態勢にする（箱越しに見えている）。
			// 体が触れる手前（戦闘態勢で止まる距離の近く）まで近づけたかを測る。
			m_cases.push_back({ "低い箱越しに主人公が見える戦闘態勢で、箱を回り込んで体が触れる手前まで近づく", CaseKind::EnemyPathAroundBox, [this]() {
				m_navSawTarget = false;
				PlaceLowCover(NavBoxCoverPosition);
				// 箱を置いた後のメッシュで経路を引かせる（いつもは描く前に気づいて作り直す）。
				Game::Manager::NavigationManager::Instance().RebuildIfChanged();
				PlacePlayer(NavBoxPlayerPosition, false);
				m_targets.PlayerControl->SetScriptedInput(0.0f, 0.0f, false, true);
				PlaceEnemy(EnemyB, NavBoxEnemyPosition, FaceForward, false);
				m_targets.Enemies[EnemyB].Controller->ReceiveAlert(NavBoxPlayerPosition);
			} });
			// 歩き方（企画書「警備兵の連携」の間隔、「見た目（初版の値）」の歩き方）。
			// EnemyAとEnemyBを60離して並べ、視界を切って、同じ物音（北へ200）へ捜索しに行かせる。
			m_cases.push_back({ "2体を同じ地点へ向かわせても、体が重ならない（間が29以上あく）", CaseKind::EnemySeparation, [this]() {
				PlaceEnemy(EnemyA, SeparationEnemyAPosition, FaceForward, false);
				PlaceEnemy(EnemyB, SeparationEnemyBPosition, FaceForward, false);
				m_targets.Enemies[EnemyA].Vision->SetTarget(nullptr);
				m_targets.Enemies[EnemyB].Vision->SetTarget(nullptr);
				PlacePlayer(Engine::Vector3(100.0f, 0.0f, 550.0f), false);
				m_targets.PlayerControl->SetScriptedInput(0.0f, 0.0f, false, true);
				m_noisePosition = SeparationNoisePosition;
				Game::Manager::NoiseManager::Instance().Emit(m_noisePosition, NavNoiseRadius);
			} });
			// EnemyBを北向きに置き、視界を切って、まっすぐ北の物音へ歩かせる。
			m_cases.push_back({ "歩き出しは加速し、行き先の手前で減速して、行き先を行き過ぎずに止まる", CaseKind::EnemyArriveEase, [this]() {
				PlaceEnemy(EnemyB, EaseEnemyPosition, FaceForward, false);
				m_targets.Enemies[EnemyB].Vision->SetTarget(nullptr);
				PlacePlayer(NavPlayerAwayPosition, false);
				m_targets.PlayerControl->SetScriptedInput(0.0f, 0.0f, false, true);
				m_noisePosition = EaseNoisePosition;
				Game::Manager::NoiseManager::Instance().Emit(m_noisePosition, NavNoiseRadius);
			} });
			// 壁の向こうの物音の項目と同じ配置で、角での進む向きの変わり方と、通れない所にいないかを見る。
			m_cases.push_back({ "壁を回り込む時、角で進む向きが急に変わらず（丸く回り）、通れない所へ入らない", CaseKind::EnemyCornerRound, [this]() {
				m_navMaxDetour = 0.0f;
				PlaceEnemy(EnemyB, NavWallSouthPoint, FaceForward, false);
				m_targets.Enemies[EnemyB].Vision->SetTarget(nullptr);
				PlacePlayer(NavPlayerAwayPosition, false);
				m_targets.PlayerControl->SetScriptedInput(0.0f, 0.0f, false, true);
				m_noisePosition = NavWallNorthPoint;
				Game::Manager::NoiseManager::Instance().Emit(m_noisePosition, NavNoiseRadius);
			} });
			// EnemyBを動かしてPlayerを見つけさせ、戦闘態勢になったら北へ2秒走る。
			m_cases.push_back({ "戦闘態勢の鬼に追われても走れば引き離せる", CaseKind::ChaseEscape, [this]() {
				PlaceEnemy(EnemyB, Engine::Vector3(300.0f, 0.0f, 150.0f), FaceForward, false);
				PlacePlayer(Engine::Vector3(300.0f, 0.0f, 300.0f), false);
			} });
			m_cases.push_back({ "自己検証の間、音を一度も鳴らしていない", CaseKind::MuteCheck, nullptr });
		}

		//----------------------------------------------------------------------------
		//! 今の項目を始める。前の項目の後始末をしてから配置し、記録を初めに戻す。
		//! @detail Playerは体力を最大に戻して無敵から始める。計算だけの項目などを除き、Enemyの調整値・状態・視界も初めに戻す。
		//! 配置の後で、経路のメッシュを置き方に合わせる。
		//----------------------------------------------------------------------------
		void SelfTest::StartCase()
		{
			Case& current = m_cases[m_caseIndex];
			// 前の項目で隠れたままなら、先に出しておく。
			if (m_targets.Hiding->IsHidden()) {
				m_targets.Hiding->RequestToggle();
			}
			m_targets.PlayerControl->ClearScriptedInput();
			// しゃがみのボタンを離し、伏せたまま・伏せる途中なら立たせておく（姿勢は配置で決め直す）。
			m_targets.PlayerControl->SetScriptedCrouchButton(false);
			if (m_targets.PlayerControl->IsProne() || m_targets.PlayerControl->IsChangingPosture()) {
				m_targets.PlayerControl->SetCrouching(false);
			}
			// 前の項目でカバーしたままなら抜けておく（姿勢は配置で決め直す）。
			m_targets.PlayerControl->ExitCover();
			// 麻酔銃は構えを解き、弾数と間隔を戻す。
			m_targets.Tranquilizer->ClearScriptedAim();
			m_targets.Tranquilizer->SetAmmo(m_targets.Tranquilizer->GetMaxAmmo());
			m_targets.Tranquilizer->ResetCooldown();
			// 体力は最大へ戻し、ダメージを受けない状態から始める（Enemyの動きを見る項目で、Playerが倒れて決着しないように。
			// 体力・銃の項目は、配置の中で無敵を解く）。
			m_targets.Health->ResetHealth();
			m_targets.Health->SetInvulnerable(true);
			m_healthMark = 0.0f;
			for (float& gain : m_healthGains) {
				gain = 0.0f;
			}
			if (current.Kind != CaseKind::MuteCheck && current.Kind != CaseKind::BehaviorTreeSwitch &&
				current.Kind != CaseKind::CalloutDelivery && current.Kind != CaseKind::MemoryUncertainty &&
				current.Kind != CaseKind::SoundAsset && current.Kind != CaseKind::LightCulling &&
				current.Kind != CaseKind::OverlayImages) {
				// 項目が変えたEnemyの調整値（速さ・伝える半径）を、最初に読んだ値へ戻す。
				if (m_enemyDefaults.empty()) {
					for (const EnemyRefs& enemy : m_targets.Enemies) {
						m_enemyDefaults.push_back({ enemy.Controller->GetPatrolSpeed(), enemy.Controller->GetChaseSpeed(),
							enemy.Controller->GetAlertRadius(), enemy.Controller->GetHoldDistance() });
					}
				}
				for (std::size_t i = 0; i < m_targets.Enemies.size(); ++i) {
					EnemyController* controller = m_targets.Enemies[i].Controller;
					controller->SetPatrolSpeed(m_enemyDefaults[i].PatrolSpeed);
					controller->SetChaseSpeed(m_enemyDefaults[i].ChaseSpeed);
					controller->SetAlertRadius(m_enemyDefaults[i].AlertRadius);
					controller->SetTacticsEnabled(true, true);
					// 見失った後に確かめる役を1人にする（既定）。使わない項目は、配置の中で切る。
					controller->SetSingleInvestigatorEnabled(true);
					// 物陰で撃ち合うのは、物陰の項目だけ（ほかの項目は、止まって撃つ前提で作ってある）。
					controller->SetCoverEnabled(false);
					// 射程は0にして、撃たずに体が触れる手前まで詰めるEnemyにする（状態の移り変わり・追い方・経路を見る項目が、
					// 射撃の距離や狙いに左右されないように）。銃の項目は、配置の中で射程を戻す（UseGun）。
					controller->SetHoldDistance(0.0f);
					m_targets.Enemies[i].Gun->ResetState();
				}
				m_gun = GunRecord{};
				// 眠っているEnemyは起こし、状態も巡回へ戻してから配置する（前の項目の捜索・戦闘態勢を持ち越さない）。
				for (const EnemyRefs& enemy : m_targets.Enemies) {
					enemy.Controller->ResetState();
				}
				ParkEnemies();
				HideLowCover();
				ResetAllVisibility();
				// 視界を切った項目の後でも、EnemyはPlayerを見る状態へ戻す。
				for (const EnemyRefs& enemy : m_targets.Enemies) {
					enemy.Vision->SetTarget(m_targets.Player);
				}
			}
			// 前の項目で出た物音（足音など）とEnemyの声を、次の項目へ持ち越さない。
			Game::Manager::NoiseManager::Instance().Clear();
			Game::Manager::CalloutManager::Instance().Clear();
			// 配置の中で出入りの結果を記録する項目があるので、配置より前に消しておく。
			m_toggleResult = false;
			m_caseFrames = 0;
			m_caseMaxDeltaTime = 0.0f;
			if (current.Setup) {
				current.Setup();
			}
			// 箱を置いた・片付けた後は、経路のメッシュをその置き方に合わせる。ふだんは描く前（Game::GatherRenderLists）に気づいて
			// 作り直すが、窓が最小化されている間は描かないので、作り直す時機が走らせるたびに変わり、結果が揺れていた（「走れば引き離せる」）。
			Game::Manager::NavigationManager::Instance().RebuildIfChanged();
			m_startPosition = m_targets.Player->GetPosition();
			m_startStepCount = m_targets.Footsteps->GetStepCount();
			m_startFootContacts = m_targets.PlayerFigure ? m_targets.PlayerFigure->GetFootContactCount() : 0;
			m_soundMarks[0] = m_soundMarks[1] = 0;
			m_soundTimes[0] = m_soundTimes[1] = -1.0f;
			m_startPlayRequests = Engine::Manager::AudioManager::Instance().GetPlayRequestCount();
			m_startPlayed = Engine::Manager::AudioManager::Instance().GetPlayedCount();
			m_startEnemySteps = CountEnemySteps();
			m_minimumDistance = 1.0e9f;
			m_sawChase = false;
			m_enemySawCaution = false;
			m_enemySawSearch = false;
			m_enemySawDiscovered = false;
			m_enemyLevelsOk = true;
			m_enemyMarkTime = 0.0f;
			m_enemyMinimumVisibility = 1.0e9f;
			m_lookTurn = LookTurnRecord{};
			m_steer = SteerRecord{};
			for (std::vector<FootSample>& samples : m_footSamples) {
				samples.clear();
			}
			m_turnStartYaw = 0.0f;
			m_turnElapsed = -1.0f;
			m_turnClipFrames = 0;
			m_turnMeasuredFrames = 0;
			for (float& duration : m_enemyDurations) {
				duration = 0.0f;
			}
			m_startShotCount = m_targets.Tranquilizer->GetShotCount();
			m_maximumAwareness = 0.0f;
			m_shotTime = 0.0f;
			m_note.clear();
			m_caseTime = 0.0f;
			m_phase = 0;
			m_phaseTime = 0.0f;
			m_isToggleInUpdateRequested = false;
			m_recordedDistance = 0.0f;
			m_isMotionMeasuring = false;
			m_motionTravelled = 0.0f;
			m_motionMaxAngle = 0.0f;
			m_isMotionOk = true;
			m_isCaseStarted = true;
		}

		//----------------------------------------------------------------------------
		//! 今の項目を1フレーム進め、合否が決まれば項目を終える。
		//! @detail 項目の種類（CaseKind）ごとに、段階（m_phase）を進めながら測り、結果をFinishCaseへ渡す。
		//----------------------------------------------------------------------------
		void SelfTest::UpdateCase(float deltaTime)
		{
			const Case& current = m_cases[m_caseIndex];
			EnemyVision* vision = m_targets.Enemies[EnemyB].Vision;
			switch (current.Kind) {
			case CaseKind::Fill: {
				const float distance = GetEnemyDistance(EnemyB);
				const float expected = ExpectedFillSeconds(distance);
				if (vision->GetVisibility() >= Game::Component::EnemyVision::MaxVisibility) {
					const bool passed = std::abs(m_caseTime - expected) <= FillTolerance;
					FinishCase(passed, Format("0から100まで %.3f 秒（期待 %.3f 秒、距離 %.1f）",
						m_caseTime, expected, distance));
				}
				else if (m_caseTime > expected + 1.0f) {
					FinishCase(false, Format("%.1f 秒で100にならない（視認係数 %.1f、期待 %.3f 秒）",
						m_caseTime, vision->GetVisibility(), expected));
				}
				break;
			}
			case CaseKind::NoFill:
				if (vision->GetVisibility() > 0.0f) {
					FinishCase(false, Format("%.3f 秒で視認係数が上がり始めた（%.3f）", m_caseTime, vision->GetVisibility()));
				}
				else if (m_caseTime >= NoFillSeconds) {
					FinishCase(true, Format("%.1f 秒間、視認係数 0 のまま", m_caseTime));
				}
				break;
			case CaseKind::Speed:
				if (m_caseTime >= SpeedMeasureSeconds) {
					const float speed = HorizontalDistance(m_targets.Player->GetPosition(), m_startPosition) / m_caseTime;
					FinishCase(std::abs(speed - current.Expected) <= current.Tolerance,
						Format("毎秒 %.1f（期待 %.1f ± %.1f）", speed, current.Expected, current.Tolerance));
				}
				break;
			case CaseKind::HealthRegenStill: {
				PlayerHealth* health = m_targets.Health;
				if (m_phase == 0) {
					// 配置の次のフレームから測る（配置でPlayerを置き直したフレームは、動いた速さを0として扱う）。
					m_healthMark = health->GetHealth();
					m_phase = 1;
					m_phaseTime = 0.0f;
					break;
				}
				m_phaseTime += deltaTime;
				if (m_phaseTime >= HealthMeasureSeconds) {
					const float gain = health->GetHealth() - m_healthMark;
					const float expected = health->ComputeRegenRate(0.0f) * m_phaseTime;
					FinishCase(std::abs(gain - expected) <= expected * HealthRateTolerance + HealthGainSlack && expected > 0.0f,
						Format("%.2f 秒で %.2f 戻った（期待 %.2f）", m_phaseTime, gain, expected));
				}
				break;
			}
			case CaseKind::HealthRegenMoving: {
				PlayerHealth* health = m_targets.Health;
				PlayerController* control = m_targets.PlayerControl;
				m_phaseTime += deltaTime;
				// 偶数の段階は、速さが変わり終わるのを待つ（歩き出し・走り出し・置き直しの直後）。奇数の段階で、戻った量を測る。
				if (m_phase % 2 == 0) {
					if (m_phaseTime >= HealthSettleSeconds) {
						m_healthMark = health->GetHealth();
						++m_phase;
						m_phaseTime = 0.0f;
					}
					break;
				}
				if (m_phaseTime < HealthMeasureSeconds) {
					break;
				}
				m_healthGains[m_phase / 2] = (health->GetHealth() - m_healthMark) / m_phaseTime;
				if (m_phase == 1) {
					// 歩いた。次は同じ向きへ走る。
					control->SetScriptedInput(1.0f, 0.0f, true, true);
				}
				else if (m_phase == 3) {
					// 走った。次は北の外壁へ走り込ませる（位置は止まったまま、入力は走り）。
					PlacePlayer(Engine::Vector3(300.0f, 0.0f, 650.0f), false);
				}
				else {
					const float still = health->ComputeRegenRate(0.0f);
					const float walk = health->ComputeRegenRate(control->GetMoveSpeed());
					const float run = health->ComputeRegenRate(control->GetRunSpeed());
					const auto isNear = [](float actual, float expected) {
						return std::abs(actual - expected) <= expected * HealthRateTolerance + HealthGainSlack;
					};
					const bool passed = still > walk && walk > run && run < still * 0.2f &&
						isNear(m_healthGains[0], walk) && isNear(m_healthGains[1], run) && isNear(m_healthGains[2], run);
					FinishCase(passed, Format("1秒で戻る量：歩き %.2f・走り %.2f・壁へ走り込む %.2f", m_healthGains[0], m_healthGains[1], m_healthGains[2]) +
						Format("（期待：歩き %.2f・走り %.2f、止まると %.2f）", walk, run, still));
					break;
				}
				++m_phase;
				m_phaseTime = 0.0f;
				break;
			}
			case CaseKind::DamageScreen: {
				PlayerHealth* health = m_targets.Health;
				PlayerDamageScreen* screen = m_targets.DamageScreen;
				if (m_phase == 0) {
					m_startShotCount = screen->GetHitSoundCount();
					health->ApplyDamage(health->GetMaxHealth() * ScreenTestDamageRatio, HealthTestSource);
					m_phase = 1;
					m_phaseTime = 0.0f;
					break;
				}
				m_phaseTime += deltaTime;
				if (m_phase == 1) {
					// 撃たれた次のフレーム：赤く光り、撃たれた音を1回鳴らそうとした。
					m_recordedDistance = screen->GetFlash();
					m_requestShotCount = screen->GetHitSoundCount() - m_startShotCount;
					m_phase = 2;
					break;
				}
				if (m_phase == 2) {
					if (m_phaseTime >= ScreenSettleSeconds) {
						// 縁の赤みが落ち着いた（撃たれた直後なので、体力はまだ戻っていない）。光は消えている。
						m_healthMark = screen->GetDamageAmount();
						m_healthGains[0] = screen->ComputeDamageTarget(health->GetRatio());
						m_healthGains[1] = screen->GetFlash();
						health->ResetHealth();
						m_phase = 3;
						m_phaseTime = 0.0f;
					}
					break;
				}
				if (m_phaseTime >= ScreenSettleSeconds) {
					const float cleared = screen->GetDamageAmount();
					const bool flashed = m_recordedDistance > 0.3f && m_healthGains[1] <= 0.001f;
					const bool amountOk = m_healthGains[0] > 0.3f && std::abs(m_healthMark - m_healthGains[0]) <= ScreenAmountTolerance;
					FinishCase(flashed && amountOk && m_requestShotCount == 1 && cleared <= ScreenAmountTolerance,
						Format("撃たれた瞬間の光 %.2f（後で %.2f）、縁の赤みの広がり %.2f", m_recordedDistance, m_healthGains[1], m_healthMark) +
						Format("（期待 %.2f）、体力を戻した後 %.2f、撃たれた音 %.0f 回", m_healthGains[0], cleared, static_cast<double>(m_requestShotCount)));
				}
				break;
			}
			case CaseKind::GunBurst: {
				const EnemyRefs& enemy = m_targets.Enemies[EnemyB];
				EnemyGun* gun = enemy.Gun;
				const std::uint32_t magazineSize = static_cast<std::uint32_t>(gun->GetMagazineSize());
				if (m_phase == 0) {
					// 数えるのは、最初の弾倉の分だけ（替え終わると、すぐ次の連射を始める）。
					TrackGunShots(*gun);
					if (gun->GetShotCount() >= magazineSize) {
						// 弾倉を撃ち切った。替え始めているはず。
						m_note = gun->IsReloading() ? "" : "撃ち切っても弾倉を替え始めない。";
						m_recordedDistance = enemy.Controller->GetMoveSpeed();
						// 弾倉を外す音・入れる音を鳴らした時刻を、ここから測る。
						m_soundMarks[0] = gun->GetMagazineOutSoundCount();
						m_soundMarks[1] = gun->GetMagazineInSoundCount();
						m_soundTimes[0] = m_soundTimes[1] = -1.0f;
						m_phase = 1;
						m_phaseTime = 0.0f;
					}
					else if (m_caseTime >= GunTimeout) {
						FinishCase(false, Format("%.1f 秒で %.0f 発しか撃たない", m_caseTime, static_cast<double>(gun->GetShotCount())) +
							(enemy.Controller->IsAiming() ? "（構えている）" : "（構えていない）"));
					}
					break;
				}
				m_phaseTime += deltaTime;
				if (m_soundTimes[0] < 0.0f && gun->GetMagazineOutSoundCount() > m_soundMarks[0]) {
					m_soundTimes[0] = m_phaseTime;
				}
				if (m_soundTimes[1] < 0.0f && gun->GetMagazineInSoundCount() > m_soundMarks[1]) {
					m_soundTimes[1] = m_phaseTime;
				}
				if (!gun->IsReloading()) {
					// 弾倉の音は、弾倉を替えるモーションで左手が弾倉を抜く時・入れる時（替える秒数に対する割合）に、1回ずつ鳴らす。
					const float outExpected = gun->GetMagazineOutRatio() * gun->GetReloadSeconds();
					const float inExpected = gun->GetMagazineInRatio() * gun->GetReloadSeconds();
					const bool magazineSoundOk =
						gun->GetMagazineOutSoundCount() == m_soundMarks[0] + 1 && gun->GetMagazineInSoundCount() == m_soundMarks[1] + 1 &&
						std::abs(m_soundTimes[0] - outExpected) <= GunTimingTolerance &&
						std::abs(m_soundTimes[1] - inExpected) <= GunTimingTolerance &&
						outExpected > 0.0f && inExpected > outExpected;
					const int burst = gun->GetBurstCount();
					const float burstSeconds = static_cast<float>(burst - 1) * gun->GetShotInterval();
					const float bursts = static_cast<float>(magazineSize) / static_cast<float>(burst);
					const float expectedSpan = (bursts - 1.0f) * (burstSeconds + gun->GetBurstPause()) + burstSeconds;
					const float span = m_gun.LastShotTime - m_gun.FirstShotTime;
					const float hits = static_cast<float>(gun->GetHitCount());
					const bool spanOk = std::abs(span - expectedSpan) <= GunTimingTolerance;
					const bool reloadOk = std::abs(m_phaseTime - gun->GetReloadSeconds()) <= GunTimingTolerance;
					const bool hitsOk = std::abs(hits - m_gun.QualitySum) <= GunHitTolerance && hits >= 1.0f;
					const bool damageVaries = m_gun.MaxDamage - m_gun.MinDamage > 0.5f && m_gun.MinDamage > 0.0f;
					const bool stood = m_recordedDistance <= 0.01f && gun->GetMagazine() >= gun->GetMagazineSize() - burst;
					const bool surfaceOk = m_gun.SurfaceHits > 0 && m_gun.BadNormals == 0;
					FinishCase(m_note.empty() && spanOk && reloadOk && hitsOk && damageVaries && stood && surfaceOk && magazineSoundOk,
						Format("%.0f 発を %.2f 秒で撃った（期待 %.2f 秒）", static_cast<double>(magazineSize), span, expectedSpan) +
						Format("、弾倉の交換 %.2f 秒（期待 %.2f 秒）、当たり %.0f 発", m_phaseTime, gun->GetReloadSeconds(), hits) +
						Format("、弾倉を外す音 %.2f 秒・入れる音 %.2f 秒", m_soundTimes[0], m_soundTimes[1]) +
						Format("（期待 %.2f 秒・%.2f 秒）", outExpected, inExpected) +
						Format("（狙いの良さの合計 %.2f）、ダメージ %.1f〜%.1f", m_gun.QualitySum, m_gun.MinDamage, m_gun.MaxDamage) + m_note +
						(stood ? "" : "、止まっていないか弾倉が戻っていない") +
						Format("、外れて壁・床に当たった %.0f 発（面の向きがおかしい %.0f）", m_gun.SurfaceHits, m_gun.BadNormals));
				}
				else if (m_phaseTime >= gun->GetReloadSeconds() + 2.0f) {
					FinishCase(false, Format("%.1f 秒たっても弾倉を替え終わらない", m_phaseTime));
				}
				break;
			}
			case CaseKind::GunFarCrouch: {
				EnemyGun* gun = m_targets.Enemies[EnemyB].Gun;
				TrackGunShots(*gun);
				if (gun->GetShotCount() >= GunFarShots) {
					const float shots = static_cast<float>(gun->GetShotCount());
					const float average = m_gun.QualitySum / shots;
					const float hits = static_cast<float>(gun->GetHitCount());
					FinishCase(average <= GunFarMaxQuality && average > 0.0f && std::abs(hits - m_gun.QualitySum) <= GunHitTolerance,
						Format("%.0f 発のうち当たり %.0f 発、狙いの良さの平均 %.2f", shots, hits, average) +
						Format("（%.2f 以下で合格。距離 %.0f）", GunFarMaxQuality, GetEnemyDistance(EnemyB)));
				}
				else if (m_caseTime >= GunTimeout) {
					FinishCase(false, Format("%.1f 秒で %.0f 発しか撃たない", m_caseTime, static_cast<double>(gun->GetShotCount())));
				}
				break;
			}
			case CaseKind::GunCoverAim: {
				// 配置の次のフレームから順に、しゃがみ → 立ち → 物陰なし、で狙える点を調べる（姿勢は、次のフレームの視界から効く）。
				Engine::Vector3 point;
				bool headOnly = false;
				const bool canAim = vision->FindAimPoint(point, headOnly);
				if (m_phase == 0) {
					m_note = canAim ? "しゃがんでいるのに狙えた。" : "";
					m_targets.PlayerControl->SetCrouching(false);
					m_phase = 1;
				}
				else if (m_phase == 1) {
					if (!canAim || !headOnly) {
						m_note += canAim ? "立った時に、頭だけでなく胴を狙えた。" : "立っても狙えない。";
					}
					m_recordedDistance = point.y;
					HideLowCover();
					m_phase = 2;
				}
				else {
					if (!canAim || headOnly) {
						m_note += canAim ? "物陰が無いのに、頭だけ狙った。" : "物陰が無いのに狙えない。";
					}
					FinishCase(m_note.empty(), m_note.empty()
						? Format("しゃがむと狙えない、立つと頭（高さ %.0f）だけ、物陰が無ければ胴（高さ %.0f）", m_recordedDistance, point.y)
						: m_note);
				}
				break;
			}
			case CaseKind::GunAllyInLine:
			case CaseKind::GunAllyBeyond: {
				EnemyGun* gun = m_targets.Enemies[EnemyB].Gun;
				if (m_phase == 0) {
					if (gun->GetShotCount() > 0) {
						FinishCase(false, Format("仲間が射線にいるのに、%.2f 秒で撃った", m_caseTime));
					}
					else if (m_caseTime >= GunAllyWatchSeconds) {
						if (gun->GetHeldForAllyCount() == 0) {
							FinishCase(false, Format("%.1f 秒たっても、撃とうとしていない", m_caseTime) +
								(m_targets.Enemies[EnemyB].Controller->IsReadyToFire() ? "（構えて向いている）" : "（構えていない）"));
							break;
						}
						m_startShotCount = gun->GetHeldForAllyCount();
						// 仲間をどかす。
						PlaceEnemy(EnemyA, Engine::Vector3(600.0f, 0.0f, 0.0f), FaceRight, true);
						m_phase = 1;
						m_phaseTime = 0.0f;
					}
					break;
				}
				m_phaseTime += deltaTime;
				if (gun->GetShotCount() > 0) {
					FinishCase(true, Format("仲間が射線にいる %.1f 秒間は撃たず（見送り %.0f 回）、", GunAllyWatchSeconds, static_cast<double>(m_startShotCount)) +
						Format("どいて %.2f 秒で撃った", m_phaseTime));
				}
				else if (m_phaseTime >= GunAllyClearTimeout) {
					FinishCase(false, Format("仲間がどいても、%.1f 秒撃たない", m_phaseTime));
				}
				break;
			}
			case CaseKind::GunNoise: {
				EnemyGun* gun = m_targets.Enemies[EnemyB].Gun;
				EnemyController* listener = m_targets.Enemies[EnemyA].Controller;
				if (m_phase == 0) {
					if (listener->GetState() != EnemyController::State::Patrol) {
						FinishCase(false, "銃声の前に、仲間が巡回でなくなった");
					}
					else if (gun->GetShotCount() > 0) {
						m_phase = 1;
						m_phaseTime = 0.0f;
					}
					else if (m_caseTime >= GunTimeout) {
						FinishCase(false, Format("%.1f 秒たっても撃たない", m_caseTime));
					}
					break;
				}
				m_phaseTime += deltaTime;
				if (listener->GetState() == EnemyController::State::Search) {
					const float gap = HorizontalDistance(listener->GetKnownPosition(), GunShooterPosition);
					FinishCase(gap <= 1.0f, Format("銃声から %.2f 秒で捜索になった（調べる先と、撃った警備兵の位置のずれ %.1f）", m_phaseTime, gap) +
						Format("。距離 %.0f、銃声の届く半径 %.0f", HorizontalDistance(GunListenerPosition, GunShooterPosition), gun->GetGunshotNoiseRadius()));
				}
				else if (m_phaseTime >= GunNoiseReactTimeout) {
					FinishCase(false, Format("銃声から %.1f 秒たっても、仲間が捜索にならない", m_phaseTime));
				}
				break;
			}
			case CaseKind::HideSeenShot: {
				PlayerHealth* health = m_targets.Health;
				EnemyGun* gun = m_targets.Enemies[EnemyB].Gun;
				if (m_phase == 0) {
					if (vision->CanSeeTarget()) {
						// 見えている状態で隠れる。
						m_targets.Hiding->RequestToggle();
						if (!m_targets.Hiding->IsHidden() || !m_targets.Hiding->IsExposed()) {
							FinishCase(false, "見られた状態で隠れられなかった");
							break;
						}
						m_phase = 1;
						m_phaseTime = 0.0f;
					}
					else if (m_caseTime >= SeenEnteringTimeout) {
						FinishCase(false, Format("%.2f 秒たっても鬼に見えない", m_caseTime));
					}
					break;
				}
				m_phaseTime += deltaTime;
				if (health->GetHealth() < health->GetMaxHealth()) {
					const bool stillHidden = m_targets.Hiding->IsHidden();
					FinishCase(stillHidden && gun->GetHitCount() > 0,
						Format("隠れて %.2f 秒で撃たれた（%.0f 発目。体力 %.1f）", m_phaseTime, static_cast<double>(gun->GetShotCount()), health->GetHealth()) +
						(stillHidden ? "、隠れたまま" : "、隠れ場所から出ていた"));
					health->SetInvulnerable(true);
					if (m_targets.Stage->IsFinished()) {
						m_targets.Stage->ResetResult();
					}
				}
				else if (m_phaseTime >= HideSeenShotTimeout) {
					FinishCase(false, Format("%.1f 秒たっても撃たれない（撃った数 %.0f）", m_phaseTime, static_cast<double>(gun->GetShotCount())) +
						(m_targets.Enemies[EnemyB].Controller->IsAiming() ? "（構えている）" : "（構えていない）"));
				}
				break;
			}
			case CaseKind::HealthRegenDelay: {
				PlayerHealth* health = m_targets.Health;
				if (m_phase == 0) {
					// 無敵の間は減らない。解くと減り、撃った位置と回数が残る。
					const std::uint32_t countBefore = health->GetLastDamage().Count;
					const bool ignored = !health->ApplyDamage(HealthTestDamage, HealthTestSource) && health->GetHealth() == health->GetMaxHealth();
					health->SetInvulnerable(false);
					const bool applied = health->ApplyDamage(HealthTestDamage, HealthTestSource);
					m_healthMark = health->GetHealth();
					const PlayerHealth::Damage& damage = health->GetLastDamage();
					if (!ignored || !applied || std::abs(health->GetMaxHealth() - m_healthMark - HealthTestDamage) > 0.001f ||
						damage.Count != countBefore + 1 || std::abs(damage.Amount - HealthTestDamage) > 0.001f ||
						HorizontalDistance(damage.Source, HealthTestSource) > 0.001f || !health->IsRegenDelayed()) {
						FinishCase(false, Format("撃たれた直後の体力 %.2f（期待 %.2f）", m_healthMark, health->GetMaxHealth() - HealthTestDamage) +
							(ignored ? "" : "、無敵の間に減った") + (applied ? "" : "、無敵を解いても減らない"));
						break;
					}
					m_recordedDistance = health->ComputeRegenRate(0.0f);
					m_phase = 1;
					m_phaseTime = 0.0f;
					break;
				}
				m_phaseTime += deltaTime;
				// 戻り始めるまでの秒数は、撃たれたフレームの次から数えて、ちょうど過ぎたフレームに分かる。
				if (m_phase == 1) {
					if (health->GetHealth() > m_healthMark + 0.0001f || !health->IsRegenDelayed()) {
						m_enemyMarkTime = m_phaseTime;
						m_phase = 2;
						m_phaseTime = 0.0f;
						m_healthMark = health->GetHealth();
					}
					else if (m_phaseTime > HealthDelayTimeout) {
						FinishCase(false, Format("%.1f 秒たっても戻り始めない", m_phaseTime));
					}
					break;
				}
				if (m_phaseTime >= HealthMeasureSeconds) {
					const float gain = health->GetHealth() - m_healthMark;
					const float expected = m_recordedDistance * m_phaseTime;
					const bool delayOk = std::abs(m_enemyMarkTime - SpecHealthRegenDelay) <= HealthDelayTolerance;
					FinishCase(delayOk && std::abs(gain - expected) <= expected * HealthRateTolerance + HealthGainSlack,
						Format("戻り始めるまで %.2f 秒（期待 %.2f 秒）、その後 %.2f 秒で", m_enemyMarkTime, SpecHealthRegenDelay, m_phaseTime) +
						Format(" %.2f 戻った（期待 %.2f）", gain, expected));
				}
				break;
			}
			case CaseKind::ChaseEscape: {
				EnemyController* enemy = m_targets.Enemies[EnemyB].Controller;
				if (m_phase == 0) {
					if (enemy->GetState() == EnemyController::State::Combat) {
						// 戦闘態勢になった時点の距離を覚えて、北へ走り出す。
						m_recordedDistance = GetEnemyDistance(EnemyB);
						m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, true, true);
						m_phase = 1;
						m_phaseTime = 0.0f;
					}
					else if (m_caseTime >= ChaseStartTimeout) {
						FinishCase(false, Format("%.1f 秒たっても戦闘態勢にならない", m_caseTime));
					}
					break;
				}
				m_phaseTime += deltaTime;
				if (m_targets.Stage->IsFinished()) {
					FinishCase(false, Format("走っている途中 %.2f 秒で決着した", m_phaseTime) +
						(m_targets.Stage->GetResult() == StageFlow::Result::Down ? "（倒れた）" : "（クリアになった）"));
				}
				else if (m_phaseTime >= EscapeRunSeconds) {
					const float distance = GetEnemyDistance(EnemyB);
					const bool stillChasing = enemy->GetState() == EnemyController::State::Combat;
					FinishCase(distance >= m_recordedDistance + EscapeMinimumGain && stillChasing,
						Format("距離 %.1f → %.1f（%.1f 秒走った）", m_recordedDistance, distance, m_phaseTime) +
						(stillChasing ? "、鬼は戦闘態勢のまま追っている" : "、鬼が戦闘態勢でなくなった"));
				}
				break;
			}
			case CaseKind::NoiseRange:
				if (m_caseTime >= NoiseCheckDelay) {
					const Engine::Vector3 position = m_targets.Player->GetPosition();
					Engine::Vector3 heard;
					const bool insideHeard = Game::Manager::NoiseManager::Instance().FindNearestAudible(
						position + Engine::Vector3(current.Expected - NoiseRangeMargin, 0.0f, 0.0f), heard);
					const bool outsideHeard = Game::Manager::NoiseManager::Instance().FindNearestAudible(
						position + Engine::Vector3(current.Expected + NoiseRangeMargin, 0.0f, 0.0f), heard);
					FinishCase(insideHeard && !outsideHeard,
						Format("距離 %.0f と %.0f で確認（足音の半径 %.1f）",
							current.Expected - NoiseRangeMargin, current.Expected + NoiseRangeMargin,
							m_targets.Footsteps->GetCurrentNoiseRadius()) +
						(insideHeard ? "、内側は聞こえる" : "、内側で聞こえない") +
						(outsideHeard ? "、外側でも聞こえる" : "、外側は聞こえない"));
				}
				break;
			case CaseKind::NoiseSilent:
				if (m_caseTime >= NoiseCheckDelay) {
					Engine::Vector3 heard;
					const bool isHeard = Game::Manager::NoiseManager::Instance().FindNearestAudible(
						m_targets.Player->GetPosition() + Engine::Vector3(NoiseRangeMargin, 0.0f, 0.0f), heard);
					const std::uint64_t steps = m_targets.Footsteps->GetStepCount() - m_startStepCount;
					FinishCase(!isHeard && steps == 0,
						Format("足音を鳴らそうとした回数 %.0f", static_cast<double>(steps)) +
						(isHeard ? "、すぐ横で物音が聞こえる" : "、すぐ横でも物音は聞こえない"));
				}
				break;
			case CaseKind::CrouchStep:
				if (m_caseTime >= StepMeasureSeconds) {
					Engine::Vector3 heard;
					const bool isHeard = Game::Manager::NoiseManager::Instance().FindNearestAudible(
						m_targets.Player->GetPosition() + Engine::Vector3(NoiseRangeMargin, 0.0f, 0.0f), heard);
					const std::uint64_t steps = m_targets.Footsteps->GetStepCount() - m_startStepCount;
					const float volume = m_targets.Footsteps->GetLastStepVolume();
					const std::uint64_t played =
						Engine::Manager::AudioManager::Instance().GetPlayedCount() - m_startPlayed;
					// 歩きの音量は、調整値の初期値（0.5）より小さければよい（正確な値は調整値で変わる）。
					FinishCase(!isHeard && steps >= 1 && volume > 0.0f && volume < 0.5f && played == 0 &&
						m_targets.Footsteps->GetCurrentNoiseRadius() <= 0.0f,
						Format("%.2f 秒で足音 %.0f 歩・大きさ %.2f", m_caseTime, static_cast<double>(steps), volume) +
						(isHeard ? "、すぐ横で物音が聞こえる" : "、すぐ横でも物音は聞こえない") +
						Format("、実際に鳴らした回数 %.0f 回", static_cast<double>(played)));
				}
				break;
			case CaseKind::StepCount:
				if (m_caseTime >= StepMeasureSeconds) {
					const std::uint64_t steps = m_targets.Footsteps->GetStepCount() - m_startStepCount;
					// Enemyの足音も同じAudioManagerへ要求するので、その分を差し引く。
					const std::uint64_t requests =
						Engine::Manager::AudioManager::Instance().GetPlayRequestCount() - m_startPlayRequests -
						(CountEnemySteps() - m_startEnemySteps);
					const std::uint64_t played =
						Engine::Manager::AudioManager::Instance().GetPlayedCount() - m_startPlayed;
					// 足音は、見た目の足が床に着いたフレームに鳴らす。足が着いた数と同じだけ、鳴らそうとしているか
					// （項目を始めた直後、動き出す前のフレームに着いた足は鳴らさないので、その1歩だけ少なくてもよい）。
					const std::uint64_t contacts = m_targets.PlayerFigure
						? m_targets.PlayerFigure->GetFootContactCount() - m_startFootContacts : 0;
					const bool contactOk = steps >= 2 && steps <= contacts && contacts - steps <= 1;
					// 1歩の間隔は、再生している進むモーションの半周（左右の足で1周）を、再生の速さで割った秒数。
					// 歩き出し（最初に足が着くまで）の分だけずれるので、1歩の差は許す。
					const Engine::GameObject* figureOwner = m_targets.PlayerFigure ? m_targets.PlayerFigure->GetOwner() : nullptr;
					const auto* animator = figureOwner ? figureOwner->GetComponent<Engine::Component::Animator>() : nullptr;
					float stepSeconds = 0.0f;
					if (animator && animator->GetClip(0) && std::abs(animator->GetSpeed(0)) > 0.0f) {
						stepSeconds = animator->GetClip(0)->GetDuration() / std::abs(animator->GetSpeed(0)) * 0.5f;
					}
					const double expected = stepSeconds > 0.0f ? m_caseTime / stepSeconds : 0.0;
					const bool countOk = contactOk && stepSeconds > 0.0f && std::abs(static_cast<double>(steps) - expected) <= 1.0;
					const bool muted = Engine::Manager::AudioManager::Instance().IsMuted();
					FinishCase(countOk && requests == steps && played == 0 && muted,
						Format("%.2f 秒で足が床に着いた %.0f 回・足音 %.0f 歩", m_caseTime, static_cast<double>(contacts), static_cast<double>(steps)) +
						Format("（モーションの1歩は %.3f 秒。その間隔なら %.1f 歩）", stepSeconds, expected) +
						Format("、再生の要求 %.0f 回・実際に鳴らした回数 %.0f 回", static_cast<double>(requests), static_cast<double>(played)) +
						(muted ? "（消音中）" : "（消音になっていない）"));
				}
				break;
			case CaseKind::EnemyStepSound: {
				const EnemyFootsteps* footsteps = m_targets.Enemies[EnemyB].Footsteps;
				const Engine::GameObject* cameraOwner = m_targets.Camera ? m_targets.Camera->GetOwner() : nullptr;
				const auto* cameraTransform = cameraOwner ? cameraOwner->GetComponent<Engine::Component::Transform>() : nullptr;
				if (!footsteps || !cameraTransform) {
					FinishCase(false, "警備兵の足音かカメラが無い");
					break;
				}
				// このフレームに鳴らしていれば、その左右を、カメラの実際の位置（Playerの後ろ）から求めた右向きと比べる。
				const std::uint64_t steps = footsteps->GetStepCount();
				if (steps != m_enemyStepsSeen) {
					m_enemyStepsSeen = steps;
					const Engine::Vector3 listener = m_targets.Player->GetPosition();
					const Engine::Vector3 toEnemy = m_targets.Enemies[EnemyB].Body->GetPosition() - listener;
					Engine::Vector3 forward = listener - cameraTransform->GetPosition();
					forward.y = 0.0f;
					const float toEnemyLength = std::sqrt(toEnemy.x * toEnemy.x + toEnemy.z * toEnemy.z);
					if (forward.LengthSquared() > 1.0f && toEnemyLength > 1.0f) {
						forward.Normalize();
						// 左手系（Xが右・Zが奥）で、前（x, z）の右は（z, -x）。
						const float expected = (toEnemy.x * forward.z - toEnemy.z * forward.x) / toEnemyLength;
						m_enemyPanMaxError = (std::max)(m_enemyPanMaxError, std::abs(footsteps->GetLastStepPan() - expected));
					}
					m_enemyPanMinAbs = (std::min)(m_enemyPanMinAbs, std::abs(footsteps->GetLastStepPan()));
					const float volume = footsteps->GetLastStepVolume();
					m_enemyVolumeOk = m_enemyVolumeOk && volume > 0.0f && volume <= 1.0f;
				}
				if (m_caseTime >= EnemyStepMeasureSeconds) {
					const std::uint64_t enemySteps = CountEnemySteps() - m_startEnemySteps;
					const std::uint64_t played =
						Engine::Manager::AudioManager::Instance().GetPlayedCount() - m_startPlayed;
					// 聞こえる距離の内か外かは、Enemyの今の位置で確かめる（内）と、聞こえる距離の少し先（外）で確かめる。
					const Engine::Vector3 enemyPosition = m_targets.Enemies[EnemyB].Body->GetPosition();
					const bool audibleNear = footsteps->IsAudibleFrom(m_targets.Player->GetPosition());
					const bool audibleFar = footsteps->IsAudibleFrom(
						enemyPosition + Engine::Vector3(footsteps->GetAudibleDistance() + 10.0f, 0.0f, 0.0f));
					const bool panOk = m_enemyPanMaxError <= EnemyStepPanTolerance;
					FinishCase(enemySteps >= 3 && panOk && m_enemyVolumeOk && audibleNear && !audibleFar && played == 0,
						Format("%.1f 秒で警備兵の足音 %.0f 歩", m_caseTime, static_cast<double>(enemySteps)) +
						Format("、左右のずれの最大 %.3f（許し %.2f）・左右の小ささの最小 %.2f", m_enemyPanMaxError, EnemyStepPanTolerance,
							m_enemyPanMinAbs) +
						(m_enemyVolumeOk ? "、大きさは0～1" : "、大きさが0～1の外") +
						(audibleNear ? "、主人公から聞こえる" : "、主人公から聞こえない") +
						(audibleFar ? "・距離の外でも聞こえる" : "・距離の外では聞こえない") +
						Format("、実際に鳴らした回数 %.0f 回", static_cast<double>(played)));
				}
				break;
			}
			case CaseKind::Investigate: {
				EnemyController* enemy = m_targets.Enemies[EnemyB].Controller;
				const float distance = HorizontalDistance(m_targets.Enemies[EnemyB].Body->GetPosition(), m_noisePosition);
				m_minimumDistance = (std::min)(m_minimumDistance, distance);	// 捜索の間も含めた最小（参考）
				const EnemyController::State state = enemy->GetState();
				const EnemyController::SearchReport& report = enemy->GetLastSearchReport();
				// 音の地点へ向かっている間（着く前）だけを測る。
				if (state == EnemyController::State::Search && !report.HasValue) {
					m_investigateMinimum = (std::min)(m_investigateMinimum, distance);
				}
				// 失敗した時に原因を追えるよう、調べ終えた理由と、項目を始めた時のEnemyの状態・遅いフレームを結果に残す。
				const auto details = [this]() {
					return Format("（調べている間に最も近づいた距離 %.1f", m_investigateMinimum) +
						Format("、調べ終えた時の距離 %.1f", m_investigateEndDistance) +
						(m_investigateArrived ? "・着いた" : "・阻まれた") +
						Format("、行き先と音の地点のずれ %.1f", m_investigateTargetGap) +
						Format("、行き先を変えた回数 %.0f", static_cast<double>(m_investigateRetargets)) +
						Format("、捜索も含めた最小 %.1f", m_minimumDistance) +
						Format("、始めた時の鬼の状態 %.0f", static_cast<double>(m_investigateStartState)) +
						Format("、%.0f フレーム", static_cast<double>(m_caseFrames)) +
						Format("・最長 %.3f 秒）", m_caseMaxDeltaTime);
				};
				// 段階0: 捜索を始める → 段階1: 音の地点に着いて見回す → 段階2: 警戒を経て巡回へ戻る。
				if (m_phase == 0 && state == EnemyController::State::Search) {
					m_phase = 1;
					m_recordedDistance = m_caseTime;	// 捜索を始めるまでの秒数
				}
				else if (m_phase == 1 && report.HasValue) {
					m_phase = 2;
					m_phaseTime = m_caseTime;			// 向かい終えた時刻
					// 着いて見回し始めたのか、阻まれたのか。行き先は鳴らした音の地点のままだったか。
					m_investigateArrived = report.HasValue && report.Arrived;
					m_investigateEndDistance = HorizontalDistance(report.EndPosition, m_noisePosition);
					m_investigateTargetGap = HorizontalDistance(report.Target, m_noisePosition);
					m_investigateRetargets = report.Retargets;
				}
				else if (m_phase == 2 && state == EnemyController::State::Patrol) {
					// 合格は「音の地点へ歩いて着いた」時だけ。捜索で近くを通っただけでは数えない。
					const bool arrivedOk = m_investigateArrived && m_investigateTargetGap >= 0.0f &&
						m_investigateTargetGap <= 1.0f && m_investigateEndDistance <= InvestigateArriveTolerance;
					FinishCase(arrivedOk,
						Format("%.2f 秒で捜索を始め、%.1f 秒で向かい終え、", m_recordedDistance, m_phaseTime) +
						Format("%.1f 秒で巡回へ戻った。", m_caseTime) +
						Format("音の地点の %.1f まで歩いて", m_investigateEndDistance) +
						(m_investigateArrived ? "着いた" : "阻まれた") + details());
				}
				else if (m_phase == 0 && m_caseTime >= SpecHearingReactSeconds) {
					FinishCase(false, Format("%.2f 秒たっても物音に反応しない", m_caseTime) + details());
				}
				else if (m_caseTime >= InvestigateTimeout) {
					FinishCase(false, Format("%.1f 秒で終わらない（段階 %.0f）", m_caseTime, static_cast<double>(m_phase)) + details());
				}
				break;
			}
			case CaseKind::HideEnter:
				if (m_caseTime >= HideCheckDelay) {
					const bool hidden = m_targets.Hiding->IsHidden();
					const bool stopped = !m_targets.PlayerControl->IsControlEnabled();
					FinishCase(m_toggleResult && hidden && stopped,
						std::string(hidden ? "隠れた" : "隠れていない") +
						(stopped ? "、操作は止まっている" : "、操作が止まっていない") +
						(m_targets.Hiding->IsExposed() ? "、見られていた" : "、見られていない"));
				}
				break;
			case CaseKind::HideFromCover: {
				if (m_phase == 0) {
					if (m_targets.PlayerControl->IsInCover()) {
						// 次のフレームのUpdateで隠れる（PlayerHidingがEキーで隠れるのと同じ時）。
						// そのフレームのPlayerのLateUpdate（カバー）が、隠れ場所の正面へ置いた位置を戻さないことを見る。
						m_isToggleInUpdateRequested = true;
						m_phase = 1;
					}
					else if (m_caseTime >= CoverEnteredCheckSeconds + 0.5f) {
						FinishCase(false, "隠れ場所にカバーできない");
					}
					break;
				}
				m_phaseTime += deltaTime;
				if (m_phaseTime >= HideCheckDelay) {
					const float frontError = HorizontalDistance(m_targets.Player->GetPosition(), LockerFront);
					const bool hidden = m_targets.Hiding->IsHidden();
					const bool outOfCover = !m_targets.PlayerControl->IsInCover();
					FinishCase(m_toggleResult && hidden && outOfCover && frontError <= 0.5f,
						std::string(hidden ? "隠れた" : "隠れていない") +
						(outOfCover ? "、カバーを抜けた" : "、カバーのまま") +
						Format("、正面の立ち位置からのずれ %.2f", frontError));
				}
				break;
			}
			case CaseKind::HideTooFar:
				FinishCase(!m_toggleResult && !m_targets.Hiding->IsHidden(),
					Format("正面から %.0f の位置（使える距離 %.0f）で", current.Expected + HideDistanceMargin, current.Expected) +
					(m_targets.Hiding->IsHidden() ? "隠れてしまった" : "隠れられなかった"));
				break;
			case CaseKind::HideExitSeen: {
				EnemyVision* watcher = m_targets.Enemies[EnemyB].Vision;
				if (m_phase == 0) {
					if (m_caseTime >= HideWaitBeforeExit) {
						if (watcher->GetVisibility() > 0.0f) {
							FinishCase(false, Format("隠れている間に視認係数が %.1f まで上がった", watcher->GetVisibility()));
							break;
						}
						m_targets.Hiding->RequestToggle();
						const float frontError = HorizontalDistance(m_targets.Player->GetPosition(), LockerFront);
						if (m_targets.Hiding->IsHidden() || frontError > 1.0f) {
							FinishCase(false, Format("出られない、または正面に戻らない（正面からのずれ %.1f）", frontError));
							break;
						}
						m_phase = 1;
						m_phaseTime = 0.0f;
					}
					break;
				}
				m_phaseTime += deltaTime;
				const float expected = ExpectedFillSeconds(GetEnemyDistance(EnemyB));
				if (watcher->GetVisibility() >= Game::Component::EnemyVision::MaxVisibility) {
					FinishCase(std::abs(m_phaseTime - expected) <= FillTolerance + 0.02f,
						Format("隠れている %.1f 秒間は視認係数 0、出てから %.3f 秒で 100（期待 %.3f 秒）",
							HideWaitBeforeExit, m_phaseTime, expected));
				}
				else if (m_phaseTime > expected + 1.0f) {
					FinishCase(false, Format("出てから %.1f 秒たっても見つからない", m_phaseTime));
				}
				break;
			}
			case CaseKind::HideSeenEntering: {
				EnemyVision* watcher = m_targets.Enemies[EnemyB].Vision;
				if (watcher->CanSeeTarget()) {
					// 見えている状態で隠れる。
					m_targets.Hiding->RequestToggle();
					const bool hidden = m_targets.Hiding->IsHidden();
					FinishCase(hidden && watcher->GetVisibility() >= Game::Component::EnemyVision::MaxVisibility && m_targets.Hiding->IsExposed(),
						Format("鬼に見えている状態で隠れた直後の視認係数 %.1f", watcher->GetVisibility()) +
						(m_targets.Hiding->IsExposed() ? "、見られていた扱い" : "、見られていない扱い"));
				}
				else if (m_caseTime >= SeenEnteringTimeout) {
					FinishCase(false, Format("%.2f 秒たっても鬼に見えない", m_caseTime));
				}
				break;
			}
			case CaseKind::HideEnterMoment: {
				EnemyVision* watcher = m_targets.Enemies[EnemyB].Vision;
				if (m_phase == 0) {
					// EnemyがPlayerを見ている（直前のLateUpdateで見えた）フレームに、背を向けさせてすぐ隠れる。
					if (watcher->CanSeeTarget()) {
						PlaceEnemy(EnemyB, LockerWatcherPosition, FaceRight, true);
						m_targets.Hiding->RequestToggle();
						m_toggleResult = m_targets.Hiding->IsHidden() && !m_targets.Hiding->IsExposed();
						m_recordedDistance = watcher->GetVisibility();	// 背を向けた瞬間に隠れた時の視認係数
						// 出て、視認係数を0にし、背を向けたまま次へ。
						m_targets.Hiding->RequestToggle();
						watcher->ResetVisibility();
						m_phase = 1;
						m_phaseTime = 0.0f;
					}
					else if (m_caseTime >= SeenEnteringTimeout) {
						FinishCase(false, Format("%.2f 秒たっても鬼に見えない", m_caseTime));
					}
					break;
				}
				m_phaseTime += deltaTime;
				// 背を向けたEnemyに見えていない（直前のLateUpdateで見えていない）ことを確かめてから、振り向かせてすぐ隠れる。
				if (m_phaseTime >= MomentWaitSeconds && !watcher->CanSeeTarget()) {
					PlaceEnemy(EnemyB, LockerWatcherPosition, FaceLeft, true);
					m_targets.Hiding->RequestToggle();
					const bool hidden = m_targets.Hiding->IsHidden();
					const bool exposed = m_targets.Hiding->IsExposed();
					const float awareness = watcher->GetVisibility();
					FinishCase(m_toggleResult && hidden && exposed && awareness >= Game::Component::EnemyVision::MaxVisibility,
						std::string(m_toggleResult ? "見ていた鬼が背を向けた瞬間に隠れると、見られていない扱い" : "見ていた鬼が背を向けた瞬間に隠れても、見られた扱いになった") +
						Format("（視認係数 %.1f）", m_recordedDistance) +
						(exposed ? "。背を向けていた鬼が振り向いた瞬間に隠れると、見られた扱い" : "。背を向けていた鬼が振り向いた瞬間に隠れても、見られていない扱い") +
						Format("（視認係数 %.1f）", awareness));
				}
				else if (m_phaseTime >= SeenEnteringTimeout) {
					FinishCase(false, "背を向けた鬼にまだ見えている");
				}
				break;
			}
			case CaseKind::HideNotCaught: {
				EnemyController* enemy = m_targets.Enemies[EnemyB].Controller;
				m_sawChase = m_sawChase || enemy->GetState() == EnemyController::State::Combat;
				m_minimumDistance = (std::min)(m_minimumDistance, GetEnemyDistance(EnemyB));
				if (m_targets.Stage->IsFinished()) {
					FinishCase(false, Format("%.2f 秒で決着した（距離 %.1f）", m_caseTime, GetEnemyDistance(EnemyB)));
				}
				else if (m_caseTime >= NotCaughtWatchSeconds) {
					const float closeDistance = enemy->GetChaseStopDistance() + CloseApproachMargin;
					const bool reachedCloseRange = m_minimumDistance <= closeDistance;
					const bool unseen = !m_targets.Enemies[EnemyB].Vision->CanSeeTarget();
					FinishCase(m_sawChase && reachedCloseRange && unseen && m_targets.Hiding->IsHidden(),
						Format("鬼は戦闘態勢で %.1f まで近づいた（触れる手前 %.0f）が、", m_minimumDistance, closeDistance) +
						Format("%.0f 秒間見つからず、決着もしなかった", NotCaughtWatchSeconds) + (unseen ? "" : " ※見えている扱いになった") +
						(m_sawChase ? "" : " ※鬼が戦闘態勢にならなかった"));
				}
				break;
			}
			case CaseKind::GoalCorner: {
				const bool cleared = m_targets.Stage->GetResult() == StageFlow::Result::Cleared;
				if (m_phase == 0) {
					if (cleared || m_caseTime >= GoalCornerWaitSeconds) {
						m_toggleResult = cleared;	// 触れていないのにクリアになった
						if (cleared) {
							m_targets.Stage->ResetResult();
						}
						PlacePlayer(GoalCornerTouchPosition, false);
						m_targets.PlayerControl->SetScriptedInput(0.0f, 0.0f, false, true);
						m_phase = 1;
						m_phaseTime = 0.0f;
					}
					break;
				}
				m_phaseTime += deltaTime;
				if (cleared || m_phaseTime >= GoalCornerWaitSeconds) {
					FinishCase(!m_toggleResult && cleared,
						std::string(m_toggleResult ? "角の斜め外側 (44,-44) でクリアになった" : "角の斜め外側 (44,-44) ではクリアにならない") +
						(cleared ? "、触れる所 (40,-40) でクリアになった" : "、触れる所 (40,-40) でもクリアにならない"));
					// 目標地点に立ったまま決着を取り消すと、次のフレームにまたクリアになるので、先に離れた所へ移す。
					PlacePlayer(Engine::Vector3(300.0f, 0.0f, 300.0f), false);
					m_targets.Stage->ResetResult();
				}
				break;
			}
			case CaseKind::Clear: {
				if (m_phase == 0) {
					if (m_targets.Stage->GetResult() == StageFlow::Result::Cleared) {
						// 触れた瞬間の位置（Z）を覚え、クリア画面へ切り替え始めるのを待つ。
						m_recordedDistance = m_targets.Player->GetPosition().z;
						m_phase = 1;
						m_phaseTime = 0.0f;
					}
					else if (m_targets.Stage->IsFinished()) {
						FinishCase(false, "クリアではない結果で終わった");
					}
					else if (m_caseTime >= ClearTimeout) {
						FinishCase(false, Format("%.1f 秒歩いてもクリアにならない（X=%.1f, Z=%.1f）", m_caseTime,
							m_targets.Player->GetPosition().x, m_targets.Player->GetPosition().z) +
							(m_targets.Stage->HasGoal() ? "、目標地点は設定済み" : "、目標地点が設定されていない") +
							(m_targets.PlayerControl->IsControlEnabled() ? "、操作は有効" : "、操作が止まっている") +
							(m_targets.PlayerControl->IsCrouching() ? "、しゃがみ中" : ""));
					}
					break;
				}
				m_phaseTime += deltaTime;
				Engine::GameObject* owner = m_targets.Stage->GetOwner();
				const StageResultOverlay* overlay = owner ? owner->GetComponent<StageResultOverlay>() : nullptr;
				if (!overlay) {
					FinishCase(false, "結果の扱い（StageResultOverlay）が無い");
					PlacePlayer(Engine::Vector3(300.0f, 0.0f, 300.0f), false);
					m_targets.Stage->ResetResult();
					break;
				}
				if (m_phase == 1) {
					// 待つ秒数の少し手前：まだクリア画面へ切り替えていない（少し間を置く）。
					if (m_phaseTime >= overlay->GetClearDelaySeconds() - ClearSceneCheckMargin) {
						m_note = overlay->IsClearSceneRequested() ? "決めた秒数より前にクリア画面へ切り替え始めた。" : "";
						m_phase = 2;
					}
					break;
				}
				if (m_phaseTime >= overlay->GetClearDelaySeconds() + ClearSceneCheckMargin) {
					const bool requested = overlay->IsClearSceneRequested();
					const bool stopped = !m_targets.PlayerControl->IsControlEnabled();
					const bool touchOk = std::abs(m_recordedDistance - SpecGoalTouchZ) <= GoalTouchTolerance;
					FinishCase(touchOk && stopped && requested && m_note.empty(),
						Format("Z=%.1f で触れてクリア（期待 Z=%.1f）", m_recordedDistance, SpecGoalTouchZ) +
						(stopped ? "、操作は止まった" : "、操作が止まっていない") + m_note +
						(requested ? Format("、%.2f 秒置いてクリア画面へ切り替え始めた", overlay->GetClearDelaySeconds()) : "、クリア画面へ切り替え始めていない"));
					// 目標地点に立ったまま決着を取り消すと、次のフレームにまたクリアになるので、先に離れた所へ移す。
					PlacePlayer(Engine::Vector3(300.0f, 0.0f, 300.0f), false);
					m_targets.Stage->ResetResult();
				}
				break;
			}
			case CaseKind::Down: {
				PlayerHealth* health = m_targets.Health;
				Engine::GameObject* owner = m_targets.Stage->GetOwner();
				const StageResultOverlay* overlay = owner ? owner->GetComponent<StageResultOverlay>() : nullptr;
				if (!overlay) {
					FinishCase(false, "結果の表示（StageResultOverlay）が無い");
					break;
				}
				if (m_phase == 0) {
					// 体力より大きいダメージを1回与える。決着は、次のフレームのStageFlowが付ける。
					health->ApplyDamage(health->GetMaxHealth() * 2.0f, HealthTestSource);
					m_phase = 1;
					m_phaseTime = 0.0f;
					m_note.clear();
					break;
				}
				m_phaseTime += deltaTime;
				if (m_phase == 1) {
					// 決着した次のフレーム：倒れた・操作が止まった・伏せた姿勢・見回しが止まった・結果はまだ出ていない。
					const bool isDown = m_targets.Stage->GetResult() == StageFlow::Result::Down && health->IsDown();
					const bool stopped = !m_targets.PlayerControl->IsControlEnabled() && m_targets.PlayerControl->IsProne();
					const bool lookStopped = !m_targets.Camera->IsLookEnabled();
					if (!isDown || !stopped || !lookStopped || overlay->IsFadeComplete()) {
						FinishCase(false, std::string(isDown ? "" : "倒れた決着になっていない。") + (stopped ? "" : "操作が止まっていないか、伏せていない。") +
							(lookStopped ? "" : "倒れても見回しが止まっていない。") + (overlay->IsFadeComplete() ? "待たずに結果が出た。" : ""));
						m_targets.Stage->ResetResult();
						break;
					}
					m_phase = 2;
					break;
				}
				if (m_phase == 2) {
					// 結果を出し始める直前：まだ結果は出ていない。体は床まで下がり、画面は暗い赤へ沈み始めている。
					if (m_phaseTime >= overlay->GetDownDelaySeconds() - DownCheckMargin) {
						m_recordedDistance = m_targets.PlayerFigure->GetHeadTopHeight();
						m_healthMark = m_targets.DamageScreen->GetFade();
						if (overlay->IsFadeComplete()) {
							m_note = "決めた秒数より前に結果が出た。";
						}
						m_phase = 3;
					}
					break;
				}
				if (m_phase == 3) {
					// 暗転し終わった直後：結果は出ているが、メニューはまだ出ていない（間を置く）。
					if (m_phaseTime >= overlay->GetDownDelaySeconds() + ResultFadeWait) {
						if (!overlay->IsFadeComplete()) {
							m_note += "結果の表示が出ていない。";
						}
						if (overlay->IsMenuShown()) {
							m_note += "暗転し終わってすぐにメニューが出た。";
						}
						m_phase = 4;
					}
					break;
				}
				if (m_phaseTime >= overlay->GetDownDelaySeconds() + ResultFadeWait + overlay->GetMenuDelaySeconds()) {
					// メニューが出た：カーソルを出し、見回しは止めたまま。
					const bool menuShown = overlay->IsMenuShown();
					const bool mouseReleased = !Engine::Manager::InputManager::Instance().IsMouseLocked() && !m_targets.Camera->IsLookEnabled();
					const bool lying = m_recordedDistance <= DownMaxHeadHeight;
					const bool screenFaded = m_healthMark >= DownMinScreenFade;
					FinishCase(m_note.empty() && menuShown && mouseReleased && lying && screenFaded,
						Format("倒れて %.2f 秒後の頭の高さ %.1f（%.0f 以下で合格）", overlay->GetDownDelaySeconds() - DownCheckMargin,
							m_recordedDistance, DownMaxHeadHeight) +
						Format("、画面の暗い赤 %.2f（%.2f 以上で合格）", m_healthMark, DownMinScreenFade) + m_note +
						(menuShown ? "、待ってから結果が出て、間を置いてメニューが出た" : "、メニューが出ていない") +
						"、倒れた瞬間に見回しを止めた" +
							(mouseReleased ? "、カーソルを出した" : "、カーソルが出ていないか、見回しが止まっていない"));
					m_targets.Stage->ResetResult();
				}
				break;
			}
			case CaseKind::FigureHeight: {
				const CharacterFigure* figure = m_targets.PlayerFigure;
				m_phaseTime += deltaTime;
				if (m_phase == 0 && m_phaseTime >= FigureSettleSeconds) {
					m_recordedDistance = figure->GetHeadTopHeight();	// 立った背丈
					m_targets.PlayerControl->SetCrouching(true);
					m_phase = 1;
					m_phaseTime = 0.0f;
				}
				else if (m_phase == 1 && m_phaseTime >= FigureSettleSeconds) {
					m_shotTime = figure->GetHeadTopHeight();	// しゃがんだ背丈
					m_targets.PlayerControl->SetCrouching(false);
					m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, false, true);
					m_toggleResult = false;	// 距離を測り始めたか
					m_phase = 2;
					m_phaseTime = 0.0f;
				}
				else if (m_phase >= 2) {
					// 動き出して速さが落ち着いた後、モーションの進む距離（足が滑らない速さ × 時間の合計）と、実際に動いた距離を比べる。
					const Engine::Vector3 position = m_targets.Player->GetPosition();
					if (m_phaseTime >= FigureMotionSettleSeconds) {
						if (!m_toggleResult) {
							m_toggleResult = true;
							m_startPosition = position;
							m_maximumAwareness = 0.0f;	// モーションの進んだ距離
						}
						else {
							m_maximumAwareness += figure->GetMotionGroundSpeed() * deltaTime;
						}
					}
					if (m_phaseTime >= FigureWalkSeconds) {
						const float actual = HorizontalDistance(position, m_startPosition);
						const float mismatch = actual > 1.0f ? std::abs(m_maximumAwareness - actual) / actual : 1.0f;
						if (m_phase == 2) {
							m_minimumDistance = mismatch;	// 歩きの差（割合）
							m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, true, true);
							m_toggleResult = false;
							m_phase = 3;
							m_phaseTime = 0.0f;
						}
						else {
							const bool standOk = std::abs(m_recordedDistance - SpecFigureHeight) <= FigureHeightTolerance;
							const bool crouchOk = std::abs(m_shotTime - SpecCrouchFigureHeight) <= CrouchFigureHeightTolerance;
							const bool motionOk =
								m_minimumDistance <= FigureMotionMismatchTolerance && mismatch <= FigureMotionMismatchTolerance;
							FinishCase(standOk && crouchOk && motionOk,
								Format("立ち %.1f（期待 %.0f）、しゃがみ %.1f", m_recordedDistance, SpecFigureHeight, m_shotTime) +
								Format("（期待 %.0f）、モーションの進む距離と実際の距離の差は歩き %.1f%%", SpecCrouchFigureHeight, m_minimumDistance * 100.0f) +
								Format("・走り %.1f%%", mismatch * 100.0f));
						}
					}
				}
				break;
			}
			case CaseKind::AimWalkFeet: {
				// 段階0: 構えて北を向くまで待つ → 1〜2: 下の向きへ1秒ずつ歩く。動き出して速さと向きが落ち着いた後、
				// モーションの進む距離（足が滑らない速さ × 時間の合計）と実際に動いた距離、1フレームごとの向きのずれを比べる。
				struct Step {
					float Forward;
					float Right;
					const char* Name;
				};
				static constexpr Step Steps[] = { { -1.0f, 0.0f, "後ろ" }, { 1.0f, 0.0f, "前" } };
				constexpr int StepCount = static_cast<int>(sizeof(Steps) / sizeof(Steps[0]));
				const CharacterFigure* figure = m_targets.PlayerFigure;
				const Engine::Vector3 position = m_targets.Player->GetPosition();
				m_phaseTime += deltaTime;
				const auto beginStep = [this](const Step& step) {
					m_targets.PlayerControl->SetScriptedInput(step.Forward, step.Right, false, true);
					m_phase += 1;
					m_phaseTime = 0.0f;
					m_isMotionMeasuring = false;
					m_motionTravelled = 0.0f;
					m_motionMaxAngle = 0.0f;
				};
				if (m_phase == 0) {
					if (m_phaseTime >= FigureSettleSeconds) {
						beginStep(Steps[0]);
					}
					break;
				}
				if (m_phaseTime >= FigureMotionSettleSeconds) {
					if (!m_isMotionMeasuring) {
						m_isMotionMeasuring = true;
						m_startPosition = position;
						m_motionPrevious = position;
					}
					else {
						m_motionTravelled += figure->GetMotionGroundSpeed() * deltaTime;
						Engine::Vector3 moved = position - m_motionPrevious;
						moved.y = 0.0f;
						if (moved.LengthSquared() > 1.0e-6f) {
							moved.Normalize();
							const Engine::Vector3& motion = figure->GetMotionGroundDirection();
							const float angle = motion.LengthSquared() > 0.5f
								? std::acos(std::clamp(moved.Dot(motion), -1.0f, 1.0f))
								: Engine::PI;
							m_motionMaxAngle = (std::max)(m_motionMaxAngle, angle);
						}
						m_motionPrevious = position;
					}
				}
				if (m_phaseTime >= FigureWalkSeconds) {
					const float actual = HorizontalDistance(position, m_startPosition);
					const float mismatch = actual > 1.0f ? std::abs(m_motionTravelled - actual) / actual : 1.0f;
					const bool aiming = m_targets.Tranquilizer->IsAiming();
					const bool stepOk = aiming && mismatch <= FigureMotionMismatchTolerance && m_motionMaxAngle <= MotionDirectionTolerance;
					m_isMotionOk = m_isMotionOk && stepOk;
					m_note += std::string(m_note.empty() ? "" : "、") + Steps[m_phase - 1].Name +
						Format("：距離の差 %.1f%%", mismatch * 100.0f) +
						Format("・向きのずれ最大 %.1f°", DirectX::XMConvertToDegrees(m_motionMaxAngle)) +
						(aiming ? "" : "（構えていない）");
					if (m_phase < StepCount) {
						beginStep(Steps[m_phase]);
					}
					else {
						FinishCase(m_isMotionOk, m_note +
							Format("（距離の差は %.0f%% 以内", FigureMotionMismatchTolerance * 100.0f) +
							Format("、向きのずれは %.0f° 以内で合格）", DirectX::XMConvertToDegrees(MotionDirectionTolerance)));
					}
				}
				break;
			}
			case CaseKind::CoverEnter: {
				PlayerController* player = m_targets.PlayerControl;
				if (m_phase == 0 && m_caseTime >= CoverEarlyCheckSeconds) {
					m_toggleResult = player->IsInCover();	// 押し始めて0.1秒ではまだ入っていないはず
					m_phase = 1;
				}
				else if (m_phase == 1 && m_caseTime >= CoverEnteredCheckSeconds) {
					const Engine::Vector3 position = m_targets.Player->GetPosition();
					const Engine::Vector3 forward = Engine::Vector3::Transform(Engine::Vector3::UnitZ, m_targets.Player->GetRotation());
					float gap = 1.0e9f;
					Engine::Collision::RaycastHit hit;
					if (Engine::Manager::ColliderManager::Instance().Raycast(
						position + Engine::Vector3(0.0f, 45.0f, 0.0f), Engine::Vector3::UnitZ, 60.0f,
						Engine::LayerMask::FromLayer(Engine::CollisionLayer::Wall), hit)) {
						gap = hit.Distance - 15.0f;	// 体の半径15を引いた、背中の表面から壁の面まで
					}
					const bool inCover = player->IsInCover();
					const bool gapOk = std::abs(gap) <= CoverGapTolerance;
					const bool facingOk = std::abs(forward.x) >= 0.98f;	// 壁（東西に伸びる）に沿った向き
					const float height = m_targets.PlayerFigure->GetHeadTopHeight();
					const bool lowOk = height <= CoverMaxFigureHeight && height >= CoverMinFigureHeight;
					FinishCase(!m_toggleResult && inCover && gapOk && facingOk && lowOk,
						std::string(m_toggleResult ? "0.1 秒で入ってしまった" : "0.1 秒ではまだ入らない") +
						(inCover ? Format("、%.1f 秒でカバー中", m_caseTime) : "、カバーに入らない") +
						Format("、体と壁の隙間 %.1f、向き (%.2f, ", gap, forward.x) + Format("%.2f)", forward.z) +
						Format("、腰を落とした背丈 %.1f", height));
				}
				break;
			}
			case CaseKind::CoverEnterNearEdge: {
				if (m_caseTime >= CoverEnteredCheckSeconds) {
					const Engine::Vector3 position = m_targets.Player->GetPosition();
					const bool inCover = m_targets.PlayerControl->IsInCover();
					// 東を向き、壁（北）は体の左。見た目の体の前後の端の胴の高さから北へレイを飛ばし、どちらも壁に当たれば陰。
					const CharacterFigure::CoverExtent extent = m_targets.PlayerFigure->GetCoverExtent(false, false);
					bool hiddenOk = inCover;
					for (const float offset : { extent.Front - CoverFigureEdgeInset, -(extent.Back - CoverFigureEdgeInset) }) {
						Engine::Collision::RaycastHit hit;
						hiddenOk = hiddenOk && Engine::Manager::ColliderManager::Instance().Raycast(
							position + Engine::Vector3(offset, 45.0f, 0.0f), Engine::Vector3::UnitZ, 60.0f,
							Engine::LayerMask::FromLayer(Engine::CollisionLayer::Wall), hit);
					}
					FinishCase(inCover && hiddenOk,
						Format("X=%.0f から押して", CoverNearEdgeStartPosition.x) +
						(inCover ? Format("、X=%.1f でカバー中", position.x) : "、カバーに入らない") +
						(hiddenOk ? "、体の前後とも壁の陰" : "、体が壁からはみ出している"));
				}
				break;
			}
			case CaseKind::CoverSlide: {
				PlayerController* player = m_targets.PlayerControl;
				if (m_phase == 0) {
					// カバーに入るまで北へ押し、入ったら東へ横移動を始める。
					if (player->IsInCover()) {
						player->SetScriptedInput(0.0f, 1.0f, false, true);
						m_phase = 1;
						m_phaseTime = 0.0f;
						m_startStepCount = m_targets.Footsteps->GetStepCount();
					}
					else if (m_caseTime >= CoverEnteredCheckSeconds) {
						FinishCase(false, "カバーに入らない");
					}
					break;
				}
				m_phaseTime += deltaTime;
				const Engine::Vector3 position = m_targets.Player->GetPosition();
				if (m_phase == 1 && m_phaseTime >= CoverSlideSettleSeconds) {
					m_startPosition = position;
					m_phase = 2;
				}
				else if (m_phase == 2 && m_phaseTime >= CoverSlideSettleSeconds + CoverSlideMeasureSeconds) {
					m_recordedDistance = (position.x - m_startPosition.x) / CoverSlideMeasureSeconds;	// 横の速さ
					m_shotTime = std::abs(position.z - m_startPosition.z);	// 壁から離れた量
					m_phase = 3;
				}
				else if (m_phase == 3 && m_phaseTime >= CoverSlideTotalSeconds) {
					// 端で押し続けて、PlayerCoverがLateUpdateで位置を戻しているフレーム。カメラの注視点が、戻した後の位置に付いて来ているか。
					// 注視点は肩越しに横へ寄せてあるので、その量だけ離れているのが正しい（遅れていれば、それより大きく・小さくずれる）。
					const Engine::Vector3 lookAt = m_targets.Camera->GetLookAt();
					const float shoulderOffset = m_targets.Camera->GetShoulderOffset() * std::abs(m_targets.Camera->GetShoulderSide());
					const float cameraGap = std::abs(HorizontalDistance(lookAt, position) - shoulderOffset);
					const bool cameraOk = cameraGap <= CameraFollowTolerance;
					const std::uint64_t steps = m_targets.Footsteps->GetStepCount() - m_startStepCount;
					const Engine::Vector3 forward = Engine::Vector3::Transform(Engine::Vector3::UnitZ, m_targets.Player->GetRotation());
					const bool speedOk = std::abs(m_recordedDistance - current.Expected) <= current.Tolerance;
					const bool stayOk = m_shotTime <= 1.0f;
					const bool facingOk = forward.x >= 0.98f;
					const bool edgeOk = position.x >= CoverEdgeMinX && position.x <= CoverEdgeMaxX && player->IsInCover();
					// 見た目の体（腰を落として前かがみになった頭・肩・腕まで）の東西の端と、当たり判定の円の端（中心から14）の
					// 胴の高さから北へレイを飛ばし、すべて壁に当たれば体は全部壁の陰。
					// 東を向き、壁（北）は体の左。
					const CharacterFigure::CoverExtent extent = m_targets.PlayerFigure->GetCoverExtent(false, false);
					const float front = extent.Front;
					const float back = extent.Back;
					bool hiddenOk = front > 0.0f && back > 0.0f;
					for (const float offset : { -14.0f, 14.0f, front - CoverFigureEdgeInset, -(back - CoverFigureEdgeInset) }) {
						Engine::Collision::RaycastHit hit;
						hiddenOk = hiddenOk && Engine::Manager::ColliderManager::Instance().Raycast(
							position + Engine::Vector3(offset, 45.0f, 0.0f), Engine::Vector3::UnitZ, 60.0f,
							Engine::LayerMask::FromLayer(Engine::CollisionLayer::Wall), hit);
					}
					FinishCase(speedOk && stayOk && facingOk && edgeOk && hiddenOk && cameraOk && steps == 0,
						Format("毎秒 %.1f（期待 %.0f）、壁からのずれ %.2f", m_recordedDistance, current.Expected, m_shotTime) +
						Format("、向き X %.2f", forward.x) +
						Format("、%.0f 秒押して X=%.1f で止まった", CoverSlideTotalSeconds, position.x) +
						(player->IsInCover() ? "（カバーのまま）" : "（カバーが外れた）") +
						(hiddenOk ? "、体の両端とも壁の陰" : "、体が壁からはみ出している") +
						Format("（見た目の体の前 %.1f・後ろ %.1f）", front, back) +
						Format("、端で押している間のカメラの注視点のずれ %.3f（肩越しの寄せ %.1f を除く）", cameraGap, shoulderOffset) +
						Format("、足音を鳴らそうとした回数 %.0f", static_cast<double>(steps)));
				}
				break;
			}
			case CaseKind::CoverEdgeAim: {
				PlayerController* player = m_targets.PlayerControl;
				const Engine::Vector3 position = m_targets.Player->GetPosition();
				// 段階0: 北へ押して入る → 1: 東（または西）へ動いて端で止まる → 2: 構えて体を出す → 3: 撃つ → 4: 構えを離して戻る。
				const Engine::Vector3 edgeFacing(m_edgeDirection, 0.0f, 0.0f);
				if (m_phase == 0) {
					if (player->IsInCover()) {
						player->SetScriptedInput(0.0f, m_edgeDirection, false, true);
						m_phase = 1;
						m_phaseTime = 0.0f;
					}
					else if (m_caseTime >= CoverEnteredCheckSeconds) {
						FinishCase(false, "カバーに入らない");
					}
					break;
				}
				m_phaseTime += deltaTime;
				if (m_phase == 1 && m_phaseTime >= CoverSlideTotalSeconds) {
					m_startPosition = position;	// 端で止まった位置
					player->ClearScriptedInput();
					// 銃を向ける側が決めてあれば、カメラをその側へ45°向ける（0なら北へまっすぐ）。
					m_targets.Camera->SetViewAngles(m_aimSide * DirectX::XMConvertToRadians(45.0f), 0.0f);
					m_targets.Tranquilizer->SetScriptedAim(true);
					m_phase = 2;
					m_phaseTime = 0.0f;
				}
				else if (m_phase == 2 && m_phaseTime >= CoverLeanCheckSeconds) {
					// 体を端の外へ出していれば、体の中心から北へのレイは壁に当たらない（見える所へ出ている）。
					Engine::Collision::RaycastHit hit;
					const bool exposed = !Engine::Manager::ColliderManager::Instance().Raycast(
						position + Engine::Vector3(0.0f, 45.0f, 0.0f), Engine::Vector3::UnitZ, 60.0f,
						Engine::LayerMask::FromLayer(Engine::CollisionLayer::Wall), hit);
					m_recordedDistance = (position.x - m_startPosition.x) * m_edgeDirection;	// 出した距離
					// 視点は、体を出した側の肩越し（東の端は右肩＝正、西の端は左肩＝負）。右のままだと、西の端では壁しか見えない。
					m_recordedSide = m_targets.Camera->GetShoulderSide();
					const bool shoulderOk = m_recordedSide * m_edgeDirection >= 0.99f;
					m_toggleResult = exposed && shoulderOk && player->IsInCover() && m_targets.Tranquilizer->IsAiming() &&
						m_targets.Cover->GetAimState() == PlayerCover::AimState::LeanOut;
					m_requestShotCount = m_targets.Tranquilizer->GetShotCount();
					m_targets.Tranquilizer->RequestFire();
					m_phase = 3;
					m_phaseTime = 0.0f;
				}
				else if (m_phase == 3 && m_phaseTime >= 0.1f) {
					m_shotTime = static_cast<float>(m_targets.Tranquilizer->GetShotCount() - m_requestShotCount);	// 撃てた数
					m_targets.Tranquilizer->SetScriptedAim(false);
					m_minimumFacingDot = 1.0f;
					m_phase = 4;
					m_phaseTime = 0.0f;
				}
				else if (m_phase == 4 && m_phaseTime < CoverLeanCheckSeconds) {
					// 戻る間、体が戻った後に向くはずの側から一番それた時を覚える。構えていた向きからその側へは90°以内で回れるので、
					// 反対（壁の外向き・逆の向き）を通って大回りしていれば、内積が負になる。
					const Engine::Vector3 expectedFacing = m_aimSide != 0.0f ? Engine::Vector3(m_aimSide, 0.0f, 0.0f) : edgeFacing;
					const Engine::Vector3 forward = Engine::Vector3::Transform(Engine::Vector3::UnitZ, m_targets.Player->GetRotation());
					m_minimumFacingDot = (std::min)(m_minimumFacingDot, forward.Dot(expectedFacing));
				}
				else if (m_phase == 4 && m_phaseTime >= CoverLeanCheckSeconds) {
					const float back = std::abs(position.x - m_startPosition.x);
					// 戻った後、銃を向けていた側（壁の方へまっすぐ向けていたなら、構える前に進んでいた側）を向いていること。途中で大回りしていないこと。
					const Engine::Vector3 expectedFacing = m_aimSide != 0.0f ? Engine::Vector3(m_aimSide, 0.0f, 0.0f) : edgeFacing;
					const Engine::Vector3 forward = Engine::Vector3::Transform(Engine::Vector3::UnitZ, m_targets.Player->GetRotation());
					const float facingDot = forward.Dot(expectedFacing);
					const float coverFacingDot = player->GetCoverFacing().Dot(expectedFacing);
					const bool facingOk = facingDot >= 0.95f && coverFacingDot >= 0.95f && m_minimumFacingDot >= -0.1f;
					m_targets.Camera->SetViewAngles(FaceForward, 0.0f);
					// 出す距離は、見た目の体の前の広がりが円より大きい分（端で止まる位置が手前になる分）だけ32より多い。
					const float expectedLean = m_targets.Cover->GetLeanOutDistance();
					const bool leanOk = expectedLean >= current.Expected && std::abs(m_recordedDistance - expectedLean) <= 2.0f;
					// 向く側が変わった時は、体の前後の広がりが入れ替わるぶんだけ、陰に入る位置が少しずれる。
					const float backTolerance = m_aimSide != 0.0f && m_aimSide != m_edgeDirection ? 8.0f : 1.0f;
					const bool returned = back <= backTolerance && player->IsInCover() &&
						m_targets.Cover->GetAimState() == PlayerCover::AimState::None;
					FinishCase(m_toggleResult && leanOk && m_shotTime >= 1.0f && returned && facingOk,
						Format("端 X=%.1f から %.1f 外へ出た", m_startPosition.x, m_recordedDistance) +
						Format("（期待 %.1f）", expectedLean) +
						(m_toggleResult ? "（体は壁の陰の外、構えている）" : "（出ていない・肩の側が違う）") +
						Format("、視点の肩の側 %.1f（右が正）", m_recordedSide) +
						Format("、撃った数 %.0f", m_shotTime) +
						(returned ? Format("、離すと元の位置（ずれ %.2f）のカバーへ戻った", back) : Format("、元のカバーへ戻らない（ずれ %.2f", back) + Format("、カバー %.0f", player->IsInCover() ? 1.0f : 0.0f) + Format("、構え %.0f）", static_cast<float>(m_targets.Cover->GetAimState()))) +
						Format("、戻った後の体の向きと、向くはずの側の内積 %.2f", facingDot) +
						Format("（カバーの向き %.2f", coverFacingDot) +
						Format("、戻る途中の最小 %.2f）", m_minimumFacingDot));
				}
				break;
			}
			case CaseKind::CoverEdgeHidden: {
				PlayerController* player = m_targets.PlayerControl;
				const EnemyRefs& watcher = m_targets.Enemies[EnemyB];
				if (m_phase == 0) {
					if (player->IsInCover()) {
						player->SetScriptedInput(0.0f, 1.0f, false, true);
						m_phase = 1;
						m_phaseTime = 0.0f;
					}
					else if (m_caseTime >= CoverEnteredCheckSeconds) {
						FinishCase(false, "カバーに入らない");
					}
					break;
				}
				m_phaseTime += deltaTime;
				if (m_phase == 1) {
					// 壁に沿って端まで動き、端で止まっている間ずっと、Enemyの視認係数が0のままか見る。
					m_maximumAwareness = (std::max)(m_maximumAwareness, watcher.Vision->GetVisibility());
					if (m_phaseTime >= CoverSlideTotalSeconds + CoverHiddenWatchSeconds) {
						m_recordedDistance = m_maximumAwareness;
						m_startPosition = m_targets.Player->GetPosition();
						player->ClearScriptedInput();
						m_targets.Tranquilizer->SetScriptedAim(true);
						m_phase = 2;
						m_phaseTime = 0.0f;
					}
				}
				else if (m_phase == 2) {
					// 体を端の外へ出すと、Enemyの視線が通って視認係数が上がり始める。
					if (watcher.Vision->CanSeeTarget()) {
						FinishCase(m_recordedDistance <= 0.0f,
							Format("端 X=%.1f で止まっている間、視認係数の最大 %.1f", m_startPosition.x, m_recordedDistance) +
							Format("。体を出すと %.2f 秒で鬼に見えた", m_phaseTime));
					}
					else if (m_phaseTime >= CoverSpottedTimeout) {
						FinishCase(false, Format("端で止まっている間の視認係数の最大 %.1f", m_recordedDistance) +
							Format("。体を出しても %.1f 秒見えない", m_phaseTime));
					}
				}
				break;
			}
			case CaseKind::CoverTurn: {
				PlayerController* player = m_targets.PlayerControl;
				const Engine::Vector3 forward = Engine::Vector3::Transform(Engine::Vector3::UnitZ, m_targets.Player->GetRotation());
				// 段階0: 北へ押して入る → 1: 西へ動いて西を向く → 2: 東へ入力して向きを変える間、北（壁）をどれだけ向いたかを見る。
				if (m_phase == 0) {
					if (player->IsInCover()) {
						player->SetScriptedInput(0.0f, -1.0f, false, true);
						m_phase = 1;
						m_phaseTime = 0.0f;
					}
					else if (m_caseTime >= CoverEnteredCheckSeconds) {
						FinishCase(false, "カバーに入らない");
					}
					break;
				}
				m_phaseTime += deltaTime;
				if (m_phase == 1 && m_phaseTime >= 0.5f) {
					m_toggleResult = forward.x <= -0.98f;	// 西を向いている
					player->SetScriptedInput(0.0f, 1.0f, false, true);
					m_maximumAwareness = -1.0f;	// 向きを変える間の、正面と北（壁の方）の内積の最大
					m_shotTime = -1.0f;			// 南（壁の外）を最も向いた度合い
					m_phase = 2;
					m_phaseTime = 0.0f;
				}
				else if (m_phase == 2) {
					m_maximumAwareness = (std::max)(m_maximumAwareness, forward.z);
					m_shotTime = (std::max)(m_shotTime, -forward.z);
					if (m_phaseTime >= CoverTurnSeconds) {
						const bool eastOk = forward.x >= 0.98f;
						const bool outsideOk = m_maximumAwareness <= CoverTurnMaxWallFacing && m_shotTime >= 0.9f;
						FinishCase(m_toggleResult && eastOk && outsideOk,
							std::string(m_toggleResult ? "西を向いてから" : "西を向かずに") +
							Format("東へ向きを変えた（東 %.2f）。", forward.x) +
							Format("途中で壁（北）を向いた度合いの最大 %.2f、壁の外（南）を向いた度合いの最大 %.2f", m_maximumAwareness, m_shotTime));
					}
				}
				break;
			}
			case CaseKind::CoverTurnCamera: {
				PlayerController* player = m_targets.PlayerControl;
				PlayerCamera* camera = m_targets.Camera;
				// 段階0: 北へ押して入る → 1: 西へ少し動いて止まり、視点が左へ寄り切るのを待つ → 2: 東へ向きを変え、寄せる側が右へ移る様子を見る。
				if (m_phase == 0) {
					if (player->IsInCover()) {
						player->SetScriptedInput(0.0f, -1.0f, false, true);
						m_phase = 1;
						m_phaseTime = 0.0f;
					}
					else if (m_caseTime >= CoverEnteredCheckSeconds) {
						FinishCase(false, "カバーに入らない");
					}
					break;
				}
				m_phaseTime += deltaTime;
				const float side = camera->GetShoulderSide();
				if (m_phaseTime >= CoverTurnMoveSeconds) {
					player->ClearScriptedInput();
				}
				if (m_phase == 1 && m_phaseTime >= CoverTurnMoveSeconds + CoverTurnSettleSeconds) {
					m_recordedSide = side;	// 西を向いて寄り切った側（左＝負）
					player->SetScriptedInput(0.0f, 1.0f, false, true);
					m_turnPrevious = side;
					m_turnMaxSpeed = 0.0f;
					m_turnEarlySide = side;
					m_hasTurnEarlySide = false;
					m_isTurnMonotonic = true;
					m_phase = 2;
					m_phaseTime = 0.0f;
				}
				else if (m_phase == 2) {
					const float change = side - m_turnPrevious;
					m_isTurnMonotonic = m_isTurnMonotonic && change >= -1.0e-4f;
					m_turnMaxSpeed = (std::max)(m_turnMaxSpeed, std::abs(change) / deltaTime);
					m_turnPrevious = side;
					// Fキーの切り替えなら、もう着いている時刻。
					if (!m_hasTurnEarlySide && m_phaseTime >= camera->GetShoulderSwitchSeconds()) {
						m_turnEarlySide = side;
						m_hasTurnEarlySide = true;
					}
					if (m_phaseTime >= CoverTurnCameraWaitSeconds) {
						const float keySpeed = camera->GetShoulderSwitchSeconds() > 0.0f
							? 2.0f / camera->GetShoulderSwitchSeconds()
							: (std::numeric_limits<float>::infinity)();
						const bool leftOk = m_recordedSide <= -0.99f;
						const bool rightOk = side >= 0.99f;
						const bool slowOk = m_hasTurnEarlySide && m_turnEarlySide < CoverTurnEarlySideLimit &&
							m_turnMaxSpeed <= keySpeed * CoverTurnCameraSpeedRatio;
						FinishCase(leftOk && rightOk && slowOk && m_isTurnMonotonic && player->IsInCover(),
							Format("西を向いた時の側 %.2f", m_recordedSide) +
							Format("、東へ向きを変えて %.2f 秒後", camera->GetShoulderSwitchSeconds()) +
							Format("は %.2f（まだ途中）", m_turnEarlySide) +
							Format("、%.1f 秒後は", CoverTurnCameraWaitSeconds) +
							Format(" %.2f", side) +
							Format("。一番速い時で毎秒 %.1f", m_turnMaxSpeed) +
							Format("（Fキーの切り替えは毎秒 %.1f）", keySpeed) +
							(m_isTurnMonotonic ? "、途中で折り返さない" : "、途中で折り返した"));
					}
				}
				break;
			}
			case CaseKind::CoverTurnBody: {
				PlayerController* player = m_targets.PlayerControl;
				// 段階0: 北へ押して入る → 1: 西へ少し動いて止まり、背中を壁に付け切るのを待つ → 2: 東へ短く入力して離し、見た目の体の向きを見る。
				if (m_phase == 0) {
					if (player->IsInCover()) {
						player->SetScriptedInput(0.0f, -1.0f, false, true);
						m_phase = 1;
						m_phaseTime = 0.0f;
					}
					else if (m_caseTime >= CoverEnteredCheckSeconds) {
						FinishCase(false, "カバーに入らない");
					}
					break;
				}
				m_phaseTime += deltaTime;
				// 見た目の体の向き ＝ Transformの向き ＋ 見た目だけ回している角度。壁は北なので、壁の外向きは南。
				const Engine::Vector3 forward = Engine::Vector3::Transform(Engine::Vector3::UnitZ, m_targets.Player->GetRotation());
				const float bodyYaw = std::atan2(forward.x, forward.z) + m_targets.PlayerFigure->GetCoverYaw();
				const float deviation = std::abs(DirectX::XMScalarModAngle(bodyYaw - FaceBackward));
				if (m_phase == 1) {
					if (m_phaseTime >= CoverTurnMoveSeconds) {
						player->ClearScriptedInput();
					}
					if (m_phaseTime >= CoverTurnMoveSeconds + CoverTurnSettleSeconds) {
						m_toggleResult = forward.x <= -0.98f;	// 西を向いている
						m_recordedDistance = deviation;			// 止まっている時のずれ
						player->SetScriptedInput(0.0f, 1.0f, false, true);
						m_turnPrevious = bodyYaw;
						m_turnMaxSpeed = 0.0f;
						m_turnMaxDeviation = 0.0f;
						m_phase = 2;
						m_phaseTime = 0.0f;
					}
				}
				else if (m_phase == 2) {
					if (m_phaseTime >= CoverTurnTapSeconds) {
						player->ClearScriptedInput();
					}
					m_turnMaxSpeed = (std::max)(m_turnMaxSpeed,
						std::abs(DirectX::XMScalarModAngle(bodyYaw - m_turnPrevious)) / deltaTime);
					m_turnMaxDeviation = (std::max)(m_turnMaxDeviation, deviation);
					m_turnPrevious = bodyYaw;
					if (m_phaseTime >= CoverTurnBodyWaitSeconds) {
						const bool eastOk = forward.x >= 0.98f;
						const bool startOk = m_recordedDistance <= CoverTurnSettledBodyDeviation;
						const bool endOk = deviation <= CoverTurnSettledBodyDeviation;
						const bool stayOk = m_turnMaxDeviation <= CoverTurnMaxBodyDeviation;
						// 見た目の体は、体の向きを変える速さの上限より速く回らない（向きが飛ばない）。
						const bool speedOk = m_turnMaxSpeed <= player->GetTurnSpeed();
						FinishCase(m_toggleResult && eastOk && startOk && endOk && stayOk && speedOk && player->IsInCover(),
							std::string(m_toggleResult ? "西を向いて止まり" : "西を向かずに") +
							Format("（壁の外向きからのずれ %.1f°）、", DirectX::XMConvertToDegrees(m_recordedDistance)) +
							Format("東へ %.1f 秒入力して離した", CoverTurnTapSeconds) +
							Format("（東 %.2f）。", forward.x) +
							Format("見た目の体のずれは最大 %.1f°", DirectX::XMConvertToDegrees(m_turnMaxDeviation)) +
							Format("、落ち着いた後 %.1f°", DirectX::XMConvertToDegrees(deviation)) +
							Format("、回る速さは最大 毎秒 %.0f°", DirectX::XMConvertToDegrees(m_turnMaxSpeed)) +
							Format("（上限 %.0f°）", DirectX::XMConvertToDegrees(player->GetTurnSpeed())));
					}
				}
				break;
			}
			case CaseKind::CoverSneakBody: {
				PlayerController* player = m_targets.PlayerControl;
				// 段階0: 北へ押して入る → 1: 止まって背中を付け切るのを待つ → 2: 西へ動く間、見た目の体の向きと、モーションの進み方を見る。
				if (m_phase == 0) {
					if (player->IsInCover()) {
						player->ClearScriptedInput();
						m_phase = 1;
						m_phaseTime = 0.0f;
					}
					else if (m_caseTime >= CoverEnteredCheckSeconds) {
						FinishCase(false, "カバーに入らない");
					}
					break;
				}
				m_phaseTime += deltaTime;
				if (m_phase == 1) {
					if (m_phaseTime >= CoverSneakSettleSeconds) {
						player->SetScriptedInput(0.0f, -1.0f, false, true);
						m_turnMaxDeviation = 0.0f;
						m_phase = 2;
						m_phaseTime = 0.0f;
					}
					break;
				}
				// 見た目の体の向き ＝ Transformの向き ＋ 見た目だけ回している角度。壁は北なので、壁の外向きは南。
				const Engine::Vector3 position = m_targets.Player->GetPosition();
				const Engine::Vector3 forward = Engine::Vector3::Transform(Engine::Vector3::UnitZ, m_targets.Player->GetRotation());
				const float bodyYaw = std::atan2(forward.x, forward.z) + m_targets.PlayerFigure->GetCoverYaw();
				m_turnMaxDeviation = (std::max)(m_turnMaxDeviation, std::abs(DirectX::XMScalarModAngle(bodyYaw - FaceBackward)));
				if (m_phaseTime >= FigureMotionSettleSeconds) {
					if (!m_isMotionMeasuring) {
						m_isMotionMeasuring = true;
						m_startPosition = position;
						m_motionPrevious = position;
					}
					else {
						m_motionTravelled += m_targets.PlayerFigure->GetMotionGroundSpeed() * deltaTime;
						Engine::Vector3 moved = position - m_motionPrevious;
						moved.y = 0.0f;
						if (moved.LengthSquared() > 1.0e-6f) {
							moved.Normalize();
							const Engine::Vector3& motion = m_targets.PlayerFigure->GetMotionGroundDirection();
							const float angle = motion.LengthSquared() > 0.5f
								? std::acos(std::clamp(moved.Dot(motion), -1.0f, 1.0f))
								: Engine::PI;
							m_motionMaxAngle = (std::max)(m_motionMaxAngle, angle);
						}
						m_motionPrevious = position;
					}
				}
				if (m_phaseTime >= CoverSneakMoveSeconds) {
					const float actual = HorizontalDistance(position, m_startPosition);
					const float mismatch = actual > 1.0f ? std::abs(m_motionTravelled - actual) / actual : 1.0f;
					const bool bodyOk = m_turnMaxDeviation <= CoverTurnSettledBodyDeviation;
					const bool motionOk = mismatch <= FigureMotionMismatchTolerance && m_motionMaxAngle <= MotionDirectionTolerance;
					FinishCase(player->IsInCover() && forward.x <= -0.98f && bodyOk && motionOk,
						std::string(player->IsInCover() ? "カバーのまま" : "カバーを抜けた") +
						Format("、西 %.2f", -forward.x) +
						Format("、動く間の見た目の体と壁の外向きのずれ 最大 %.1f°", DirectX::XMConvertToDegrees(m_turnMaxDeviation)) +
						Format("（上限 %.0f°）", DirectX::XMConvertToDegrees(CoverTurnSettledBodyDeviation)) +
						Format("、モーションの進む距離と実際の距離の差 %.1f%%", mismatch * 100.0f) +
						Format("・向きのずれ最大 %.1f°", DirectX::XMConvertToDegrees(m_motionMaxAngle)));
				}
				break;
			}
			case CaseKind::CoverMiddleAim: {
				PlayerController* player = m_targets.PlayerControl;
				if (m_phase == 0) {
					if (player->IsInCover()) {
						player->ClearScriptedInput();
						m_targets.Tranquilizer->SetScriptedAim(true);
						m_phase = 1;
						m_phaseTime = 0.0f;
					}
					else if (m_caseTime >= CoverEnteredCheckSeconds) {
						FinishCase(false, "カバーに入らない");
					}
					break;
				}
				m_phaseTime += deltaTime;
				if (m_phaseTime >= CoverLeanCheckSeconds) {
					const bool exited = !player->IsInCover();
					const bool aiming = m_targets.Tranquilizer->IsAiming();
					FinishCase(exited && aiming,
						std::string(exited ? "カバーを抜けた" : "カバーのまま") + (aiming ? "、構えている" : "、構えていない"));
				}
				break;
			}
			case CaseKind::CoverReenterFacing: {
				PlayerController* player = m_targets.PlayerControl;
				const Engine::Vector3 edgeFacing(m_edgeDirection, 0.0f, 0.0f);
				// 段階0: 北へ押して入る → 1: 東（または西）へ0.5秒動く（壁の途中） → 2: 北へ押したまま構えて抜ける
				//  → 3: 構えを離して北へ押し続け、入り直した向きを確かめる。
				if (m_phase == 0) {
					if (player->IsInCover()) {
						player->SetScriptedInput(0.0f, m_edgeDirection, false, true);
						m_phase = 1;
						m_phaseTime = 0.0f;
					}
					else if (m_caseTime >= CoverEnteredCheckSeconds) {
						FinishCase(false, "カバーに入らない");
					}
					break;
				}
				m_phaseTime += deltaTime;
				if (m_phase == 1 && m_phaseTime >= 0.5f) {
					m_recordedDistance = player->GetCoverFacing().Dot(edgeFacing);	// 構える前のカバーの向き
					player->SetScriptedInput(1.0f, 0.0f, false, true);
					// 銃を向ける側が決めてあれば、カメラをその側へ45°向ける（0なら北へまっすぐ）。
					m_targets.Camera->SetViewAngles(m_aimSide * DirectX::XMConvertToRadians(45.0f), 0.0f);
					m_targets.Tranquilizer->SetScriptedAim(true);
					m_phase = 2;
					m_phaseTime = 0.0f;
				}
				else if (m_phase == 2 && m_phaseTime >= 0.4f) {
					m_toggleResult = !player->IsInCover();	// 構えて抜けたか
					m_targets.Tranquilizer->SetScriptedAim(false);
					m_phase = 3;
					m_phaseTime = 0.0f;
				}
				else if (m_phase == 3 && m_phaseTime >= 0.8f) {
					// 入り直した後、銃を向けていた側（壁の方へまっすぐ向けていたなら、構える前に進んでいた側）を向いていること。
					const Engine::Vector3 expectedFacing = m_aimSide != 0.0f ? Engine::Vector3(m_aimSide, 0.0f, 0.0f) : edgeFacing;
					const Engine::Vector3 forward = Engine::Vector3::Transform(Engine::Vector3::UnitZ, m_targets.Player->GetRotation());
					const float coverFacingDot = player->GetCoverFacing().Dot(expectedFacing);
					const float facingDot = forward.Dot(expectedFacing);
					const bool reentered = player->IsInCover();
					m_targets.Camera->SetViewAngles(FaceForward, 0.0f);
					FinishCase(m_recordedDistance >= 0.95f && m_toggleResult && reentered && coverFacingDot >= 0.95f && facingDot >= 0.95f,
						Format("構える前のカバーの向きと進んでいた向きの内積 %.2f", m_recordedDistance) +
						(m_toggleResult ? "、構えると抜けた" : "、構えても抜けない") +
						(reentered ? "、離して押し続けると入り直した" : "、入り直さない") +
						Format("、入り直した後のカバーの向きと、向くはずの側の内積 %.2f", coverFacingDot) +
						Format("・体の向き %.2f", facingDot));
				}
				break;
			}
			case CaseKind::CoverNarrow: {
				PlayerController* player = m_targets.PlayerControl;
				// 段階0: 細い箱へ押し続けても入らないのを確かめ、箱を元の幅へ戻して置き直す → 1: 押し続けて入るのを確かめる。
				if (m_phase == 0 && m_caseTime >= NarrowCoverPushSeconds) {
					m_toggleResult = player->IsInCover();
					player->ExitCover();
					m_targets.CornerBox->SetScale(Engine::Vector3::One);
					PlacePlayer(CornerOuterStartPosition, false);
					player->SetScriptedInput(1.0f, 0.0f, false, true);
					m_phase = 1;
				}
				else if (m_phase == 1 && m_caseTime >= NarrowCoverPushSeconds + WideCoverPushSeconds) {
					const bool wideInCover = player->IsInCover();
					FinishCase(!m_toggleResult && wideInCover,
						std::string(m_toggleResult ? "幅 42 でカバーに入ってしまった" : "幅 42 では入らない") +
						(wideInCover ? "、幅 60 ではカバー中" : "、幅 60 でもカバーに入らない"));
				}
				break;
			}
			case CaseKind::ShoulderSwitch: {
				// カメラは北を向いているので、カメラの位置のX（Playerから見た横のずれ）が正なら右、負なら左へ寄っている。
				const float lateral = m_targets.Camera->GetViewPosition().x - m_targets.Player->GetPosition().x;
				if (m_phase == 0 && m_caseTime >= ShoulderSettleSeconds) {
					m_recordedSide = m_targets.Camera->GetShoulderSide();
					m_recordedDistance = m_targets.Camera->GetCurrentDistance();
					m_startPosition = Engine::Vector3(lateral, 0.0f, 0.0f);
					m_targets.Camera->ToggleShoulderSide();
					m_phase = 1;
				}
				else if (m_phase == 1 && m_caseTime >= ShoulderSettleSeconds + ShoulderSwitchWaitSeconds) {
					const float side = m_targets.Camera->GetShoulderSide();
					const float distance = m_targets.Camera->GetCurrentDistance();
					const bool rightOk = m_recordedSide >= 0.99f && m_startPosition.x >= ShoulderMinLateral;
					const bool leftOk = side <= -0.99f && lateral <= -ShoulderMinLateral;
					const bool distanceOk = std::abs(distance - m_recordedDistance) <= ShoulderDistanceTolerance &&
						m_targets.Camera->GetAimBlend() <= 0.0f;
					// 次の項目のために、右へ戻しておく。
					m_targets.Camera->ToggleShoulderSide();
					FinishCase(rightOk && leftOk && distanceOk,
						Format("はじめは側 %.1f・横のずれ %.1f", m_recordedSide, m_startPosition.x) +
						Format("、替えた後は側 %.1f・横のずれ %.1f", side, lateral) +
						Format("、距離 %.1f → %.1f", m_recordedDistance, distance));
				}
				break;
			}
			case CaseKind::CoverBarrels: {
				PlayerController* player = m_targets.PlayerControl;
				// 段階0: 樽1本へ押し続けても入らないのを確かめ、2本目を東隣へ並べて、2本の真ん中の南へ置き直す → 1: 押し続けて入るのを確かめる。
				if (m_phase == 0 && m_caseTime >= NarrowCoverPushSeconds) {
					m_toggleResult = player->IsInCover();
					player->ExitCover();
					m_targets.BarrelB->SetPosition(CornerBoxCenter + Engine::Vector3(BarrelPairSpacing, 0.0f, 0.0f));
					PlacePlayer(CornerOuterStartPosition + Engine::Vector3(BarrelPairSpacing * 0.5f, 0.0f, 0.0f), false);
					player->SetScriptedInput(1.0f, 0.0f, false, true);
					m_phase = 1;
				}
				else if (m_phase == 1 && m_caseTime >= NarrowCoverPushSeconds + WideCoverPushSeconds) {
					const bool pairInCover = player->IsInCover();
					FinishCase(!m_toggleResult && pairInCover,
						std::string(m_toggleResult ? "樽 1 本でカバーに入ってしまった" : "樽 1 本では入らない") +
						(pairInCover ? "、2 本並べるとカバー中" : "、2 本並べてもカバーに入らない"));
				}
				break;
			}
			case CaseKind::CoverCornerInner:
			case CaseKind::CoverCornerOuter: {
				const bool outer = current.Kind == CaseKind::CoverCornerOuter;
				PlayerController* player = m_targets.PlayerControl;
				// 段階0: 押して入る → 1: 進む向き（内側は西、外側は東）へ押し続け、回り込みを見てから決めた時間で確かめる。
				if (m_phase == 0) {
					if (player->IsInCover()) {
						player->SetScriptedInput(0.0f, outer ? 1.0f : -1.0f, false, true);
						m_phase = 1;
						m_phaseTime = 0.0f;
					}
					else if (m_caseTime >= CoverEnteredCheckSeconds) {
						FinishCase(false, "カバーに入らない");
					}
					break;
				}
				m_phaseTime += deltaTime;
				m_toggleResult = m_toggleResult || m_targets.Cover->IsTurningCorner();	// 回り込みを見たか
				if (m_phaseTime < CornerCheckSeconds) {
					break;
				}
				// 内側の角: 西の壁（法線 +X）へ移って北を向く。外側の角: 箱の東の面（法線 +X）へ回って北を向く。
				const Engine::Vector3 position = m_targets.Player->GetPosition();
				const Engine::Vector3 normal = player->GetCoverNormal();
				const Engine::Vector3 facing = player->GetCoverFacing();
				const bool inCover = player->IsInCover();
				const bool faceOk = inCover && normal.Dot(Engine::Vector3::UnitX) >= 0.98f && facing.Dot(Engine::Vector3::UnitZ) >= 0.98f;
				const bool lowOk = !m_targets.Cover->IsLowCover() && !player->IsCrouching();	// 高い壁・箱なので立ったまま
				const bool positionOk = !outer || std::abs(position.x - CornerOuterExpectedX) <= CornerPositionTolerance;
				// 体の中心と前後の端から、壁へ向かう向き（-X）へレイを飛ばし、すべて当たれば体は全部陰。
				float front = 0.0f;
				float back = 0.0f;
				m_targets.Cover->GetBodyExtents(normal, facing, front, back);
				const float rayHeight = 45.0f;
				bool hiddenOk = inCover;
				for (const float offset : { 0.0f, front - CoverFigureEdgeInset, -(back - CoverFigureEdgeInset) }) {
					Engine::Collision::RaycastHit hit;
					hiddenOk = hiddenOk && Engine::Manager::ColliderManager::Instance().Raycast(
						position + facing * offset + Engine::Vector3(0.0f, rayHeight, 0.0f), -Engine::Vector3::UnitX, 40.0f,
						Engine::LayerMask::FromLayer(Engine::CollisionLayer::Wall), hit);
				}
				FinishCase(m_toggleResult && faceOk && lowOk && positionOk && hiddenOk,
					std::string(m_toggleResult ? "回り込んだ" : "回り込まない") +
					(inCover ? "、カバーのまま" : "、カバーが外れた") +
					Format("、壁の外向き (%.2f, %.2f)", normal.x, normal.z) + Format("・進む向き (%.2f, %.2f)", facing.x, facing.z) +
					Format("、位置 (%.1f, %.1f)", position.x, position.z) +
					(lowOk ? "、立ったまま" : "、しゃがんでいる") +
					(hiddenOk ? "、体の前後とも陰" : "、体が陰からはみ出している") +
					Format("（押し続けて %.1f 秒）", m_phaseTime));
				break;
			}
			case CaseKind::CoverLowExit: {
				PlayerController* player = m_targets.PlayerControl;
				if (m_phase == 0) {
					if (player->IsInCover()) {
						m_toggleResult = m_targets.Cover->IsLowCover() && player->IsCrouching();
						player->ClearScriptedInput();
						m_targets.Tranquilizer->SetScriptedAim(true);
						m_phase = 1;
						m_phaseTime = 0.0f;
					}
					else if (m_caseTime >= CoverEnteredCheckSeconds) {
						FinishCase(false, "低い物陰でカバーに入らない");
					}
					break;
				}
				m_phaseTime += deltaTime;
				if (m_phase == 1 && m_phaseTime >= CoverLeanCheckSeconds) {
					// 構えている間は立ち上がって、カバーのまま。
					m_note = (player->IsInCover() && !player->IsCrouching() && m_targets.Tranquilizer->IsAiming())
						? "構えると立ち上がった" : "構えても立ち上がらない";
					m_targets.Tranquilizer->SetScriptedAim(false);
					m_phase = 2;
					m_phaseTime = 0.0f;
				}
				else if (m_phase == 2 && m_phaseTime >= CoverLeanCheckSeconds) {
					m_note += (player->IsInCover() && player->IsCrouching()) ? "、離すとしゃがみに戻った" : "、離してもしゃがみに戻らない";
					player->SetScriptedInput(-1.0f, 0.0f, false, true);
					m_phase = 3;
					m_phaseTime = 0.0f;
				}
				else if (m_phase == 3 && m_phaseTime >= CoverEarlyCheckSeconds) {
					const bool exited = !player->IsInCover();
					const bool standing = !player->IsCrouching();
					FinishCase(m_toggleResult && m_note == "構えると立ち上がった、離すとしゃがみに戻った" && exited && standing,
						std::string(m_toggleResult ? "低い物陰としゃがんでカバーした、" : "低い物陰としゃがまなかった、") + m_note +
						(exited ? Format("、離れる方へ入力して %.2f 秒で抜けた", m_phaseTime) : "、抜けない") +
						(standing ? "、立ち姿勢に戻った" : "、しゃがんだまま"));
				}
				break;
			}
			case CaseKind::TranqNoAim:
				if (m_caseTime >= FireBlockedCheckSeconds) {
					const std::uint32_t shots = m_targets.Tranquilizer->GetShotCount() - m_startShotCount;
					const int ammo = m_targets.Tranquilizer->GetAmmo();
					FinishCase(shots == 0 && ammo == SpecTranquilizerAmmo && !m_targets.Tranquilizer->IsAiming(),
						Format("撃った回数 %.0f、残弾 %.0f", static_cast<double>(shots), static_cast<double>(ammo)));
				}
				break;
			case CaseKind::TranqHit: {
				const EnemyRefs& enemy = m_targets.Enemies[EnemyB];
				if (m_phase == 0) {
					if (AimAndFire(deltaTime)) {
						const PlayerTranquilizer::ShotResult& shot = m_targets.Tranquilizer->GetLastShot();
						// 撃ったフレームのうちに、発射音の届く半径を真横で確かめる。
						Engine::Vector3 heard;
						const bool insideHeard = Game::Manager::NoiseManager::Instance().FindNearestAudible(
							shot.Shooter + Engine::Vector3(current.Expected - NoiseRangeMargin, 0.0f, 0.0f), heard);
						const bool outsideHeard = Game::Manager::NoiseManager::Instance().FindNearestAudible(
							shot.Shooter + Engine::Vector3(current.Expected + NoiseRangeMargin, 0.0f, 0.0f), heard);
						const bool hitOk = shot.HitEnemy && shot.Enemy == enemy.Controller;
						const bool sleepOk = enemy.Controller->IsSleeping() &&
							std::abs(enemy.Controller->GetSleepRemaining() - SpecSleepSeconds) <= SleepTolerance;
						const bool ammoOk = m_targets.Tranquilizer->GetAmmo() == SpecTranquilizerAmmo - 1;
						const bool noiseOk = insideHeard && !outsideHeard;
						// 倒れる音を鳴らせる状態か（プレハブがパスを渡した時に読めているか）。
						const bool collapseSoundOk = enemy.Controller->HasCollapseSound();
						m_note = std::string(hitOk ? "鬼に当たった" : "鬼に当たらない") +
							Format("、眠りの残り %.2f 秒", enemy.Controller->GetSleepRemaining()) +
							Format("、残弾 %.0f", static_cast<double>(m_targets.Tranquilizer->GetAmmo())) +
							(noiseOk ? "、発射音は 145 で聞こえ 155 で聞こえない" : "、発射音の半径が違う") +
							(collapseSoundOk ? "、倒れる音を読めている" : "、倒れる音を読めていない");
						if (!(hitOk && sleepOk && ammoOk && noiseOk && collapseSoundOk)) {
							FinishCase(false, m_note);
							break;
						}
						// 眠っているEnemyをPlayerの方へ向け、見えるはずの距離でも視認係数が上がらないことを見る。
						enemy.Body->SetRotation(Engine::Quaternion::CreateFromYawPitchRoll(FaceBackward, 0.0f, 0.0f));
						m_phase = 1;
						m_phaseTime = 0.0f;
					}
					break;
				}
				m_phaseTime += deltaTime;
				m_maximumAwareness = (std::max)(m_maximumAwareness, enemy.Vision->GetVisibility());
				if (m_phaseTime >= SleepWatchSeconds) {
					const bool stillSleeping = enemy.Controller->IsSleeping();
					FinishCase(stillSleeping && m_maximumAwareness <= 0.0f,
						m_note + Format("。正面 150 で %.1f 秒、視認係数の最大 %.1f", SleepWatchSeconds, m_maximumAwareness) +
						(stillSleeping ? "、眠ったまま" : "、起きてしまった"));
				}
				break;
			}
			case CaseKind::TranqWake: {
				const EnemyRefs& enemy = m_targets.Enemies[EnemyB];
				if (m_phase == 0) {
					if (AimAndFire(deltaTime)) {
						if (!m_targets.Tranquilizer->GetLastShot().HitEnemy) {
							FinishCase(false, "鬼に当たらない");
							break;
						}
						// 眠りの時間を数えさせるため止めるのをやめる。起きた後にPlayerを見ないよう、視界の相手は外す。
						enemy.Controller->SetHalted(false);
						enemy.Vision->SetTarget(nullptr);
						// 倒れる音（膝・体）を鳴らした時刻を、ここから測る。
						m_soundMarks[0] = enemy.Controller->GetCollapseSoundPlayCount();
						m_soundTimes[0] = m_soundTimes[1] = -1.0f;
						m_phase = 1;
						m_phaseTime = 0.0f;
					}
					break;
				}
				m_phaseTime += deltaTime;
				if (m_phase == 1) {
					const std::uint32_t collapseSounds = enemy.Controller->GetCollapseSoundPlayCount() - m_soundMarks[0];
					if (m_soundTimes[0] < 0.0f && collapseSounds >= 1) {
						m_soundTimes[0] = m_phaseTime;
					}
					if (m_soundTimes[1] < 0.0f && collapseSounds >= 2) {
						m_soundTimes[1] = m_phaseTime;
					}
					if (!enemy.Controller->IsSleeping()) {
						// 起きたフレーム。警戒で、視認係数は起きた時の値（このフレームの下がる分だけ下がっている）。
						m_shotTime = m_phaseTime;
						m_maximumAwareness = enemy.Vision->GetVisibility();
						m_note = Format("%.2f 秒で起きた（期待 %.0f 秒）", m_shotTime, current.Expected) +
							(enemy.Controller->GetState() == EnemyController::State::Caution ? "、警戒になった" : "、警戒にならない") +
							Format("、視認係数 %.1f", m_maximumAwareness);
						m_phase = 2;
						m_phaseTime = 0.0f;
					}
					else if (m_phaseTime >= current.Expected + 1.0f) {
						FinishCase(false, Format("%.1f 秒たっても起きない", m_phaseTime));
					}
					break;
				}
				// 起きた後は、起き上がる間（動かない）を置いてから向きを変える。その分も待ってから見る。
				if (m_phaseTime >= WakeTurnCheckSeconds + m_targets.Enemies[EnemyB].Controller->GetWakeUpSeconds()) {
					// 撃たれた位置（Player）の方を向いているか。
					const Engine::Vector3 toShooter = ShooterPosition - enemy.Body->GetPosition();
					const Engine::Vector3 forward = Engine::Vector3::Transform(Engine::Vector3::UnitZ, enemy.Body->GetRotation());
					const float yawError = std::abs(DirectX::XMScalarModAngle(
						std::atan2(forward.x, forward.z) - std::atan2(toShooter.x, toShooter.z)));
					const bool wakeOk = std::abs(m_shotTime - current.Expected) <= SleepTolerance;
					const bool suspiciousOk = m_note.find("警戒になった") != std::string::npos &&
						m_maximumAwareness >= SpecWakeVisibility - 5.0f && m_maximumAwareness <= SpecWakeVisibility + 1.0f;
					const bool facingOk = yawError <= WakeFacingTolerance;
					// 倒れる音は、倒れるモーションで膝が床に着く時刻と、体が床に着く時刻に、1回ずつ鳴らす（眠った瞬間には鳴らさない）。
					const float kneeSeconds = enemy.Controller->GetCollapseKneeSeconds();
					const float bodySeconds = enemy.Controller->GetCollapseBodySeconds();
					const bool collapseOk =
						enemy.Controller->GetCollapseSoundPlayCount() - m_soundMarks[0] == 2 &&
						kneeSeconds > 0.0f && bodySeconds > kneeSeconds &&
						std::abs(m_soundTimes[0] - kneeSeconds) <= CollapseSoundTolerance &&
						std::abs(m_soundTimes[1] - bodySeconds) <= CollapseSoundTolerance;
					FinishCase(wakeOk && suspiciousOk && facingOk && collapseOk,
						m_note + Format("、起き上がってから %.1f 秒後に撃たれた方とのずれ %.1f 度", WakeTurnCheckSeconds,
							DirectX::XMConvertToDegrees(yawError)) +
						Format("、倒れる音は眠ってから %.2f 秒と %.2f 秒", m_soundTimes[0], m_soundTimes[1]) +
						Format("（期待 %.2f 秒・%.2f 秒）", kneeSeconds, bodySeconds));
				}
				break;
			}
			case CaseKind::TranqMiss:
				if (AimAndFire(deltaTime)) {
					const PlayerTranquilizer::ShotResult& shot = m_targets.Tranquilizer->GetLastShot();
					Engine::Vector3 heard;
					const bool insideHeard = Game::Manager::NoiseManager::Instance().FindNearestAudible(
						shot.Point + Engine::Vector3(current.Expected - NoiseRangeMargin, 0.0f, 0.0f), heard);
					const bool outsideHeard = Game::Manager::NoiseManager::Instance().FindNearestAudible(
						shot.Point + Engine::Vector3(current.Expected + NoiseRangeMargin, 0.0f, 0.0f), heard);
					const bool onFloor = shot.HitSurface && std::abs(shot.Point.y) <= 5.0f && shot.Point.z > ShooterPosition.z;
					FinishCase(onFloor && insideHeard && !outsideHeard,
						Format("当たった位置 (%.0f, %.1f, %.0f)", shot.Point.x, shot.Point.y, shot.Point.z) +
						(shot.HitSurface ? "、床に当たった" : "、床に当たらない") +
						(insideHeard ? "、着弾音は 295 で聞こえ" : "、着弾音が 295 で聞こえず") +
						(outsideHeard ? " 305 でも聞こえる" : " 305 で聞こえない"));
				}
				break;
			case CaseKind::TranqCooldown: {
				const std::uint32_t shots = m_targets.Tranquilizer->GetShotCount() - m_startShotCount;
				if (m_phase == 0) {
					if (AimAndFire(deltaTime)) {
						m_shotTime = m_caseTime;
						m_phase = 1;
					}
					break;
				}
				const float sinceFirst = m_caseTime - m_shotTime;
				if (m_phase == 1 && sinceFirst >= current.Expected - CooldownMargin) {
					m_targets.Tranquilizer->RequestFire();
					m_phase = 2;
				}
				else if (m_phase == 2) {
					// 間隔の少し手前での発射の要求は、次のフレームで断られているはず。
					m_note = shots == 1 ? Format("%.2f 秒後は撃てない", current.Expected - CooldownMargin)
						: Format("%.2f 秒後に撃ててしまった", current.Expected - CooldownMargin);
					m_isEarlyFireBlocked = shots == 1;
					m_phase = 3;
				}
				else if (m_phase == 3 && sinceFirst >= SecondFireDelay) {
					m_targets.Tranquilizer->RequestFire();
					m_phase = 4;
				}
				else if (m_phase == 4) {
					if (shots >= 2) {
						m_recordedDistance = sinceFirst;	// 2発目までの秒数
						m_phase = 5;
					}
					else if (sinceFirst >= SecondFireDelay + ShotTimeout) {
						FinishCase(false, m_note + Format("、%.2f 秒たっても2発目を撃てない", sinceFirst));
					}
				}
				else if (m_phase == 5 && sinceFirst >= EmptyFireDelay) {
					m_targets.Tranquilizer->RequestFire();
					m_phase = 6;
				}
				else if (m_phase == 6) {
					const int ammo = m_targets.Tranquilizer->GetAmmo();
					FinishCase(m_isEarlyFireBlocked && m_recordedDistance >= current.Expected &&
						shots == 2 && ammo == 0,
						m_note + Format("、2発目は %.2f 秒後、弾 0 で撃とうとして撃った回数 %.0f", m_recordedDistance,
							static_cast<double>(shots)) + Format("、残弾 %.0f", static_cast<double>(ammo)));
				}
				break;
			}
			case CaseKind::WeaponModel: {
				// 構えの姿勢へ混ざり切るのを待ってから見る秒数と、離してから消えるのを待つ秒数。
				constexpr float SettleSeconds = 0.6f;
				// 銃口の向きと体の前の向きの内積の下限（約25°以内）と、上下の傾きの上限。
				constexpr float MinimumForwardDot = 0.9f;
				constexpr float MaximumVerticalTilt = 0.35f;
				// 左の手のひらと、銃の上の添える点の間の距離の上限（ワールドの長さ）。腕を曲げて届かせるので、届いていればほぼ0。
				constexpr float MaximumSupportGap = 1.0f;
				CharacterFigure* figure = m_targets.PlayerFigure;
				if (!figure) {
					FinishCase(false, "主人公の見た目（CharacterFigure）が無い");
					break;
				}
				if (m_phase == 0 && m_caseTime >= SettleSeconds) {
					// 段階0: 構えた銃が見えていて、体の前を向いているか。
					const Engine::Vector3 forward = Engine::Vector3::Transform(Engine::Vector3::UnitZ, m_targets.Player->GetRotation());
					const Engine::Vector3 direction = figure->GetWeaponDirection();
					m_recordedDistance = direction.Dot(forward);
					m_minimumDistance = direction.y;
					m_startShotCount = figure->IsWeaponShown() ? 1u : 0u;
					// 構えている間の、左手と銃の距離（添えていなければ負）。
					m_recordedSide = figure->GetWeaponSupportGap();
					m_targets.Tranquilizer->SetScriptedAim(false);
					m_phase = 1;
				}
				else if (m_phase == 1 && m_caseTime >= SettleSeconds * 2.0f) {
					// 段階1: 離すと消えるか。Enemyは起きている間、ライフルを持っているか。
					const bool shownWhileAiming = m_startShotCount == 1u;
					const bool hiddenAfter = !figure->IsWeaponShown();
					Engine::GameObject* guardObject = m_targets.Enemies[EnemyB].Body ? m_targets.Enemies[EnemyB].Body->GetOwner() : nullptr;
					const CharacterFigure* guardFigure = guardObject ? guardObject->GetComponent<CharacterFigure>() : nullptr;
					const bool guardHolds = guardFigure && guardFigure->IsWeaponShown();
					// 左手が銃に届いているか（Playerは構えていた間、Enemyは今）。離した後のPlayerは、添えていない（負）こと。
					const float guardGap = guardFigure ? guardFigure->GetWeaponSupportGap() : -1.0f;
					const bool playerSupports = m_recordedSide >= 0.0f && m_recordedSide <= MaximumSupportGap;
					const bool guardSupports = guardGap >= 0.0f && guardGap <= MaximumSupportGap;
					const bool releasedAfter = figure->GetWeaponSupportGap() < 0.0f;
					FinishCase(shownWhileAiming && m_recordedDistance >= MinimumForwardDot &&
						std::abs(m_minimumDistance) <= MaximumVerticalTilt && hiddenAfter && guardHolds &&
						playerSupports && guardSupports && releasedAfter,
						std::string(shownWhileAiming ? "構えると銃が出た" : "構えても銃が出ない") +
						Format("、銃口と体の前の向きの内積 %.2f（%.2f 以上で合格）、上下の傾き %.2f", m_recordedDistance, MinimumForwardDot, m_minimumDistance) +
						(hiddenAfter ? "、離すと消えた" : "、離しても消えない") +
						(guardHolds ? "、警備兵はライフルを持っている" : "、警備兵がライフルを持っていない") +
						Format("、左手と銃の距離 プレイヤー %.2f・警備兵 %.2f（0〜%.1f で合格）", m_recordedSide, guardGap, MaximumSupportGap) +
						(releasedAfter ? "、離すと左手も離れた" : "、離しても左手が添えられたまま"));
				}
				break;
			}
			case CaseKind::WeaponAimPitch: {
				// 構えの姿勢へ混ざり切るのを待ってから見る秒数。
				constexpr float SettleSeconds = 0.6f;
				// 銃口の上下の傾き（向きのy）の下限（30°は0.5。モーションの銃の傾きのぶん余裕を見る）と、
				// 銃口の向きと視点の向きの内積の下限（約25°以内）。
				constexpr float MinimumTilt = 0.3f;
				constexpr float MinimumViewDot = 0.9f;
				CharacterFigure* figure = m_targets.PlayerFigure;
				if (!figure) {
					FinishCase(false, "主人公の見た目（CharacterFigure）が無い");
					break;
				}
				// 検証中にマウスでカメラが回っても、毎フレームそろえ直す。
				m_targets.Camera->SetViewAngles(m_viewYaw, m_viewPitch);
				if (m_phase == 0 && m_caseTime >= SettleSeconds) {
					// 段階0: 下を向いた時の、銃口の上下の傾きと、視点の向きとの内積。
					const Engine::Vector3 direction = figure->GetWeaponDirection();
					m_recordedDistance = direction.y;
					m_minimumDistance = direction.Dot(m_targets.Camera->GetForward());
					m_viewPitch = -m_viewPitch;
					m_targets.Camera->SetViewAngles(m_viewYaw, m_viewPitch);
					m_phase = 1;
				}
				else if (m_phase == 1 && m_caseTime >= SettleSeconds * 2.0f) {
					// 段階1: 上を向いた時も同じく見る。
					const Engine::Vector3 direction = figure->GetWeaponDirection();
					const float upTilt = direction.y;
					const float upDot = direction.Dot(m_targets.Camera->GetForward());
					m_targets.Tranquilizer->SetScriptedAim(false);
					m_viewPitch = 0.0f;
					m_targets.Camera->SetViewAngles(m_viewYaw, m_viewPitch);
					FinishCase(figure->IsWeaponShown() && m_recordedDistance <= -MinimumTilt && upTilt >= MinimumTilt &&
						m_minimumDistance >= MinimumViewDot && upDot >= MinimumViewDot,
						Format("下を向くと銃口の傾き %.2f・視点との内積 %.2f", m_recordedDistance, m_minimumDistance) +
						Format("、上を向くと銃口の傾き %.2f・視点との内積 %.2f", upTilt, upDot) +
						Format("（傾きは ±%.1f 以上、内積は %.2f 以上で合格）", MinimumTilt, MinimumViewDot));
				}
				break;
			}
			case CaseKind::AimFastTurn: {
				// 構えの寄りと歩き出しが落ち着くのを待つ秒数と、視点を回し続ける秒数。
				constexpr float SettleSeconds = 0.5f;
				constexpr float SpinSeconds = 1.5f;
				// 視点を回す速さ（ラジアン/秒）。体の向きを変える速さの上限（毎秒540°）の2倍。
				constexpr float SpinSpeed = Engine::PI * 6.0f;
				// 回している間の、体とカメラの水平の向きの差の上限（度）と、再生の速さの揺れの上限。
				constexpr float MaximumLagDegrees = 1.0f;
				constexpr float MaximumSpeedChange = 0.02f;
				// 構えを離して後ろを向き、構え直すまで待つ秒数と、構え直して向き直るのを待つ秒数。
				constexpr float ReleaseSeconds = 0.3f;
				constexpr float RealignSeconds = 0.6f;
				// 構え直した次のフレームに、まだ残っているはずの差の下限（度）と、向き直った後の差の上限（度）。
				constexpr float MinimumStartGapDegrees = 90.0f;
				constexpr float MaximumRealignedDegrees = 1.0f;
				PlayerController* player = m_targets.PlayerControl;
				PlayerCamera* camera = m_targets.Camera;
				CharacterFigure* figure = m_targets.PlayerFigure;
				if (!figure) {
					FinishCase(false, "主人公の見た目（CharacterFigure）が無い");
					break;
				}
				// 体（Transform）とカメラの水平の向きの差（度）。
				const auto bodyCameraGap = [this, camera]() {
					const Engine::Vector3 body = Engine::Vector3::Transform(Engine::Vector3::UnitZ, m_targets.Player->GetRotation());
					const Engine::Vector3 view = camera->GetForward();
					return std::abs(DirectX::XMConvertToDegrees(DirectX::XMScalarModAngle(
						std::atan2(body.x, body.z) - std::atan2(view.x, view.z))));
				};
				if (m_phase == 0) {
					player->SetScriptedInput(1.0f, 0.0f, false, false);
					if (m_caseTime >= SettleSeconds) {
						m_recordedDistance = figure->GetPlaybackSpeed();	// 回し始めの再生の速さ
						m_recordedSide = 0.0f;	// 回している間の、再生の速さの揺れの最大
						m_phase = 1;
					}
				}
				else if (m_phase == 1) {
					// 回している間：前のフレームに足した回転が、このフレームの体に表れているので、ここで差を測ってから次の分を足す。
					m_maximumAwareness = (std::max)(m_maximumAwareness, bodyCameraGap());
					m_recordedSide = (std::max)(m_recordedSide, std::abs(figure->GetPlaybackSpeed() - m_recordedDistance));
					camera->AddLookInput(SpinSpeed * deltaTime, 0.0f);
					if (m_caseTime >= SettleSeconds + SpinSeconds) {
						player->SetScriptedInput(0.0f, 0.0f, false, false);
						m_targets.Tranquilizer->SetScriptedAim(false);
						m_phase = 2;
					}
				}
				else if (m_phase == 2 && m_caseTime >= SettleSeconds + SpinSeconds + ReleaseSeconds) {
					// 構えていない間に、体の後ろを向く。
					const Engine::Vector3 body = Engine::Vector3::Transform(Engine::Vector3::UnitZ, m_targets.Player->GetRotation());
					camera->SetViewAngles(DirectX::XMScalarModAngle(std::atan2(body.x, body.z) + Engine::PI), 0.0f);
					m_targets.Tranquilizer->SetScriptedAim(true);
					m_phase = 3;
				}
				else if (m_phase == 3) {
					// 構え直した次のフレーム：一瞬で振り向かず、まだ大きく差が残っているか。
					m_minimumDistance = bodyCameraGap();
					m_phase = 4;
				}
				else if (m_phase == 4 && m_caseTime >= SettleSeconds + SpinSeconds + ReleaseSeconds + RealignSeconds) {
					const float realigned = bodyCameraGap();
					const bool spinOk = m_maximumAwareness <= MaximumLagDegrees && m_recordedSide <= MaximumSpeedChange;
					const bool realignOk = m_minimumDistance >= MinimumStartGapDegrees && realigned <= MaximumRealignedDegrees;
					FinishCase(spinOk && realignOk,
						Format("毎秒 %.0f 度で回す間の体とカメラの差 最大 %.2f 度（%.1f 度以内で合格）", DirectX::XMConvertToDegrees(SpinSpeed), m_maximumAwareness, MaximumLagDegrees) +
						Format("、歩くモーションの再生の速さの揺れ %.3f（%.2f 以内）", m_recordedSide, MaximumSpeedChange) +
						Format("、後ろを向いて構え直した次のフレームの差 %.1f 度（%.0f 度以上）", m_minimumDistance, MinimumStartGapDegrees) +
						Format("、%.1f 秒後 %.2f 度（%.1f 度以内）", RealignSeconds, realigned, MaximumRealignedDegrees));
				}
				break;
			}
			case CaseKind::AimSteadyArms: {
				// 入力の並び（カメラの向きを基準にした前・右）と、1つの入力を続ける秒数。最初の止まっている間に構えが落ち着く。
				struct Step { float Forward; float Right; const char* Name; };
				static constexpr Step Steps[] = {
					{ 0.0f, 0.0f, "止まる" }, { 1.0f, 0.0f, "前" }, { 0.0f, 0.0f, "止まる" }, { -1.0f, 0.0f, "後ろ" }, { 0.0f, 0.0f, "止まる" },
					{ 0.0f, 1.0f, "右" }, { -1.0f, 0.0f, "後ろ" }, { 1.0f, 0.0f, "前" }, { 0.0f, 0.0f, "止まる" },
				};
				constexpr int StepCount = static_cast<int>(sizeof(Steps) / sizeof(Steps[0]));
				constexpr float StepSeconds = 0.8f;
				// 銃の向きの変わり方を見る間隔（秒）と、その間に変わってよい角度の上限（度）。
				// 直す前は、後ろ歩きから止まる時に約13°、右から後ろへ替える時に約7°変わっていた。直した後は約1°。
				constexpr float WindowSeconds = 0.06f;
				constexpr float MaximumTurnDegrees = 2.5f;
				CharacterFigure* figure = m_targets.PlayerFigure;
				if (!figure) {
					FinishCase(false, "主人公の見た目（CharacterFigure）が無い");
					break;
				}
				const int stepIndex = (std::min)(static_cast<int>(m_caseTime / StepSeconds), StepCount - 1);
				const Step& step = Steps[stepIndex];
				m_targets.PlayerControl->SetScriptedInput(step.Forward, step.Right, false, false);
				if (m_caseTime >= StepSeconds) {
					// 最初の止まっている間（構えが落ち着くまで）は測らない。
					const Engine::Vector3 direction = figure->GetWeaponDirection();
					m_weaponDirectionHistory.emplace_back(m_caseTime, direction);
					while (m_weaponDirectionHistory.size() > 1 && m_caseTime - m_weaponDirectionHistory.front().first > WindowSeconds) {
						m_weaponDirectionHistory.erase(m_weaponDirectionHistory.begin());
					}
					for (const auto& entry : m_weaponDirectionHistory) {
						const float turn = DirectX::XMConvertToDegrees(std::acos(std::clamp(entry.second.Dot(direction), -1.0f, 1.0f)));
						if (turn > m_maximumAwareness) {
							m_maximumAwareness = turn;
							m_note = Steps[(std::max)(stepIndex - 1, 0)].Name + std::string("から") + step.Name;
						}
					}
				}
				if (m_caseTime >= StepSeconds * StepCount) {
					m_targets.PlayerControl->SetScriptedInput(0.0f, 0.0f, false, false);
					FinishCase(m_maximumAwareness <= MaximumTurnDegrees,
						Format("%.2f 秒の間に銃の向きが変わった角度の最大 %.2f 度（", WindowSeconds, m_maximumAwareness) + m_note +
						Format(" の時。%.1f 度以内で合格）", MaximumTurnDegrees));
				}
				break;
			}
			case CaseKind::CameraAimPitchLimit: {
				// 視点が止まる角度へ着き、構えの姿勢へ混ざり切るのを待ってから見る秒数。
				constexpr float SettleSeconds = 0.6f;
				// 視線の上下（前の向きのy）と、止まるはずの角度のsinとの差の上限と、銃口の向きと視点の向きの内積の下限（約25°以内）。
				constexpr float TiltTolerance = 0.03f;
				constexpr float MinimumViewDot = 0.9f;
				// 上へ回す量（ラジアン）。下の端（軌道の角度で最大 +80°）から回しても、上の端を越える大きさ。
				constexpr float LookUpAmount = -3.0f;
				CharacterFigure* figure = m_targets.PlayerFigure;
				PlayerCamera* camera = m_targets.Camera;
				if (!figure) {
					FinishCase(false, "主人公の見た目（CharacterFigure）が無い");
					break;
				}
				const float limit = figure->GetAimViewPitchLimit();
				if (m_phase == 0 && m_caseTime >= SettleSeconds) {
					// 段階0: 下の端へ向けて構えた時、視線は曲がる範囲の下の端で止まり、銃口も視点を向くか。
					m_recordedDistance = camera->GetForward().y;
					m_minimumDistance = figure->GetWeaponDirection().Dot(camera->GetForward());
					camera->AddLookInput(0.0f, LookUpAmount);
					m_phase = 1;
				}
				else if (m_phase == 1 && m_caseTime >= SettleSeconds * 2.0f) {
					// 段階1: 上へ大きく回しても、曲がる範囲の上の端で止まるか。
					m_recordedSide = camera->GetForward().y;
					m_maximumAwareness = figure->GetWeaponDirection().Dot(camera->GetForward());
					m_targets.Tranquilizer->SetScriptedAim(false);
					m_phase = 2;
				}
				else if (m_phase == 2 && m_caseTime >= SettleSeconds * 3.0f) {
					// 構えを離した後（カメラが構えていないと知った後）に、上へ大きく回す。
					camera->AddLookInput(0.0f, LookUpAmount);
					m_phase = 3;
				}
				else if (m_phase == 3 && m_caseTime >= SettleSeconds * 4.0f) {
					// 段階3: 離した後は、ふだんの上の端（下限の軌道角）まで回るか。
					const float releasedTilt = camera->GetForward().y;
					const float expectedTilt = std::sin(limit);
					const float expectedReleased = std::sin(-camera->GetMinPitch());
					const bool hasLimit = limit >= 0.0f && limit < -camera->GetMinPitch();
					const bool downOk = std::abs(m_recordedDistance + expectedTilt) <= TiltTolerance && m_minimumDistance >= MinimumViewDot;
					const bool upOk = std::abs(m_recordedSide - expectedTilt) <= TiltTolerance && m_maximumAwareness >= MinimumViewDot;
					const bool releasedOk = std::abs(releasedTilt - expectedReleased) <= TiltTolerance;
					FinishCase(hasLimit && downOk && upOk && releasedOk,
						Format("止まる角度 %.1f 度（視線の傾き ±%.2f）", DirectX::XMConvertToDegrees(limit), expectedTilt) +
						Format("、構えて下の端 %.2f・銃口と視点の内積 %.2f", m_recordedDistance, m_minimumDistance) +
						Format("、構えて上へ回す %.2f・内積 %.2f", m_recordedSide, m_maximumAwareness) +
						Format("、離して上へ回す %.2f（期待 %.2f）", releasedTilt, expectedReleased));
				}
				break;
			}
			case CaseKind::CameraAimFraming: {
				// 構えの寄り（切り替えの秒数）が終わるのを待ってから見る秒数。
				constexpr float SettleSeconds = 0.8f;
				constexpr float AngleTolerance = 1.0e-3f;
				constexpr float HeightTolerance = 0.5f;
				PlayerCamera* camera = m_targets.Camera;
				const float height = camera->GetLookAt().y - m_targets.Player->GetPosition().y;
				if (m_phase == 0 && m_caseTime >= SettleSeconds) {
					// 段階0: 構えている間の、画角と見る高さ。
					m_recordedDistance = camera->GetEffectiveFieldOfView();
					m_minimumDistance = height;
					m_targets.Tranquilizer->SetScriptedAim(false);
					m_phase = 1;
				}
				else if (m_phase == 1 && m_caseTime >= SettleSeconds * 2.0f) {
					// 段階1: 離すと、ふだんの画角と高さへ戻るか。
					const float baseFieldOfView = camera->GetFieldOfView();
					const float aimFieldOfView = camera->GetAimFieldOfView();
					const bool zoomed = aimFieldOfView < baseFieldOfView - AngleTolerance &&
						std::abs(m_recordedDistance - aimFieldOfView) <= AngleTolerance;
					const bool raised = std::abs(m_minimumDistance - camera->GetAimLookAtHeight()) <= HeightTolerance;
					const bool restored = std::abs(camera->GetEffectiveFieldOfView() - baseFieldOfView) <= AngleTolerance &&
						std::abs(height - camera->GetLookAtOffset().y) <= HeightTolerance;
					FinishCase(zoomed && raised && restored,
						Format("構え中の画角 %.1f 度（構えの画角 %.1f 度、ふだん %.1f 度）", DirectX::XMConvertToDegrees(m_recordedDistance),
							DirectX::XMConvertToDegrees(aimFieldOfView), DirectX::XMConvertToDegrees(baseFieldOfView)) +
						Format("、構え中の見る高さ %.1f（構えの高さ %.1f）", m_minimumDistance, camera->GetAimLookAtHeight()) +
						Format("、離した後の画角 %.1f 度・見る高さ %.1f（ふだんの高さ %.1f）",
							DirectX::XMConvertToDegrees(camera->GetEffectiveFieldOfView()), height, camera->GetLookAtOffset().y));
				}
				break;
			}
			case CaseKind::CameraSmoothing: {
				// 落ち着くのを待つ秒数、視点を一度に回す量、Playerを一度に動かす量（小さく動かす・置き直す）。
				constexpr float SettleSeconds = 0.5f;
				constexpr float LookStep = 0.5f;
				const Engine::Vector3 SmallMove(0.0f, 0.0f, -30.0f);
				const Engine::Vector3 FarMove(0.0f, 0.0f, 200.0f);
				// 1フレームで動いてよい割合の上限（これより動いたら、飛んだとみなす）と、追い付いたとみなす差。
				constexpr float MaximumStepRatio = 0.85f;
				constexpr float ConvergedAngle = 0.005f;
				constexpr float ConvergedDistance = 0.5f;
				// 置き直しとみなす距離（PlayerCameraのFollowSnapDistance）より、遠くへ動かせたか。
				constexpr float SnapDistance = 120.0f;
				PlayerCamera* camera = m_targets.Camera;
				const Engine::Vector3 position = m_targets.Player->GetPosition();
				const float followGap = HorizontalDistance(camera->GetFollowPosition(), position);
				m_phaseTime += deltaTime;
				if (m_phase == 0 && m_caseTime >= SettleSeconds) {
					// 段階0: マウスの代わりに、視点を一度に回す。
					m_cameraStartYaw = camera->GetViewYaw();
					camera->AddLookInput(LookStep, 0.0f);
					m_phase = 1;
				}
				else if (m_phase == 1) {
					// 段階1: 次のフレーム。少しだけ回っていて、一度に回り切ってはいないこと。
					const float turned = std::abs(DirectX::XMScalarModAngle(camera->GetViewYaw() - m_cameraStartYaw));
					const bool ok = turned > LookStep * 0.01f && turned < LookStep * MaximumStepRatio;
					m_isCameraSmoothOk = m_isCameraSmoothOk && ok;
					m_note = Format("回した次のフレームの回り方 %.3f（目標 %.2f の %.0f%%）", turned, LookStep, turned / LookStep * 100.0f);
					m_phase = 2;
					m_phaseTime = 0.0f;
				}
				else if (m_phase == 2 && m_phaseTime >= SettleSeconds) {
					// 段階2: 目標の向き（回す前 ＋ 回した量）へ追い付いたか。次に、Playerを少しだけ動かす。
					const float error = std::abs(DirectX::XMScalarModAngle(camera->GetViewYaw() - m_cameraStartYaw - LookStep));
					m_isCameraSmoothOk = m_isCameraSmoothOk && error <= ConvergedAngle;
					m_note += Format("、%.1f 秒後の向きのずれ %.4f", SettleSeconds, error);
					m_startPosition = position;
					m_targets.Player->SetPosition(position + SmallMove);
					m_phase = 3;
				}
				else if (m_phase == 3) {
					// 段階3: 次のフレーム。追う位置が、動かした先へ少し寄っていて、一度に着いてはいないこと。
					m_cameraMoved = HorizontalDistance(position, m_startPosition);
					const bool ok = m_cameraMoved > 1.0f && followGap > m_cameraMoved * (1.0f - MaximumStepRatio) && followGap < m_cameraMoved * 0.99f;
					m_isCameraSmoothOk = m_isCameraSmoothOk && ok;
					m_note += Format("。%.1f 動かした次のフレームの、追う位置の残り %.1f", m_cameraMoved, followGap);
					m_phase = 4;
					m_phaseTime = 0.0f;
				}
				else if (m_phase == 4 && m_phaseTime >= SettleSeconds) {
					// 段階4: 追い付いたか。次に、遠くへ置き直す。
					m_isCameraSmoothOk = m_isCameraSmoothOk && followGap <= ConvergedDistance;
					m_note += Format("、%.1f 秒後の残り %.2f", SettleSeconds, followGap);
					m_startPosition = position;
					m_targets.Player->SetPosition(position + FarMove);
					m_phase = 5;
				}
				else if (m_phase == 5) {
					// 段階5: 次のフレーム。遠くへ置き直した時は、滑らかに追わずに、もう合っていること。
					const float moved = HorizontalDistance(position, m_startPosition);
					const bool ok = moved > SnapDistance && followGap <= ConvergedDistance;
					FinishCase(m_isCameraSmoothOk && ok,
						m_note + Format("。%.0f 置き直した次のフレームの残り %.2f", moved, followGap));
				}
				break;
			}
			case CaseKind::ProneControl: {
				PlayerController* player = m_targets.PlayerControl;
				using Transition = PlayerController::PostureTransition;
				// 段階ごとに確かめ、外れた所を記録する（最後にまとめて合否を出す）。
				const auto check = [this](bool ok, const char* what) {
					if (!ok) {
						m_isProneOk = false;
						m_note += std::string(m_note.empty() ? "" : "、") + what;
					}
				};
				m_phaseTime += deltaTime;
				const auto nextPhase = [this]() {
					++m_phase;
					m_phaseTime = 0.0f;
				};
				// 伏せる・起きる途中に動いた距離の最大を記録する。
				if (player->IsChangingPosture()) {
					m_proneLockedMove = (std::max)(m_proneLockedMove,
						HorizontalDistance(m_targets.Player->GetPosition(), m_pronePosition));
				}
				else {
					m_pronePosition = m_targets.Player->GetPosition();
				}
				if (m_caseTime >= ProneTimeout * 4.0f) {
					FinishCase(false, Format("%.1f 秒で終わらない（段階 %.0f）", m_caseTime, static_cast<double>(m_phase)) +
						(m_note.empty() ? "" : "：" + m_note));
					break;
				}
				switch (m_phase) {
				case 0:	// 立った所で押す。
					player->SetScriptedCrouchButton(true);
					nextPhase();
					break;
				case 1:	// 押した瞬間にしゃがみ始めている。短く離す。
					if (m_phaseTime >= ProneTapSeconds) {
						check(player->IsCrouching() && !player->IsProne(), "立ちで押してもしゃがまない");
						player->SetScriptedCrouchButton(false);
						nextPhase();
					}
					break;
				case 2:	// 短押しなので、しゃがんだまま。もう一度押す。
					if (m_phaseTime >= ProneTapSeconds) {
						check(player->IsCrouching() && !player->IsProne(), "立ちからの短押しでしゃがみにならない");
						player->SetScriptedCrouchButton(true);
						nextPhase();
					}
					break;
				case 3:	// しゃがんだ所で押している間は、まだ立たない。短く離す。
					check(player->IsCrouching(), "しゃがみで押した瞬間に立った");
					if (m_phaseTime >= ProneTapSeconds) {
						player->SetScriptedCrouchButton(false);
						nextPhase();
					}
					break;
				case 4:	// しゃがみからの短押しで立つ。立った所で長押しする。
					if (m_phaseTime >= ProneTapSeconds) {
						check(!player->IsCrouching() && !player->IsProne(), "しゃがみからの短押しで立たない");
						player->SetScriptedCrouchButton(true);
						nextPhase();
					}
					break;
				case 5:	// 長押しで伏せる。伏せ始めたら、前へ歩く入力と構えを入れる（どちらも効かないはず）。
					if (player->IsProne()) {
						check(player->GetPostureTransition() == Transition::ToProne, "伏せる移り変わりにならない");
						check(m_phaseTime >= SpecProneHoldSeconds - 0.05f && m_phaseTime <= SpecProneHoldSeconds + 0.15f, "長押しの秒数が違う");
						m_recordedDistance = m_phaseTime;
						player->SetScriptedCrouchButton(false);
						player->SetScriptedInput(1.0f, 0.0f, false, true);
						m_targets.Tranquilizer->SetScriptedAim(true);
						nextPhase();
					}
					else if (m_phaseTime >= ProneTimeout) {
						check(false, "長押ししても伏せない");
						FinishCase(false, m_note);
					}
					else {
						check(player->IsCrouching(), "長押しの途中でしゃがんでいない");
					}
					break;
				case 6:	// 伏せる途中は動かず、構えられない。終わったら匍匐で這い進む。
					check(!m_targets.Tranquilizer->IsAiming(), "伏せる途中に構えた");
					if (!player->IsChangingPosture()) {
						check(player->IsProne(), "伏せ終えても匍匐でない");
						m_startPosition = m_targets.Player->GetPosition();
						m_startStepCount = m_targets.Footsteps->GetStepCount();
						nextPhase();
					}
					else if (m_phaseTime >= ProneTimeout) {
						check(false, "伏せる途中が終わらない");
						FinishCase(false, m_note);
					}
					break;
				case 7:	// 匍匐中は構えられず、足音も物音も出ない。這い進んだら、短押しで起きる。
					check(!m_targets.Tranquilizer->IsAiming(), "匍匐中に構えた");
					check(m_targets.Footsteps->GetCurrentNoiseRadius() <= 0.0f, "匍匐で物音が出た");
					if (m_phaseTime >= ProneCrawlSeconds) {
						check(HorizontalDistance(m_targets.Player->GetPosition(), m_startPosition) > SpecProneSpeed * 0.5f,
							"匍匐で前へ進まない");
						check(m_targets.Footsteps->GetStepCount() == m_startStepCount, "匍匐で足音を鳴らした");
						m_targets.Tranquilizer->SetScriptedAim(false);
						player->SetScriptedInput(0.0f, 0.0f, false, true);
						player->SetScriptedCrouchButton(true);
						nextPhase();
					}
					break;
				case 8:	// 匍匐からの短押しで、しゃがみへ起きる。起き終えたら、しゃがみから長押しする。
					if (m_phaseTime >= ProneTapSeconds) {
						player->SetScriptedCrouchButton(false);
					}
					if (m_phaseTime >= ProneTapSeconds && !player->IsChangingPosture()) {
						check(player->IsCrouching() && !player->IsProne(), "匍匐からの短押しでしゃがみに戻らない");
						player->SetScriptedCrouchButton(true);
						nextPhase();
					}
					else if (m_phaseTime >= ProneTimeout) {
						check(false, "しゃがみへ起きる途中が終わらない");
						FinishCase(false, m_note);
					}
					break;
				case 9:	// しゃがみからの長押しでも、立たずに伏せる。伏せ終えたら、Shiftで前へ走る入力を入れる。
					if (!player->IsProne()) {
						check(player->IsCrouching(), "しゃがみからの長押しの途中で立った");
					}
					if (player->IsProne() && !player->IsChangingPosture()) {
						player->SetScriptedCrouchButton(false);
						player->SetScriptedInput(1.0f, 0.0f, true, true);
						nextPhase();
					}
					else if (m_phaseTime >= ProneTimeout) {
						check(false, "しゃがみからの長押しで伏せない");
						FinishCase(false, m_note);
					}
					break;
				case 10:	// Shiftで走ると、まず立ち上がる（途中は動かない）。
					if (player->GetPostureTransition() == Transition::ProneToStand) {
						nextPhase();
					}
					else if (m_phaseTime >= ProneTapSeconds * 3.0f) {
						check(false, "匍匐中にShiftで走っても立ち上がらない");
						FinishCase(false, m_note);
					}
					break;
				case 11:	// 立ち上がった後は走る。
					if (!player->IsChangingPosture() && m_phaseTime >= ProneTapSeconds) {
						check(player->IsRunning() && !player->IsProne() && !player->IsCrouching(), "立ち上がった後に走らない");
						check(m_proneLockedMove <= ProneLockedMoveTolerance, "伏せる・起きる途中に動いた");
						FinishCase(m_isProneOk,
							Format("伏せるまで %.2f 秒押した、伏せる・起きる途中に動いた距離の最大 %.2f", m_recordedDistance, m_proneLockedMove) +
							(m_note.empty() ? "、全段階どおり" : "：" + m_note));
					}
					else if (m_phaseTime >= ProneTimeout) {
						check(false, "立ち上がる途中が終わらない");
						FinishCase(false, m_note);
					}
					break;
				default:
					break;
				}
				break;
			}
			case CaseKind::MotionBlocked: {
				// 壁に着いて止まるまで待つ秒数と、その後に測る秒数。測る間に動いてよい距離（押し戻しのずれ）。
				constexpr float SettleSeconds = 1.5f;
				constexpr float MeasureSeconds = 0.5f;
				constexpr float MaxBlockedMove = 2.0f;
				PlayerController* player = m_targets.PlayerControl;
				CharacterFigure* figure = m_targets.PlayerFigure;
				m_phaseTime += deltaTime;
				// 段階0・2・4は、壁に着いて止まるのを待つ。段階1・3・5は、止まっている間のモーションの進む速さを測る。
				if (m_phase % 2 == 0) {
					if (m_phaseTime >= SettleSeconds) {
						m_startPosition = m_targets.Player->GetPosition();
						m_recordedDistance = 1.0e9f;
						m_maximumAwareness = 0.0f;
						++m_phase;
						m_phaseTime = 0.0f;
					}
					break;
				}
				// 測る間の、モーションの進む速さの最小と最大。
				m_recordedDistance = (std::min)(m_recordedDistance, figure->GetMotionGroundSpeed());
				m_maximumAwareness = (std::max)(m_maximumAwareness, figure->GetMotionGroundSpeed());
				if (m_phaseTime < MeasureSeconds) {
					break;
				}
				const float moved = HorizontalDistance(m_targets.Player->GetPosition(), m_startPosition);
				const auto record = [this](bool ok, const std::string& what) {
					m_isProneOk = m_isProneOk && ok;
					m_note += std::string(m_note.empty() ? "" : "、") + what + (ok ? "" : "（外れ）");
				};
				if (m_phase == 1) {
					record(moved <= MaxBlockedMove && m_recordedDistance >= SpecRunSpeed * 0.9f,
						Format("壁へ走り込み：動いた距離 %.1f、モーションの進む速さ %.0f 以上", moved, m_recordedDistance));
					// 同じ所で北を向いて伏せ、北へ這わせる（頭が壁の手前で止まる）。
					player->SetProne(true);
					player->SetScriptedInput(1.0f, 0.0f, false, true);
				}
				else if (m_phase == 3) {
					record(moved <= MaxBlockedMove && m_recordedDistance >= SpecProneSpeed * 0.9f,
						Format("壁へ這い寄り：動いた距離 %.1f、モーションの進む速さ %.0f 以上", moved, m_recordedDistance));
					// 入力をやめる。
					player->SetScriptedInput(0.0f, 0.0f, false, true);
				}
				else {
					record(m_maximumAwareness <= 0.0f, Format("入力をやめた後のモーションの進む速さ %.0f", m_maximumAwareness));
					FinishCase(m_isProneOk, m_note);
					break;
				}
				++m_phase;
				m_phaseTime = 0.0f;
				break;
			}
			case CaseKind::WallStep: {
				// 壁に着いて止まるまで待つ秒数と、壁の中へ置いた後に押し戻しを待つ秒数。押し戻された後に、元の位置からずれてよい距離。
				constexpr float SettleSeconds = 1.5f;
				constexpr float ResolveSeconds = 0.3f;
				constexpr float MaxOffset = 2.0f;
				m_phaseTime += deltaTime;
				if (m_phase == 0) {
					if (m_phaseTime >= SettleSeconds) {
						// 入力をやめ、壁に付いた位置から、走る速さ × 1フレームの時間の上限だけ北（壁の中）へ置く。
						m_targets.PlayerControl->SetScriptedInput(0.0f, 0.0f, false, true);
						m_startPosition = m_targets.Player->GetPosition();
						m_recordedDistance = SpecRunSpeed * Game::MaxFrameDeltaTime;
						m_targets.Player->SetPosition(m_startPosition + Engine::Vector3(0.0f, 0.0f, m_recordedDistance));
						m_phase = 1;
						m_phaseTime = 0.0f;
					}
					break;
				}
				if (m_phaseTime < ResolveSeconds) {
					break;
				}
				// 抜けた時は、壁の向こう側（北）へ押し出されて、元の位置から大きく離れる。
				const float offset = HorizontalDistance(m_targets.Player->GetPosition(), m_startPosition);
				FinishCase(offset <= MaxOffset,
					Format("壁に付いた所から壁の中へ %.1f（毎秒 %.0f × 上限 %.2f 秒）置いた", m_recordedDistance, SpecRunSpeed, Game::MaxFrameDeltaTime) +
					Format("、押し戻された後の、元の位置からのずれ %.1f", offset));
				break;
			}
			case CaseKind::ProneWall: {
				PlayerController* player = m_targets.PlayerControl;
				m_phaseTime += deltaTime;
				const float front = player->GetProneBodyFront();
				const auto record = [this](bool ok, const std::string& what) {
					if (!ok) {
						m_isProneOk = false;
					}
					m_note += std::string(m_note.empty() ? "" : "、") + what + (ok ? "" : "（外れ）");
				};
				// Playerの足元から北の壁までの距離（伏せた体と同じ高さのレイ）。
				const auto wallDistance = [this]() {
					Engine::Collision::RaycastHit hit;
					return Engine::Manager::ColliderManager::Instance().Raycast(
						m_targets.Player->GetPosition() + Engine::Vector3(0.0f, ProneWallRayHeight, 0.0f), Engine::Vector3::UnitZ, 500.0f,
						Engine::LayerMask::FromLayer(Engine::CollisionLayer::Wall), hit) ? hit.Distance : 500.0f;
				};
				if (m_phase == 0 && m_phaseTime >= ProneWallCrawlSeconds) {
					// 北の壁へ這い続けると、頭（体の前の端）が壁の面から隙間ぶん手前で止まる。見た目の体はずらさない。
					const float gap = wallDistance() - front - player->GetProneBodyShift();
					record(std::abs(gap - ProneWallClearance) <= 1.0f && std::abs(player->GetProneBodyShift()) <= 0.5f &&
						player->GetProneBodyOverlap() <= 0.01f,
						Format("這い寄った頭と壁の隙間 %.1f（体の前 %.1f、ずらし %.1f）", gap, front, player->GetProneBodyShift()));
					// 壁の手前で、壁の方を向いて伏せる。体の前が壁に届くので、見た目の体を後ろへずらす。
					player->ClearScriptedInput();
					const float stepBack = ProneWallLieDistance - wallDistance();
					PlacePlayer(m_targets.Player->GetPosition() - Engine::Vector3(0.0f, 0.0f, stepBack), false);
					m_targets.Player->SetRotation(Engine::Quaternion::Identity);
					player->SetProne(true);
					++m_phase;
					m_phaseTime = 0.0f;
				}
				else if (m_phase == 1 && m_phaseTime >= ProneWallSettleSeconds) {
					const float expected = std::clamp(wallDistance() - ProneWallClearance - front, -ProneWallMaxShift, 0.0f);
					const float shift = player->GetProneBodyShift();
					const float figureShift = m_targets.PlayerFigure ? m_targets.PlayerFigure->GetProneShift() : shift;
					record(expected < -5.0f && std::abs(shift - expected) <= 1.0f && std::abs(figureShift - shift) <= 2.0f &&
						player->GetProneBodyOverlap() <= 0.01f,
						Format("壁際で伏せた見た目の体のずらし %.1f（期待 %.1f、見た目 %.1f）", shift, expected, figureShift));
					// 壁から22.5の所で、壁に沿って東を向いて伏せ、壁の方（北）へ入力する。
					PlacePlayer(CoverStartPosition, false);
					m_targets.Player->SetRotation(Engine::Quaternion::CreateFromYawPitchRoll(FaceRight, 0.0f, 0.0f));
					player->SetProne(true);
					player->SetScriptedInput(1.0f, 0.0f, false, true);
					m_recordedDistance = 0.0f;
					++m_phase;
					m_phaseTime = 0.0f;
				}
				else if (m_phase == 2) {
					// 回っている間の、はみ出しの最大を覚える（体を壁から離すのが、回るのに追いついているか）。
					m_recordedDistance = (std::max)(m_recordedDistance, player->GetProneBodyOverlap());
					if (m_phaseTime >= ProneWallTurnSeconds) {
						Engine::Vector3 forward = Engine::Vector3::Transform(Engine::Vector3::UnitZ, m_targets.Player->GetRotation());
						const float turned = DirectX::XMConvertToDegrees(std::atan2(forward.z, forward.x));	// 東から北への角度
						const float moved = m_targets.Player->GetPosition().z - CoverStartPosition.z;
						const float gap = wallDistance() - front - player->GetProneBodyShift();
						// 壁の方を向き切り、頭は壁の手前に残り、体は壁から離れる向き（南）へ下がっている。
						record(turned >= 80.0f && turned <= 100.0f && gap >= ProneWallClearance - 1.0f && moved <= -5.0f &&
							m_recordedDistance <= ProneWallClearance,
							Format("壁の方へ回った角度 %.0f°、頭と壁の隙間 %.1f、壁から離れた距離 %.1f", turned, gap, -moved) +
							Format("、回る間のはみ出しの最大 %.1f", m_recordedDistance));
						// 同じ所で東を向いて伏せ直し、ほぼ反対（西の少し北寄り）へ入力する。どちら回りでも頭か足が壁の側を通るので、
						// 体を壁から離しながらでないと回れない（以前は途中で止まり、進む向きにもならないので動けなくなっていた）。
						PlacePlayer(CoverStartPosition, false);
						m_targets.Player->SetRotation(Engine::Quaternion::CreateFromYawPitchRoll(FaceRight, 0.0f, 0.0f));
						player->SetProne(true);
						player->SetScriptedInput(ProneDetourForwardInput, -1.0f, false, true);
						m_recordedDistance = 0.0f;
						++m_phase;
						m_phaseTime = 0.0f;
					}
				}
				else if (m_phase == 3) {
					m_recordedDistance = (std::max)(m_recordedDistance, player->GetProneBodyOverlap());
					if (m_phaseTime >= ProneDetourSeconds) {
						Engine::Vector3 forward = Engine::Vector3::Transform(Engine::Vector3::UnitZ, m_targets.Player->GetRotation());
						Engine::Vector3 target(-1.0f, 0.0f, ProneDetourForwardInput);
						target.Normalize();
						const float facing = forward.Dot(target);
						record(facing >= 0.95f && m_recordedDistance <= ProneWallClearance,
							Format("壁沿いでほぼ反対へ入力：入力の向きとの内積 %.2f、回る間のはみ出しの最大 %.1f", facing, m_recordedDistance));
						FinishCase(m_isProneOk, m_note);
					}
				}
				break;
			}
			case CaseKind::ProneBack: {
				PlayerController* player = m_targets.PlayerControl;
				m_phaseTime += deltaTime;
				const auto record = [this](bool ok, const std::string& what) {
					if (!ok) {
						m_isProneOk = false;
					}
					m_note += std::string(m_note.empty() ? "" : "、") + what + (ok ? "" : "（外れ）");
				};
				const float yaw = BodyYaw(*m_targets.Player);
				// 這う動きが逆に再生されているか（足から下がっている間）。
				if (player->IsCrawlingBackward() && m_targets.PlayerFigure->GetPlaybackSpeed() < 0.0f) {
					m_sawReversedCrawl = true;
				}
				if (m_phase == 0 && m_phaseTime >= ProneBackSeconds) {
					// Sだけ：北を向いたまま、南へ下がる速さで動いている。
					const Engine::Vector3 moved = m_targets.Player->GetPosition() - m_startPosition;
					const float speed = -moved.z / m_phaseTime;
					const float expected = player->GetProneBackSpeed();
					record(std::abs(speed - expected) <= expected * ProneBackSpeedTolerance && std::abs(moved.x) <= 0.5f &&
						std::abs(yaw) <= 0.01f && player->IsCrawlingBackward() && m_sawReversedCrawl,
						Format("Sで南へ毎秒 %.1f（期待 %.1f）、向きのずれ %.1f°", speed, expected, DirectX::XMConvertToDegrees(yaw)) +
						(m_sawReversedCrawl ? "、這う動きは逆再生" : "、這う動きが逆再生になっていない"));
					// S＋D：下がりながら、足が体の右へ・頭が左（西）へ振れる。
					m_recordedDistance = m_targets.Player->GetPosition().z;
					player->SetScriptedInput(-1.0f, 1.0f, false, true);
					++m_phase;
					m_phaseTime = 0.0f;
				}
				else if (m_phase == 1 && m_phaseTime >= ProneBackTurnSeconds) {
					const float turned = -DirectX::XMConvertToDegrees(yaw);
					const float backed = m_recordedDistance - m_targets.Player->GetPosition().z;
					record(turned >= ProneBackMinTurnDegrees && backed > 0.0f && player->IsCrawlingBackward(),
						Format("S＋Dで頭が左へ %.0f°振れ、南へ %.1f 下がった", turned, backed));
					// 壁の南で南を向いて伏せ、足の側（北の壁）へ下がり続ける。
					PlacePlayer(ProneBackWallStart, false);
					m_targets.Player->SetRotation(Engine::Quaternion::CreateFromYawPitchRoll(FaceBackward, 0.0f, 0.0f));
					player->SetProne(true);
					player->SetScriptedInput(-1.0f, 0.0f, false, true);
					++m_phase;
					m_phaseTime = 0.0f;
				}
				else if (m_phase == 2 && m_phaseTime >= ProneBackWallSeconds) {
					// 足（体の後ろの端）と北の壁の隙間。見た目の体を前（南）へずらしていれば、その分だけ足は壁から離れる。
					Engine::Collision::RaycastHit hit;
					const float wallDistance = Engine::Manager::ColliderManager::Instance().Raycast(
						m_targets.Player->GetPosition() + Engine::Vector3(0.0f, ProneWallRayHeight, 0.0f), Engine::Vector3::UnitZ, 500.0f,
						Engine::LayerMask::FromLayer(Engine::CollisionLayer::Wall), hit) ? hit.Distance : 500.0f;
					const float gap = wallDistance - player->GetProneBodyBack() + player->GetProneBodyShift();
					record(std::abs(gap - ProneWallClearance) <= 1.0f && player->GetProneBodyOverlap() <= 0.01f,
						Format("壁へ下がった足と壁の隙間 %.1f（体の後ろ %.1f、ずらし %.1f）", gap, player->GetProneBodyBack(), player->GetProneBodyShift()));
					FinishCase(m_isProneOk, m_note);
				}
				break;
			}
			case CaseKind::CameraPosture: {
				// 姿勢を変えてから見る高さが落ち着くまで待つ秒数（移す秒数0.15と、構えの寄り0.25より十分長い）。
				constexpr float SettleSeconds = 0.8f;
				constexpr float HeightTolerance = 0.5f;
				PlayerCamera* camera = m_targets.Camera;
				PlayerController* player = m_targets.PlayerControl;
				m_phaseTime += deltaTime;
				if (m_phaseTime < SettleSeconds) {
					break;
				}
				const float height = camera->GetLookAt().y - m_targets.Player->GetPosition().y;
				// 段階ごとの姿勢と、その時に期待する見る高さ。
				const float expected[] = {
					camera->GetLookAtOffset().y, camera->GetCrouchLookAtHeight(),
					camera->GetProneLookAtHeight(), camera->GetCrouchAimLookAtHeight(),
					camera->GetCrouchLookAtHeight(), camera->GetCrouchAimMoveLookAtHeight() };
				const char* names[] = { "立ち", "しゃがみ", "匍匐", "しゃがんで構え", "しゃがんで歩く", "しゃがんで構えたまま歩く" };
				const bool ok = std::abs(height - expected[m_phase]) <= HeightTolerance;
				m_isProneOk = m_isProneOk && ok;
				m_note += std::string(m_note.empty() ? "" : "、") + names[m_phase] +
					Format(" %.1f（期待 %.1f）", height, expected[m_phase]) + (ok ? "" : "（外れ）");
				++m_phase;
				m_phaseTime = 0.0f;
				if (m_phase == 1) {
					player->SetCrouching(true);
				}
				else if (m_phase == 2) {
					player->SetProne(true);
				}
				else if (m_phase == 3) {
					player->SetCrouching(true);
					m_targets.Tranquilizer->SetScriptedAim(true);
				}
				else if (m_phase == 4) {
					// しゃがんだまま、構えを解いて北へ歩く。
					m_targets.Tranquilizer->ClearScriptedAim();
					player->SetScriptedInput(1.0f, 0.0f, false, true);
				}
				else if (m_phase == 5) {
					// しゃがんで歩きながら構える（止まってしゃがんで構えた時より、少し高い）。
					m_targets.Tranquilizer->SetScriptedAim(true);
				}
				else {
					// 高さの順（立ち＞しゃがみ＞匍匐、立って構えた高さ＞しゃがんで構えたまま歩く高さ＞しゃがんで構えた高さ）も確かめる。
					const bool ordered = expected[0] > expected[1] && expected[1] > expected[2] &&
						camera->GetAimLookAtHeight() > expected[5] && expected[5] > expected[3];
					FinishCase(m_isProneOk && ordered, m_note + (ordered ? "" : "、高さの順が違う"));
				}
				break;
			}
			case CaseKind::TranqHidden:
				if (m_caseTime >= FireBlockedCheckSeconds) {
					const std::uint32_t shots = m_targets.Tranquilizer->GetShotCount() - m_startShotCount;
					const bool hidden = m_targets.Hiding->IsHidden();
					const bool aiming = m_targets.Tranquilizer->IsAiming() || m_targets.Camera->IsAiming();
					FinishCase(hidden && !aiming && shots == 0,
						std::string(hidden ? "隠れている" : "隠れていない") + (aiming ? "、構えてしまった" : "、構えられない") +
						Format("、撃った回数 %.0f", static_cast<double>(shots)));
				}
				break;
			case CaseKind::TranqAllyNotice: {
				EnemyController* watcher = m_targets.Enemies[EnemyB].Controller;
				const EnemyController::State state = watcher->GetState();
				// 着くまでの距離だけを測る（Enemyどうしは押し合わないので、捜索中に眠ったEnemyの体を通り抜けることがある）。
				if (m_phase <= 1) {
					m_minimumDistance = (std::min)(m_minimumDistance,
						HorizontalDistance(m_targets.Enemies[EnemyB].Body->GetPosition(), m_noisePosition));
				}
				// 段階0: 捜索を始める → 段階1: そばに着いて見回す → 段階2: 見回す間、向かい直さない。
				if (m_phase == 0) {
					if (state == EnemyController::State::Search) {
						m_recordedDistance = m_caseTime;
						m_phase = 1;
					}
					else if (m_caseTime >= AllyNoticeTimeout) {
						FinishCase(false, Format("%.2f 秒たっても眠った鬼に気づかない", m_caseTime));
					}
				}
				else if (m_phase == 1) {
					if (watcher->GetLastSearchReport().HasValue) {
						m_phaseTime = 0.0f;
						m_phase = 2;
					}
					else if (m_caseTime >= AllyInvestigateTimeout) {
						FinishCase(false, Format("%.1f 秒で調べ終わらない（最も近づいた距離 %.1f）", m_caseTime, m_minimumDistance));
					}
				}
				else {
					m_phaseTime += deltaTime;
					// 向かい直すと、着いた時の記録が消える。
					if (!watcher->GetLastSearchReport().HasValue) {
						FinishCase(false, "同じ眠りに2度気づいて、また向かい直した");
					}
					else if (m_phaseTime >= AllyRepeatWatchSeconds) {
						FinishCase(m_minimumDistance <= AllyArriveTolerance,
							Format("%.2f 秒で気づいて捜索しに行き、眠った鬼から %.1f の所で見回し始めた", m_recordedDistance, m_minimumDistance) +
							Format("。その後 %.0f 秒は向かい直さない", AllyRepeatWatchSeconds));
					}
				}
				break;
			}
			case CaseKind::EnemyCautionReturn: {
				const EnemyRefs& enemy = m_targets.Enemies[EnemyB];
				const EnemyController::State state = enemy.Controller->GetState();
				const float visibility = enemy.Vision->GetVisibility();
				if (state != EnemyController::State::Patrol && state != EnemyController::State::Caution) {
					FinishCase(false, Format("%.2f 秒で警戒・巡回以外の状態になった（視認係数 %.1f）", m_caseTime, visibility));
					break;
				}
				if (m_phase == 0) {
					if (state == EnemyController::State::Caution && visibility >= CautionCutVisibility) {
						// 警戒の間は警戒態勢。ここで見えなくする。
						m_enemyLevelsOk = enemy.Controller->GetAlertLevel() == EnemyController::AlertLevel::Caution;
						m_recordedDistance = visibility;
						enemy.Vision->SetTarget(nullptr);
						m_phase = 1;
						m_phaseTime = 0.0f;
					}
					else if (m_caseTime >= EnemyStateTimeout) {
						FinishCase(false, Format("%.1f 秒たっても警戒にならない（視認係数 %.1f）", m_caseTime, visibility));
					}
					break;
				}
				m_phaseTime += deltaTime;
				if (state == EnemyController::State::Patrol) {
					const float expected = m_recordedDistance / SpecCautionDecay;
					FinishCase(m_enemyLevelsOk && std::abs(m_phaseTime - expected) <= StateShortTolerance,
						Format("視認係数 %.1f で見失い、%.2f 秒で巡回へ戻った（期待 %.2f 秒）", m_recordedDistance, m_phaseTime, expected) +
						(m_enemyLevelsOk ? "。警戒の間は警戒態勢" : "。警戒の間に警戒態勢になっていない"));
				}
				else if (m_phaseTime >= EnemyStateTimeout) {
					FinishCase(false, Format("%.1f 秒たっても巡回へ戻らない（視認係数 %.1f）", m_phaseTime, visibility));
				}
				break;
			}
			case CaseKind::EnemySearchApproach: {
				const EnemyRefs& enemy = m_targets.Enemies[EnemyB];
				const EnemyController::State state = enemy.Controller->GetState();
				const float visibility = enemy.Vision->GetVisibility();
				const EnemyController::SearchReport& report = enemy.Controller->GetLastSearchReport();
				if (enemy.Controller->IsInCombat()) {
					FinishCase(false, Format("%.2f 秒で戦闘扱いになった（視認係数 %.1f）", m_caseTime, visibility));
					break;
				}
				if (m_phase == 0) {
					// 段階0: 捜索になる（引き上げられる）。なった瞬間に見えなくする。
					if (state == EnemyController::State::Search) {
						m_recordedDistance = visibility;
						m_noisePosition = m_targets.Player->GetPosition();
						enemy.Vision->SetTarget(nullptr);
						m_enemyMarkTime = m_caseTime;
						m_phase = 1;
					}
					else if (m_caseTime >= EnemyStateTimeout) {
						FinishCase(false, Format("%.1f 秒たっても捜索にならない（視認係数 %.1f）", m_caseTime, visibility));
					}
					break;
				}
				if (m_phase == 1) {
					// 段階1: 見えた位置へ歩く。着くまで視認係数は下がらない。
					m_enemyMinimumVisibility = (std::min)(m_enemyMinimumVisibility, visibility);
					if (report.HasValue) {
						m_investigateArrived = report.Arrived;
						m_investigateEndDistance = HorizontalDistance(report.EndPosition, m_noisePosition);
						m_shotTime = visibility;			// 着いた時の視認係数
						m_enemyDurations[0] = m_caseTime - m_enemyMarkTime;
						m_enemyMarkTime = m_caseTime;
						m_phase = 2;
					}
					else if (m_caseTime >= InvestigateTimeout) {
						FinishCase(false, Format("%.1f 秒たっても見えた位置に着かない", m_caseTime));
					}
					break;
				}
				if (m_phase == 2) {
					// 段階2: 着いてから毎秒3で下がり、捜索の値（25）以下で警戒になる。
					if (state == EnemyController::State::Caution) {
						m_enemyDurations[1] = m_caseTime - m_enemyMarkTime;
						m_phase = 3;
					}
					else if (m_caseTime - m_enemyMarkTime >= InvestigateTimeout) {
						FinishCase(false, Format("着いてから %.1f 秒たっても警戒へ落ち着かない", m_caseTime - m_enemyMarkTime));
					}
					break;
				}
				// 段階3: 警戒から巡回へ戻る。
				if (state == EnemyController::State::Patrol) {
					const float expected = (m_shotTime - SpecSearchThreshold) / SpecSearchDecay;
					const bool raisedOk = m_recordedDistance >= SpecSearchVisibility - 0.5f;
					const bool heldOk = m_enemyMinimumVisibility >= m_recordedDistance - 1.0f;
					const bool arrivedOk = m_investigateArrived && m_investigateEndDistance <= InvestigateArriveTolerance;
					const bool settleOk = std::abs(m_enemyDurations[1] - expected) <= StateLongTolerance;
					FinishCase(raisedOk && heldOk && arrivedOk && settleOk,
						Format("捜索になった時の視認係数 %.1f、向かう間の最小 %.1f、%.1f 秒で", m_recordedDistance, m_enemyMinimumVisibility, m_enemyDurations[0]) +
						Format("見えた位置の %.1f まで歩いて", m_investigateEndDistance) + (m_investigateArrived ? "着いた" : "阻まれた") +
						Format("。着いてから %.2f 秒で警戒へ（期待 %.2f 秒）", m_enemyDurations[1], expected));
				}
				else if (m_caseTime >= InvestigateTimeout * 2.0f) {
					FinishCase(false, Format("%.1f 秒で終わらない", m_caseTime));
				}
				break;
			}
			case CaseKind::EnemyDiscoverReact: {
				const EnemyRefs& enemy = m_targets.Enemies[EnemyB];
				const EnemyController::State state = enemy.Controller->GetState();
				const float visibility = enemy.Vision->GetVisibility();
				m_enemySawCaution = m_enemySawCaution || state == EnemyController::State::Caution;
				m_enemySawSearch = m_enemySawSearch || state == EnemyController::State::Search;
				if (m_phase == 0) {
					if (state == EnemyController::State::Discovered) {
						// 発見になった。100になっていて、戦闘扱い。ここからは動かない。
						m_enemyLevelsOk = visibility >= Game::Component::EnemyVision::MaxVisibility - 0.1f &&
							enemy.Controller->GetAlertLevel() == EnemyController::AlertLevel::Combat;
						m_recordedDistance = visibility;
						m_enemyMarkTime = m_caseTime;
						m_startPosition = enemy.Body->GetPosition();
						m_maximumAwareness = 0.0f;	// 反応中に動いた距離の最大
						m_phase = 1;
					}
					else if (state == EnemyController::State::Combat) {
						FinishCase(false, "発見の反応を挟まずに戦闘態勢になった");
					}
					else if (m_caseTime >= EnemyStateTimeout) {
						FinishCase(false, Format("%.1f 秒たっても発見にならない（視認係数 %.1f）", m_caseTime, visibility));
					}
					break;
				}
				m_maximumAwareness = (std::max)(m_maximumAwareness, HorizontalDistance(enemy.Body->GetPosition(), m_startPosition));
				if (state == EnemyController::State::Combat) {
					const float reactSeconds = m_caseTime - m_enemyMarkTime;
					const bool passedThrough = m_enemySawCaution && m_enemySawSearch;
					FinishCase(passedThrough && m_enemyLevelsOk && m_maximumAwareness <= 0.5f &&
						std::abs(reactSeconds - SpecDiscoverReactSeconds) <= DiscoverReactTolerance && !m_targets.Stage->IsFinished(),
						Format("%.2f 秒で発見（視認係数 %.1f）、反応 %.3f 秒で戦闘態勢", m_enemyMarkTime, m_recordedDistance, reactSeconds) +
						Format("（期待 %.1f 秒）。反応中に動いた距離 %.2f", SpecDiscoverReactSeconds, m_maximumAwareness) +
						(passedThrough ? "。警戒・捜索を経た" : "。警戒か捜索を通っていない"));
				}
				else if (state != EnemyController::State::Discovered || m_caseTime - m_enemyMarkTime >= EnemyStateTimeout) {
					FinishCase(false, Format("発見から %.2f 秒、戦闘態勢にならない", m_caseTime - m_enemyMarkTime));
				}
				break;
			}
			case CaseKind::EnemyDiscoverSleep: {
				const EnemyRefs& enemy = m_targets.Enemies[EnemyB];
				const EnemyRefs& ally = m_targets.Enemies[EnemyA];
				const EnemyController::State state = enemy.Controller->GetState();
				if (m_phase == 0) {
					if (state == EnemyController::State::Discovered) {
						// 反応中に麻酔銃が当たったことにする。
						enemy.Controller->Sleep(SpecSleepSeconds, m_targets.Player->GetPosition());
						m_recordedDistance = HorizontalDistance(ally.Body->GetPosition(), enemy.Body->GetPosition());
						m_phase = 1;
						m_phaseTime = 0.0f;
					}
					else if (state == EnemyController::State::Combat) {
						FinishCase(false, "発見の反応を挟まずに戦闘態勢になった");
					}
					else if (m_caseTime >= EnemyStateTimeout) {
						FinishCase(false, Format("%.1f 秒たっても発見にならない", m_caseTime));
					}
					break;
				}
				m_phaseTime += deltaTime;
				if (ally.Controller->IsInCombat()) {
					FinishCase(false, Format("眠らせた %.2f 秒後に、仲間が戦闘扱いになった", m_phaseTime));
				}
				else if (!enemy.Controller->IsSleeping()) {
					FinishCase(false, Format("眠らせた %.2f 秒後に、眠りが解けた", m_phaseTime));
				}
				else if (m_phaseTime >= SpecDiscoverReactSeconds * 2.0f) {
					FinishCase(true, Format("発見の反応中に眠らせて %.1f 秒、眠ったままで、%.0f 離れた仲間は戦闘扱いにならない",
						m_phaseTime, m_recordedDistance));
				}
				break;
			}
			case CaseKind::EnemyAlertRadius: {
				const EnemyRefs& enemy = m_targets.Enemies[EnemyB];
				const EnemyRefs& ally = m_targets.Enemies[EnemyA];
				const EnemyController::State state = enemy.Controller->GetState();
				if (m_phase == 0 || m_phase == 1) {
					if (state == EnemyController::State::Combat) {
						const float allyDistance = HorizontalDistance(ally.Body->GetPosition(), enemy.Body->GetPosition());
						if (m_phase == 0) {
							// 半径の内側。発見の叫びが届く（決めた遅れの後）のを待つ。
							if (ally.Controller->IsInCombat()) {
								FinishCase(false, Format("距離 %.0f の仲間が、叫びの届く前（同じフレーム）に戦闘扱いになった", allyDistance));
								break;
							}
							m_recordedDistance = allyDistance;
							m_phase = 3;
							m_phaseTime = 0.0f;
						}
						else {
							// 発見したEnemyを止めて（捕まえに来ない）、仲間がしばらく戦闘扱いにならないことを見る。
							enemy.Controller->SetHalted(true);
							m_recordedDistance = allyDistance;
							m_phase = 2;
							m_phaseTime = 0.0f;
						}
					}
					else if (m_caseTime - m_enemyMarkTime >= EnemyStateTimeout) {
						FinishCase(false, Format("%.1f 秒たっても戦闘態勢にならない", m_caseTime - m_enemyMarkTime));
					}
					break;
				}
				m_phaseTime += deltaTime;
				if (m_phase == 3) {
					// 叫んでから届くまでの秒数を、決めた遅れと比べる（フレームの刻みの分だけ前後してよい）。
					const float delay = enemy.Controller->GetCalloutDelay();
					if (ally.Controller->GetState() == EnemyController::State::Combat) {
						const float gap = ally.Controller->HasKnownPosition()
							? HorizontalDistance(ally.Controller->GetKnownPosition(), m_targets.Player->GetPosition())
							: -1.0f;
						const bool timely = std::abs(m_phaseTime - delay) <= 2.0f * m_caseMaxDeltaTime + 1.0e-3f;
						m_toggleResult = timely && gap >= 0.0f && gap <= SharedPositionTolerance;
						m_note = Format("距離 %.0f の仲間は %.2f 秒後に戦闘態勢になった", m_recordedDistance, m_phaseTime) +
							Format("（遅れ %.2f、知っている位置のずれ %.1f）", delay, gap);
						// 置き直して、今度は半径の外側で確かめる（届く途中の声も捨てる）。
						for (const EnemyRefs& each : m_targets.Enemies) {
							each.Controller->ResetState();
							each.Vision->ResetVisibility();
						}
						Game::Manager::CalloutManager::Instance().Clear();
						PlaceEnemy(EnemyB, AlertWatcherPosition, FaceForward, false);
						PlaceEnemy(EnemyA, AlertAllyOutsidePosition, FaceRight, false);
						m_phase = 1;
						m_enemyMarkTime = m_caseTime;
					}
					else if (m_phaseTime >= delay + 1.0f) {
						FinishCase(false, Format("距離 %.0f の仲間に、%.1f 秒たっても叫びが届かない", m_recordedDistance, m_phaseTime));
					}
					break;
				}
				if (ally.Controller->IsInCombat()) {
					FinishCase(false, m_note + Format("。距離 %.0f（半径 %.0f の外）の仲間も戦闘扱いになった", m_recordedDistance, AlertTestRadius));
				}
				else if (m_phaseTime >= 1.0f) {
					FinishCase(m_toggleResult,
						m_note + Format("。距離 %.0f の仲間は %.1f 秒たっても戦闘扱いにならない（伝える半径 %.0f）",
							m_recordedDistance, m_phaseTime, AlertTestRadius));
				}
				break;
			}
			case CaseKind::EnemyAlertDeaf: {
				const EnemyRefs& enemy = m_targets.Enemies[EnemyB];
				const EnemyRefs& ally = m_targets.Enemies[EnemyA];
				const float delay = enemy.Controller->GetCalloutDelay();
				// 0：眠らせた仲間で、見つけるのを待つ　1：叫びが届き終えるまで見る
				// 2：置き直し、止めた仲間で見つけるのを待つ　3：叫びが届き終えるまで見る　4：止めを解いて、居場所の叫びだけを聞かせる
				if (m_phase == 0 || m_phase == 2) {
					if (enemy.Controller->GetState() == EnemyController::State::Combat) {
						m_phase += 1;
						m_phaseTime = 0.0f;
					}
					else if (m_caseTime - m_enemyMarkTime >= EnemyStateTimeout) {
						FinishCase(false, Format("%.1f 秒たっても戦闘態勢にならない", m_caseTime - m_enemyMarkTime));
					}
					break;
				}
				m_phaseTime += deltaTime;
				if (ally.Controller->IsInCombat()) {
					FinishCase(false, (m_phase == 1 ? std::string("眠っている仲間") : m_phase == 3 ? std::string("止めた仲間")
						: std::string("止めを解いた仲間")) + Format("が、叫んでから %.2f 秒後に戦闘扱いになった", m_phaseTime));
					break;
				}
				if (m_phase == 1 && m_phaseTime >= delay + 0.5f) {
					if (!ally.Controller->IsSleeping()) {
						FinishCase(false, "眠らせた仲間が、叫びの後に起きた");
						break;
					}
					m_note = Format("眠っている仲間は、叫んでから %.1f 秒たっても眠ったまま", m_phaseTime);
					// 置き直して、今度は止めた仲間で確かめる（届く途中の声も捨てる）。
					for (const EnemyRefs& each : m_targets.Enemies) {
						each.Controller->ResetState();
						each.Vision->ResetVisibility();
					}
					Game::Manager::CalloutManager::Instance().Clear();
					PlaceEnemy(EnemyB, AlertWatcherPosition, FaceForward, false);
					PlaceEnemy(EnemyA, AlertAllyInsidePosition, FaceRight, true);
					m_phase = 2;
					m_enemyMarkTime = m_caseTime;
				}
				else if (m_phase == 3 && m_phaseTime >= delay + 0.5f) {
					// 止めを解く。見つけたEnemyは見続けて居場所を叫ぶが、まだ戦っていない仲間はそれでは戦闘態勢にならない。
					ally.Controller->SetHalted(false);
					m_phase = 4;
					m_phaseTime = 0.0f;
				}
				else if (m_phase == 4 && m_phaseTime >= 1.0f) {
					FinishCase(true, m_note + Format("。止めた仲間も、止めを解いて %.1f 秒（居場所の叫びが届く間）戦闘扱いにならない", m_phaseTime));
				}
				break;
			}
			case CaseKind::EnemySharedSight: {
				const EnemyRefs& enemy = m_targets.Enemies[EnemyB];
				const EnemyRefs& ally = m_targets.Enemies[EnemyA];
				const float allyVisibility = ally.Vision->GetVisibility();
				if (m_phase == 0) {
					const bool enemyCombat = enemy.Controller->GetState() == EnemyController::State::Combat;
					if (enemyCombat && ally.Controller->GetState() == EnemyController::State::Combat) {
						// 発見の叫びが仲間に届いた。Playerを北へ歩かせる（見つけたEnemyは、その場で向きを変えて見続ける）。
						m_targets.PlayerControl->SetScriptedInput(1.0f, 0.0f, false, true);
						m_maximumAwareness = 0.0f;	// 仲間の知っている位置と、Playerの位置のずれの最大
						m_phase = 1;
						m_phaseTime = 0.0f;
					}
					else if (m_caseTime >= EnemyStateTimeout + 1.0f) {
						FinishCase(false, enemyCombat
							? Format("%.1f 秒たっても、見つけた鬼の叫びが仲間に届かない", m_caseTime)
							: Format("%.1f 秒たっても戦闘態勢にならない", m_caseTime));
					}
					break;
				}
				m_phaseTime += deltaTime;
				if (m_phase == 1) {
					// 見えている間：見えていない仲間も、歩いているPlayerの今の位置を知り、100のまま（見失った扱いにならない）。
					m_maximumAwareness = (std::max)(m_maximumAwareness,
						HorizontalDistance(ally.Controller->GetKnownPosition(), m_targets.Player->GetPosition()));
					m_enemyMinimumVisibility = (std::min)(m_enemyMinimumVisibility, allyVisibility);
					if (ally.Controller->GetState() != EnemyController::State::Combat) {
						FinishCase(false, Format("%.2f 秒で、仲間が戦闘態勢でなくなった（視認係数 %.1f）", m_phaseTime, allyVisibility));
					}
					else if (m_phaseTime >= SharedWatchSeconds) {
						m_recordedDistance = HorizontalDistance(m_targets.Player->GetPosition(), m_startPosition);
						// 見つけたEnemyにも見えなくする。届く途中の声が届き終えた後、仲間も見失った扱いになり、最後に聞いてから3秒の後に下がり始める。
						m_targets.PlayerControl->SetScriptedInput(0.0f, 0.0f, false, true);
						enemy.Vision->SetTarget(nullptr);
						m_sharedLastObserved = ally.Controller->GetMemory().ObservedTime;
						m_sharedLastHeard = 0.0f;
						m_phase = 2;
						m_phaseTime = 0.0f;
					}
					break;
				}
				if (ally.Controller->GetMemory().ObservedTime != m_sharedLastObserved) {
					m_sharedLastObserved = ally.Controller->GetMemory().ObservedTime;
					m_sharedLastHeard = m_phaseTime;
				}
				// 届く途中の声は、遅れの秒数のうちに届き終える。その後、最後に聞いてから決めた秒数がたった所で測る。
				const float delay = enemy.Controller->GetCalloutDelay();
				if (m_phaseTime >= delay + SpecCombatHoldSeconds + SharedLostExtraSeconds) {
					const float decaySeconds = m_phaseTime - m_sharedLastHeard - SpecCombatHoldSeconds;
					const float expected = Game::Component::EnemyVision::MaxVisibility - SpecCombatDecay * decaySeconds;
					// Playerは歩いているので、聞いた位置は「遅れ＋叫ぶ間隔」の間に歩いた分だけ古くなってよい。
					const float walkSpeed = m_recordedDistance / SharedWatchSeconds;
					const float allowedGap = walkSpeed * (delay + enemy.Controller->GetSpottedCalloutInterval()) + SharedPositionTolerance;
					const bool sharedOk = m_maximumAwareness <= allowedGap &&
						m_enemyMinimumVisibility >= Game::Component::EnemyVision::MaxVisibility - 0.5f;
					const bool lostOk = std::abs(allyVisibility - expected) <= SpecCombatDecay * StateLongTolerance;
					FinishCase(sharedOk && lostOk && m_recordedDistance >= 200.0f,
						Format("主人公が %.0f 歩く間、仲間の知っている位置のずれは最大 %.1f（許容 %.1f）", m_recordedDistance, m_maximumAwareness, allowedGap) +
						Format("、視認係数の最小 %.1f", m_enemyMinimumVisibility) +
						Format("。最後に聞いてから %.1f 秒後の仲間の視認係数 %.1f（期待 %.1f）", m_phaseTime - m_sharedLastHeard, allyVisibility, expected));
				}
				break;
			}
			case CaseKind::EnemyCoolDown: {
				const EnemyRefs& enemy = m_targets.Enemies[EnemyB];
				const EnemyController::State state = enemy.Controller->GetState();
				const EnemyController::AlertLevel level = enemy.Controller->GetAlertLevel();
				if (m_phase == 0) {
					if (state == EnemyController::State::Combat) {
						// 見えなくして、Playerを離れた所へ退かす（最後に知った位置へ走って来ても捕まらない）。
						enemy.Vision->SetTarget(nullptr);
						PlacePlayer(AlertPlayerAwayPosition, false);
						m_enemyMarkTime = m_caseTime;
						m_phase = 1;
					}
					else if (m_caseTime >= EnemyStateTimeout) {
						FinishCase(false, Format("%.1f 秒たっても戦闘態勢にならない", m_caseTime));
					}
					break;
				}
				// 段階1: 戦闘態勢 → 段階2: 追跡 → 段階3: 捜索（戦闘明け）→ 段階4: 警戒 → 巡回。
				const EnemyController::State expectedStates[] = {
					EnemyController::State::Combat, EnemyController::State::Pursuit,
					EnemyController::State::Search, EnemyController::State::Caution, EnemyController::State::Patrol };
				const EnemyController::AlertLevel expectedLevels[] = {
					EnemyController::AlertLevel::Combat, EnemyController::AlertLevel::Combat,
					EnemyController::AlertLevel::Normal, EnemyController::AlertLevel::Caution };
				if (state == expectedStates[m_phase]) {
					m_enemyDurations[m_phase - 1] = m_caseTime - m_enemyMarkTime;
					m_enemyMarkTime = m_caseTime;
					++m_phase;
					if (m_phase == 5) {
						// 100で3秒 + 80まで毎秒5、50まで毎秒3、25まで毎秒2.5、0まで毎秒12.5。
						const float maximum = Game::Component::EnemyVision::MaxVisibility;
						const float expected[] = {
							SpecCombatHoldSeconds + (maximum - SpecPursuitThreshold) / SpecCombatDecay,
							(SpecPursuitThreshold - SpecCombatEndThreshold) / SpecPursuitDecay,
							(SpecCombatEndThreshold - SpecSearchThreshold) / SpecAfterCombatDecay,
							SpecSearchThreshold / SpecCautionDecay };
						bool timesOk = true;
						for (int i = 0; i < 4; ++i) {
							timesOk = timesOk && std::abs(m_enemyDurations[i] - expected[i]) <= StateLongTolerance;
						}
						FinishCase(timesOk && m_enemyLevelsOk,
							Format("戦闘態勢 %.2f 秒、追跡 %.2f 秒、捜索 %.2f 秒、", m_enemyDurations[0], m_enemyDurations[1], m_enemyDurations[2]) +
							Format("警戒 %.2f 秒で巡回へ戻った", m_enemyDurations[3]) +
							Format("（期待 %.1f・%.1f・%.1f・", expected[0], expected[1], expected[2]) + Format("%.1f 秒）", expected[3]) +
							(m_enemyLevelsOk ? "" : " ※途中の態勢・戦闘明けの扱いが違う"));
					}
				}
				else if (state != expectedStates[m_phase - 1]) {
					FinishCase(false, Format("段階 %.0f で、順と違う状態（%.0f）になった", static_cast<double>(m_phase), static_cast<double>(static_cast<int>(state))));
				}
				else {
					// 今の状態の間の態勢と、戦闘明けの扱い（捜索・警戒の間だけ）を見る。
					const bool afterCombatExpected = m_phase == 3 || m_phase == 4;
					m_enemyLevelsOk = m_enemyLevelsOk && level == expectedLevels[m_phase - 1] &&
						enemy.Controller->IsAfterCombat() == afterCombatExpected;
					if (m_caseTime - m_enemyMarkTime >= InvestigateTimeout) {
						FinishCase(false, Format("段階 %.0f が %.1f 秒たっても終わらない", static_cast<double>(m_phase), m_caseTime - m_enemyMarkTime));
					}
				}
				break;
			}
			case CaseKind::EnemyRediscover: {
				const EnemyRefs& enemy = m_targets.Enemies[EnemyB];
				const EnemyController::State state = enemy.Controller->GetState();
				if (m_phase == 0) {
					if (state == EnemyController::State::Combat) {
						enemy.Vision->SetTarget(nullptr);
						PlacePlayer(AlertPlayerAwayPosition, false);
						m_enemyMarkTime = m_caseTime;
						m_phase = 1;
					}
					else if (m_caseTime >= EnemyStateTimeout) {
						FinishCase(false, Format("%.1f 秒たっても戦闘態勢にならない", m_caseTime));
					}
					break;
				}
				if (m_phase == 1) {
					if (state == EnemyController::State::Pursuit) {
						// 追跡になった。EnemyとPlayerを最初の位置へ置き直し、また見えるようにする。
						m_recordedDistance = m_caseTime - m_enemyMarkTime;
						PlaceEnemy(EnemyB, AlertWatcherPosition, FaceForward, false);
						PlacePlayer(AlertPlayerPosition, false);
						enemy.Vision->SetTarget(m_targets.Player);
						m_phase = 2;
						m_phaseTime = 0.0f;
					}
					else if (m_caseTime - m_enemyMarkTime >= InvestigateTimeout) {
						FinishCase(false, Format("見失って %.1f 秒たっても追跡にならない", m_caseTime - m_enemyMarkTime));
					}
					break;
				}
				m_phaseTime += deltaTime;
				m_enemySawDiscovered = m_enemySawDiscovered || state == EnemyController::State::Discovered;
				if (state == EnemyController::State::Combat) {
					const float visibility = enemy.Vision->GetVisibility();
					FinishCase(!m_enemySawDiscovered && visibility >= Game::Component::EnemyVision::MaxVisibility - 0.1f &&
						m_phaseTime <= StateShortTolerance,
						Format("見失って %.2f 秒で追跡。また見えてから %.3f 秒で戦闘態勢（視認係数 %.1f）", m_recordedDistance, m_phaseTime, visibility) +
						(m_enemySawDiscovered ? "、発見の反応を挟んだ" : "、発見の反応は挟まない"));
				}
				else if (m_phaseTime >= 1.0f) {
					FinishCase(false, Format("また見えてから %.1f 秒たっても戦闘態勢へ戻らない", m_phaseTime));
				}
				break;
			}
			case CaseKind::EnemyLookAround: {
				const EnemyRefs& enemy = m_targets.Enemies[EnemyB];
				Engine::GameObject* guardObject = enemy.Body->GetOwner();
				const CharacterFigure* guardFigure = guardObject ? guardObject->GetComponent<CharacterFigure>() : nullptr;
				const float bodyYaw = BodyYaw(*enemy.Body);
				// 体から見た銃口のヨー。銃口がほぼ真上・真下を向いていて決まらなければ、使わない。
				bool hasWeapon = false;
				float weaponOffset = 0.0f;
				if (guardFigure) {
					const Engine::Vector3 direction = guardFigure->GetWeaponDirection();
					if (direction.x * direction.x + direction.z * direction.z > 0.01f) {
						hasWeapon = true;
						weaponOffset = DirectX::XMScalarModAngle(std::atan2(direction.x, direction.z) - bodyYaw);
					}
				}
				if (m_phase == 0) {
					// 段階0: 物音で捜索になり、すぐ着いて、その場で見回し始める。
					if (enemy.Controller->IsLookingAround()) {
						m_lookTurn.StartYaw = bodyYaw;
						m_lookTurn.BaseWeaponOffset = weaponOffset;
						m_lookTurn.HasBaseWeapon = hasWeapon;
						m_phase = 1;
						m_phaseTime = 0.0f;
					}
					else if (m_caseTime >= LookStartTimeout) {
						FinishCase(false, Format("%.1f 秒たっても見回しが始まらない（状態 %.0f）", m_caseTime,
							static_cast<double>(enemy.Controller->GetState())));
					}
					break;
				}
				// 段階1: 見回し1回の間、体の向き・頭の向き・見える点・銃の向きを毎フレーム見る。
				m_phaseTime += deltaTime;
				m_lookTurn.BodyDrift = (std::max)(m_lookTurn.BodyDrift,
					std::abs(DirectX::XMScalarModAngle(bodyYaw - m_lookTurn.StartYaw)));
				const float look = enemy.Controller->GetLookYaw();
				const int side = look >= 0.0f ? 0 : 1;
				const float sign = side == 0 ? 1.0f : -1.0f;
				m_lookTurn.MaxLook[side] = (std::max)(m_lookTurn.MaxLook[side], std::abs(look));
				if (std::abs(look) >= LookCheckAngle) {
					const Engine::Vector3 lift(0.0f, LookPointHeight, 0.0f);
					const Engine::Vector3 position = enemy.Body->GetPosition();
					const Engine::Vector3 sameSide = position + DirectionOfYaw(bodyYaw + sign * LookPointAngle) * LookPointDistance + lift;
					const Engine::Vector3 otherSide = position + DirectionOfYaw(bodyYaw - sign * LookPointAngle) * LookPointDistance + lift;
					m_lookTurn.SideSeen[side] = m_lookTurn.SideSeen[side] || enemy.Vision->CanSeePoint(sameSide);
					m_lookTurn.OppositeSeen = m_lookTurn.OppositeSeen || enemy.Vision->CanSeePoint(otherSide);
					if (hasWeapon && m_lookTurn.HasBaseWeapon) {
						const float turned = DirectX::XMScalarModAngle(weaponOffset - m_lookTurn.BaseWeaponOffset);
						m_lookTurn.WeaponFollow[side] = (std::max)(m_lookTurn.WeaponFollow[side], sign * turned / std::abs(look));
					}
				}
				if (!enemy.Controller->IsLookingAround() || m_phaseTime >= LookWatchLimitSeconds) {
					const bool bodyOk = m_lookTurn.BodyDrift <= LookBodyDriftTolerance;
					const bool bothSidesOk = m_lookTurn.MaxLook[0] >= LookCheckAngle && m_lookTurn.MaxLook[1] >= LookCheckAngle;
					const bool seenOk = m_lookTurn.SideSeen[0] && m_lookTurn.SideSeen[1] && !m_lookTurn.OppositeSeen;
					const bool weaponOk = m_lookTurn.WeaponFollow[0] >= LookWeaponFollowRatio &&
						m_lookTurn.WeaponFollow[1] >= LookWeaponFollowRatio;
					FinishCase(bodyOk && bothSidesOk && seenOk && weaponOk,
						Format("%.2f 秒見回し、体の向きのずれ最大 %.2f 度", m_phaseTime, DirectX::XMConvertToDegrees(m_lookTurn.BodyDrift)) +
						Format("、頭は右へ %.1f 度・左へ %.1f 度", DirectX::XMConvertToDegrees(m_lookTurn.MaxLook[0]),
							DirectX::XMConvertToDegrees(m_lookTurn.MaxLook[1])) +
						(m_lookTurn.SideSeen[0] ? "、右を向いて右の点が見えた" : "、右を向いても右の点が見えない") +
						(m_lookTurn.SideSeen[1] ? "・左を向いて左の点が見えた" : "・左を向いても左の点が見えない") +
						(m_lookTurn.OppositeSeen ? "・反対側の点も見えた" : "・反対側の点は見えない") +
						Format("、銃が頭と同じ側へ回った割合 右 %.2f・左 %.2f（%.2f 以上で合格）",
							m_lookTurn.WeaponFollow[0], m_lookTurn.WeaponFollow[1], LookWeaponFollowRatio));
				}
				break;
			}
			case CaseKind::EnemyTurnSettle: {
				const EnemyRefs& enemy = m_targets.Enemies[EnemyB];
				const float bodyYaw = BodyYaw(*enemy.Body);
				const EnemyController::State state = enemy.Controller->GetState();
				if (m_phase == 0) {
					// 段階0: 起きて警戒になり、起き上がり終える（まだ回っていない）。
					if (state == EnemyController::State::Caution && !enemy.Controller->IsGettingUp()) {
						const Engine::Vector3 toTarget = m_noisePosition - enemy.Body->GetPosition();
						m_lookTurn.TargetYaw = std::atan2(toTarget.x, toTarget.z);
						m_lookTurn.Sign = DirectX::XMScalarModAngle(m_lookTurn.TargetYaw - bodyYaw) >= 0.0f ? 1.0f : -1.0f;
						m_lookTurn.PreviousYaw = bodyYaw;
						m_phase = 1;
						m_phaseTime = 0.0f;
					}
					else if (m_caseTime >= EnemyStateTimeout) {
						FinishCase(false, Format("%.1f 秒たっても起きて警戒にならない", m_caseTime));
					}
					break;
				}
				// 段階1: 警戒で行き先の方を向く間、行き過ぎ・速さ・回り始め・頭の先行・止まった所を毎フレーム見る。
				m_phaseTime += deltaTime;
				if (state != EnemyController::State::Caution) {
					FinishCase(false, Format("起きてから %.2f 秒で警戒でなくなった（状態 %.0f）", m_phaseTime, static_cast<double>(state)));
					break;
				}
				const float error = DirectX::XMScalarModAngle(m_lookTurn.TargetYaw - bodyYaw);
				m_lookTurn.Overshoot = (std::max)(m_lookTurn.Overshoot, -m_lookTurn.Sign * error);
				if (deltaTime > 0.0f) {
					const float speed = std::abs(DirectX::XMScalarModAngle(bodyYaw - m_lookTurn.PreviousYaw)) / deltaTime;
					m_lookTurn.PeakSpeed = (std::max)(m_lookTurn.PeakSpeed, speed);
					if (m_phaseTime <= TurnEarlySeconds) {
						m_lookTurn.EarlySpeed = (std::max)(m_lookTurn.EarlySpeed, speed);
					}
				}
				m_lookTurn.PreviousYaw = bodyYaw;
				if (m_phaseTime <= TurnHeadLeadSeconds) {
					m_lookTurn.HeadLead = (std::max)(m_lookTurn.HeadLead, m_lookTurn.Sign * enemy.Controller->GetLookYaw());
				}
				if (m_lookTurn.SettleError < 0.0f && m_phaseTime >= TurnSettleCheckSeconds) {
					m_lookTurn.SettleError = std::abs(error);
				}
				if (m_phaseTime >= TurnHeadReturnSeconds) {
					const float turnSpeed = enemy.Controller->GetTurnSpeed();
					const float head = std::abs(enemy.Controller->GetLookYaw());
					const bool overshootOk = m_lookTurn.Overshoot <= TurnOvershootTolerance;
					const bool speedOk = m_lookTurn.PeakSpeed <= turnSpeed * TurnSpeedTolerance;
					const bool easeInOk = m_lookTurn.EarlySpeed < turnSpeed * TurnEarlySpeedRatio;
					const bool leadOk = m_lookTurn.HeadLead >= TurnHeadLeadAngle;
					const bool settleOk = m_lookTurn.SettleError >= 0.0f && m_lookTurn.SettleError <= TurnSettleTolerance;
					const bool headOk = head <= TurnHeadReturnTolerance;
					FinishCase(overshootOk && speedOk && easeInOk && leadOk && settleOk && headOk,
						Format("行き先を越えた量 %.2f 度、速さの最大 %.0f 度/秒（上限 %.0f）", DirectX::XMConvertToDegrees(m_lookTurn.Overshoot),
							DirectX::XMConvertToDegrees(m_lookTurn.PeakSpeed), DirectX::XMConvertToDegrees(turnSpeed)) +
						Format("、回り始め %.2f 秒までの速さ %.0f 度/秒", TurnEarlySeconds, DirectX::XMConvertToDegrees(m_lookTurn.EarlySpeed)) +
						Format("、頭の先行 %.1f 度", DirectX::XMConvertToDegrees(m_lookTurn.HeadLead)) +
						Format("、%.1f 秒で行き先とのずれ %.2f 度", TurnSettleCheckSeconds, DirectX::XMConvertToDegrees(m_lookTurn.SettleError)) +
						Format("、%.1f 秒で頭のずれ %.2f 度", TurnHeadReturnSeconds, DirectX::XMConvertToDegrees(head)));
				}
				break;
			}
			case CaseKind::EnemyTurnFeet: {
				const EnemyRefs& enemy = m_targets.Enemies[EnemyB];
				Engine::GameObject* guardObject = enemy.Body->GetOwner();
				const auto* animator = guardObject ? guardObject->GetComponent<Engine::Component::Animator>() : nullptr;
				const auto* renderer = guardObject ? guardObject->GetComponent<Engine::Component::SkinnedModelRenderer>() : nullptr;
				if (!animator || !renderer) {
					FinishCase(false, "鬼Bに見た目（Animator・SkinnedModelRenderer）が無い");
					break;
				}
				const float bodyYaw = BodyYaw(*enemy.Body);
				const EnemyController::InPlaceTurn& turn = enemy.Controller->GetInPlaceTurn();
				if (m_turnElapsed < 0.0f) {
					// 段階0: 起きて、その場で回り始めるのを待つ。
					if (turn.IsTurning) {
						m_turnElapsed = 0.0f;
						m_turnStartYaw = bodyYaw - turn.TurnedAngle;
					}
					else if (m_caseTime >= EnemyStateTimeout) {
						FinishCase(false, Format("%.1f 秒たっても、その場で回り始めない", m_caseTime));
					}
					break;
				}
				const float turned = std::abs(DirectX::XMScalarModAngle(bodyYaw - m_turnStartYaw));
				if (!turn.IsTurning || m_turnElapsed >= TurnFeetTimeout) {
					// 回り終えた。左右の足それぞれで、床に着いていた間（一番低い高さに近い間。着いて落ち着くまでは除く）の、向きと位置の変わりの最大を見る。
					float maxYawDrift = 0.0f;
					float maxSlide = 0.0f;
					int groundFrames[2] = {};
					for (int foot = 0; foot < 2; ++foot) {
						const std::vector<FootSample>& samples = m_footSamples[foot];
						if (samples.empty()) {
							continue;
						}
						float lowest = samples.front().Height;
						for (const FootSample& sample : samples) {
							lowest = (std::min)(lowest, sample.Height);
						}
						// 床に着いている間ずつ、着いて落ち着いた最初のフレームからの変わりを測る（踏み替えて着き直した後は、そこから測り直す）。
						bool isGrounded = false;
						bool hasBase = false;
						float landedTime = 0.0f;
						FootSample groundStart;
						for (const FootSample& sample : samples) {
							if (sample.Height > lowest + TurnFeetGroundTolerance) {
								isGrounded = false;
								hasBase = false;
								continue;
							}
							if (!isGrounded) {
								isGrounded = true;
								landedTime = sample.Time;
							}
							if (sample.Time - landedTime < TurnFeetSettleSeconds) {
								continue;
							}
							++groundFrames[foot];
							if (!hasBase) {
								hasBase = true;
								groundStart = sample;
								continue;
							}
							maxYawDrift = (std::max)(maxYawDrift, std::abs(DirectX::XMScalarModAngle(sample.Yaw - groundStart.Yaw)));
							maxSlide = (std::max)(maxSlide, HorizontalDistance(sample.Position, groundStart.Position));
						}
					}
					const bool turnedOk = turned >= TurnFeetMinTurned && turn.IsTurning == false;
					const bool clipOk = m_turnMeasuredFrames > 0 && m_turnClipFrames == m_turnMeasuredFrames;
					const bool groundOk = groundFrames[0] >= TurnFeetMinGroundFrames && groundFrames[1] >= TurnFeetMinGroundFrames;
					const bool feetOk = maxYawDrift <= TurnFeetYawTolerance && maxSlide <= TurnFeetSlideTolerance;
					FinishCase(turnedOk && clipOk && groundOk && feetOk,
						Format("%.2f 秒で %.1f 度回り、旋回のモーションを %.0f", m_turnElapsed, DirectX::XMConvertToDegrees(turned), m_turnClipFrames) +
						Format("/%.0f フレーム再生。床に着いていたフレーム 左足 %.0f・右足 %.0f", m_turnMeasuredFrames, groundFrames[0], groundFrames[1]) +
						Format("、着いている足の向きの変わり 最大 %.2f 度（上限 %.0f 度）", DirectX::XMConvertToDegrees(maxYawDrift),
							DirectX::XMConvertToDegrees(TurnFeetYawTolerance)) +
						Format("・位置の変わり 最大 %.2f（上限 %.1f）", maxSlide, TurnFeetSlideTolerance));
					break;
				}
				// 段階1: 回っている間、旋回のモーションへ混ぜ終えた後のフレームごとに、左右の足の高さ・向き・位置を残す。
				m_turnElapsed += deltaTime;
				if (m_turnElapsed < TurnFeetBlendSkipSeconds) {
					break;
				}
				++m_turnMeasuredFrames;
				const auto& clip = animator->GetClip(0);
				if (clip && clip->GetRootTurn() != 0.0f) {
					++m_turnClipFrames;
				}
				// 骨の行列（モデルの座標）→ 見た目だけの追加行列 → Transform、の順に掛けるとワールドの座標になる。
				const Engine::Matrix4x4 toWorld = renderer->GetModelOffset() * enemy.Body->GetMatrix();
				const int footBones[2] = { animator->FindBone(FootBoneNames[0]), animator->FindBone(FootBoneNames[1]) };
				const int toeBones[2] = { animator->FindBone(ToeBoneNames[0]), animator->FindBone(ToeBoneNames[1]) };
				if (footBones[0] < 0 || footBones[1] < 0 || toeBones[0] < 0 || toeBones[1] < 0) {
					FinishCase(false, "鬼Bのモデルに、足・つま先の骨が無い");
					break;
				}
				for (int foot = 0; foot < 2; ++foot) {
					const int footBone = footBones[foot];
					const int toeBone = toeBones[foot];
					const Engine::Vector3 ankle = Engine::Vector3::Transform(animator->GetBoneModelMatrix(footBone).Translation(), toWorld);
					const Engine::Vector3 toe = Engine::Vector3::Transform(animator->GetBoneModelMatrix(toeBone).Translation(), toWorld);
					FootSample sample;
					sample.Time = m_turnElapsed;
					sample.Height = ankle.y - enemy.Body->GetPosition().y;
					sample.Yaw = std::atan2(toe.x - ankle.x, toe.z - ankle.z);
					sample.Position = ankle;
					m_footSamples[foot].push_back(sample);
				}
				break;
			}
			case CaseKind::NavMeshBuilt: {
				const Game::Manager::NavigationManager& navigation = Game::Manager::NavigationManager::Instance();
				const Engine::Navigation::NavMesh& mesh = navigation.GetMesh();
				const Engine::Navigation::NavMeshBuildStats& stats = navigation.GetLastBuildStats();
				std::vector<Engine::Vector3> points;
				const bool southOk = mesh.IsWalkable(NavWallSouthPoint);
				const bool northOk = mesh.IsWalkable(NavWallNorthPoint);
				const bool wallBlocked = !mesh.IsWalkable(NavWallPoint);
				const bool connected = navigation.FindPath(NavWallSouthPoint, NavWallNorthPoint, points);
				FinishCase(navigation.HasMesh() && southOk && northOk && wallBlocked && connected,
					Format("長方形 %.0f・出入口 %.0f・", static_cast<double>(stats.PolygonCount), static_cast<double>(stats.PortalCount)) +
					Format("通れるマス %.0f / 床 %.0f・", static_cast<double>(stats.WalkableCellCount), static_cast<double>(stats.FloorCellCount)) +
					Format("組み立て %.2f ms。", stats.Milliseconds) +
					"壁の南" + (southOk ? "は通れる" : "が通れない") + "・北" + (northOk ? "は通れる" : "が通れない") +
					"・壁の上" + (wallBlocked ? "は通れない" : "が通れる") + "・南北" + (connected ? "はつながっている" : "がつながっていない"));
				break;
			}
			case CaseKind::CoverFight:
			case CaseKind::CoverFlanked: {
				const EnemyRefs& guard = m_targets.Enemies[EnemyB];
				// 物陰の使い方を見る項目なので、見つけるまでの時間は待たず、最初のフレームで戦闘態勢にする（Playerは見えている）。
				if (m_caseFrames == 1) {
					guard.Controller->ReceiveAlert(CoverPlayerPosition);
				}
				const EnemyController& controller = *guard.Controller;
				const std::uint32_t shots = guard.Gun->GetShotCount();
				const int phase = controller.IsInCoverFight() ? static_cast<int>(controller.GetCoverPhase()) : -1;
				const bool hiding = phase == static_cast<int>(EnemyController::CoverPhase::Hiding);
				const bool exposing = phase == static_cast<int>(EnemyController::CoverPhase::Exposing);
				if (phase != m_coverLastPhase) {
					m_coverHides += hiding ? 1 : 0;
					m_coverExposes += exposing ? 1 : 0;
				}
				if (hiding && m_coverLastPhase == phase) {
					// 隠れている間：撃たない、Playerの目から頭（しゃがんだ目の高さ）が見えない。
					m_coverHiddenShots += shots - m_coverLastShots;
					++m_coverHiddenFrames;
					const Engine::Vector3 eye = m_targets.Player->GetPosition() + Engine::Vector3(0.0f, 80.0f, 0.0f);
					const Engine::Vector3 head = guard.Body->GetPosition() + Engine::Vector3(0.0f, 45.0f, 0.0f);
					Engine::Vector3 direction = head - eye;
					const float distance = direction.Length();
					direction /= distance;
					Engine::Collision::RaycastHit hit;
					const bool blocked = controller.IsCrouched() && Engine::Manager::ColliderManager::Instance().Raycast(eye, direction, distance,
						Engine::LayerMask::FromLayers({ Engine::CollisionLayer::Wall, Engine::CollisionLayer::Ground }), hit);
					m_coverHeadSeenFrames += blocked ? 0 : 1;
					m_coverReloadHidden = m_coverReloadHidden || guard.Gun->IsReloading();
				}
				// 選んだ物陰が変わった回数と、最初に選んだ物陰。
				if (controller.IsInCoverFight()) {
					if (m_coverFirstChoice.x < -9999.0f) {
						m_coverFirstChoice = controller.GetCoverPosition();
					}
					if (HorizontalDistance(controller.GetCoverPosition(), m_coverLastChoice) > 1.0f) {
						++m_coverChoices;
						m_coverLastChoice = controller.GetCoverPosition();
					}
				}
				m_coverLastPhase = phase;
				m_coverLastShots = shots;
				if (current.Kind == CaseKind::CoverFight) {
					const bool enough = m_coverHides >= 2 && m_coverExposes >= 2 && m_coverReloadHidden;
					if (enough || m_caseTime >= CoverTimeout) {
						const float coverZ = controller.IsInCoverFight() ? controller.GetCoverPosition().z : 0.0f;
						FinishCase(enough && m_coverHiddenShots == 0 && m_coverHeadSeenFrames == 0 && coverZ < CoverCratePosition.z,
							Format("隠れた %.0f 回・身を出した %.0f 回、撃った弾 %.0f", m_coverHides, m_coverExposes, shots) +
							Format("（隠れている間 %.0f）、隠れている間に頭が見えたフレーム %.0f", m_coverHiddenShots, m_coverHeadSeenFrames) +
							Format(" / %.0f、", m_coverHiddenFrames) +
							(m_coverReloadHidden ? "隠れている間に弾倉を替えた" : "隠れている間に弾倉を替えない") +
							Format("（%.1f 秒）、物陰 (%.0f, %.0f)", m_caseTime, controller.GetCoverPosition().x, controller.GetCoverPosition().z) +
							Format("（最初 (%.0f, %.0f)・選んだ回数 %.0f）", m_coverFirstChoice.x, m_coverFirstChoice.z, m_coverChoices) +
							(controller.IsCrouched() ? "・しゃがんでいる" : "・立っている"));
					}
					break;
				}
				// 回り込まれる項目：2回目に隠れたら、Playerを箱の東へ動かす。
				if (m_coverFlankTime < 0.0f) {
					if (m_coverHides >= 2 && hiding) {
						m_coverOldPosition = controller.GetCoverPosition();
						PlacePlayer(CoverFlankPosition, false);
						PlaceEnemy(EnemyA, CoverSpotterPosition, FaceForward, false);
						m_coverFlankTime = m_caseTime;
					}
					else if (m_caseTime >= CoverTimeout) {
						FinishCase(false, Format("%.1f 秒たっても、物陰で2回隠れない", m_caseTime));
					}
					break;
				}
				if (m_caseTime - m_coverFlankTime >= CoverFlankWatchSeconds) {
					// 仲間の声で回り込まれたと知り、同じ物陰に留まらず、別の物陰へ移るか、物陰を出る。
					const bool stillThere = controller.IsInCoverFight() &&
						HorizontalDistance(controller.GetCoverPosition(), m_coverOldPosition) < 1.0f;
					FinishCase(!stillThere,
						Format("回り込まれて %.1f 秒後、", m_caseTime - m_coverFlankTime) +
						(controller.IsInCoverFight()
							? (HorizontalDistance(controller.GetCoverPosition(), m_coverOldPosition) < 1.0f
								? std::string("同じ物陰に") + (hiding ? "隠れ続けている" : "いる（身を出している）")
								: Format("別の物陰 (%.0f, %.0f) へ移った", controller.GetCoverPosition().x, controller.GetCoverPosition().z))
							: std::string("物陰を出た")));
				}
				break;
			}
			case CaseKind::TacticsHoldExit: {
				const EnemyRefs& guard = m_targets.Enemies[EnemyA];
				const EnemyRefs& closer = m_targets.Enemies[EnemyB];
				// 部屋の作り直しは項目の始めに済んでいるので、最初のフレームで2体へ同じ位置を知らせる。
				if (m_caseFrames == 1) {
					guard.Controller->ReceiveAlert(ExitPlayerPosition);
					closer.Controller->ReceiveAlert(ExitPlayerPosition);
				}
				const Engine::Vector3 position = guard.Body->GetPosition();
				const float facing = DirectionOfYaw(BodyYaw(*guard.Body)).Dot(Engine::Vector3(1.0f, 0.0f, 0.0f));
				if (m_exitHoldStart < 0.0f) {
					if (guard.Controller->IsTacticHolding()) {
						m_exitHoldStart = m_caseTime;
						m_recordedDistance = HorizontalDistance(position, Engine::Vector3(ExitDoorX, 0.0f, ExitDoorZ));
					}
					else if (m_caseTime >= ExitTimeout) {
						FinishCase(false, Format("%.1f 秒たっても出口を押さえない（役：", m_caseTime) +
							(guard.Controller->HasTacticIntent() ? EnemyTactics::GetRoleName(guard.Controller->GetTacticRole()) : "なし") +
							Format("、位置 (%.0f, %.0f)）", position.x, position.z));
					}
					break;
				}
				// 押さえている間：扉の外（西）に立ち、部屋の中（東）を向いて構え続ける。
				const bool keeps = guard.Controller->IsTacticHolding() && guard.Controller->IsAiming() && position.x < ExitDoorX;
				if (m_caseTime - m_exitHoldStart >= 0.3f) {
					m_exitMinFacing = (std::min)(m_exitMinFacing, facing);
				}
				if (!keeps) {
					FinishCase(false, Format("押さえ始めて %.2f 秒で、押さえるのをやめた・扉の中へ入った・構えをやめた（位置 (%.0f, %.0f)）",
						m_caseTime - m_exitHoldStart, position.x, position.z));
				}
				else if (m_caseTime - m_exitHoldStart >= ExitHoldWatchSeconds) {
					// 見続けた終わりには、見失った後の受け持ちが決まっている（押さえる方が見張り役、部屋の中の方が確かめる役）。
					const bool rolesOk = guard.Controller->IsLostWatcher() && closer.Controller->IsLostInvestigator();
					FinishCase(m_exitMinFacing >= 0.9f && rolesOk,
						Format("%.1f 秒で扉から %.0f の所で押さえ始め", m_exitHoldStart, m_recordedDistance) +
						Format("、%.1f 秒構えて待ち続けた（部屋の向きとの内積の最小 %.2f）", ExitHoldWatchSeconds, m_exitMinFacing) +
						Format("。押さえる所 (%.0f, %.0f)", guard.Controller->GetTacticDestination().x, guard.Controller->GetTacticDestination().z) +
						"。押さえる方は" + (guard.Controller->IsLostWatcher() ? "見張り役" : "見張り役でない") +
						"、部屋の中の方は" + (closer.Controller->IsLostInvestigator() ? "確かめる役" : "確かめる役でない") +
						Format("（最後に知った所まで %.0f）", HorizontalDistance(closer.Body->GetPosition(), ExitPlayerPosition)));
				}
				break;
			}
			case CaseKind::TacticsSplitSearch: {
				bool searching[2] = {};
				for (std::size_t index = 0; index < 2; ++index) {
					const EnemyController& controller = *m_targets.Enemies[index].Controller;
					searching[index] = controller.GetState() == EnemyController::State::Pursuit && controller.HasTacticIntent() &&
						controller.GetTacticRole() == Game::Component::EnemyTactics::Role::Search;
					if (searching[index] &&
						HorizontalDistance(controller.GetTacticDestination(), m_splitLastPoint[index]) > 1.0f) {
						++m_splitPicks[index];
						m_splitLastPoint[index] = controller.GetTacticDestination();
					}
				}
				if (searching[0] && searching[1]) {
					m_splitTogetherSeconds += deltaTime;
					const float between = HorizontalDistance(
						m_targets.Enemies[0].Controller->GetTacticDestination(), m_targets.Enemies[1].Controller->GetTacticDestination());
					m_splitMinDistance = (std::min)(m_splitMinDistance, between);
					if (between <= SplitOverlapDistance) {
						m_splitOverlapSeconds += deltaTime;
					}
				}
				const bool stillPursuing = m_targets.Enemies[0].Controller->GetState() == EnemyController::State::Pursuit ||
					m_targets.Enemies[1].Controller->GetState() == EnemyController::State::Pursuit;
				const bool hasStarted = m_splitPicks[0] > 0 || m_splitPicks[1] > 0;
				if ((hasStarted && !stillPursuing) || m_caseTime >= SplitTimeout) {
					// 同じ地点を宣言していたのは、声が届いて譲るまでの短い間だけ（同時に探していた時間は、それよりずっと長い）。
					const bool ok = m_splitPicks[0] >= 1 && m_splitPicks[1] >= 1 &&
						m_splitTogetherSeconds >= 1.0f + SplitYieldSeconds && m_splitOverlapSeconds <= SplitYieldSeconds;
					FinishCase(ok, Format("選んだ探す地点 鬼A %.0f・鬼B %.0f", m_splitPicks[0], m_splitPicks[1]) +
						Format("、同時に探していた %.1f 秒のうち、地点どうしが %.0f 以内に重なっていたのは %.2f 秒", m_splitTogetherSeconds,
							SplitOverlapDistance, m_splitOverlapSeconds) +
						Format("（%.1f 秒までなら合格＝声が届いて譲るまで。%.1f 秒で終えた）", SplitYieldSeconds, m_caseTime));
				}
				break;
			}
			case CaseKind::TacticsFlank: {
				m_phaseTime += deltaTime;
				// 回り込むのは仲間がまだ見ている間だけなので、見ている仲間の代わりに居場所を叫び続ける（見失った扱いにしない）。
				UpdateAllySighting(FlankPlayerPosition, deltaTime);
				// 壁の線（z 375）を南から越えた時のXを記録する（壁の両端のどちらを回ったか）。
				for (std::size_t index = 0; index < 2; ++index) {
					const Engine::Vector3 position = m_targets.Enemies[index].Body->GetPosition();
					if (!m_flankCrossed[index] && m_flankPreviousZ[index] < FlankWallZ && position.z >= FlankWallZ) {
						m_flankCrossed[index] = true;
						m_flankCrossX[index] = position.x;
					}
					m_flankPreviousZ[index] = position.z;
				}
				const auto sideOf = [](float x) { return x < FlankWallWest ? -1 : (x > FlankWallEast ? 1 : 0); };
				const bool bothCrossed = m_flankCrossed[0] && m_flankCrossed[1];
				if (!bothCrossed && m_phaseTime < FlankTimeout) {
					break;
				}
				const std::string result = bothCrossed
					? Format("鬼A は x %.0f・鬼B は x %.0f で壁の線を越えた（%.1f 秒）", m_flankCrossX[0], m_flankCrossX[1], m_phaseTime)
					: Format("%.0f 秒たっても壁の線を越えない（鬼A %.0f・鬼B %.0f）", FlankTimeout,
						m_flankCrossed[0] ? 1.0 : 0.0, m_flankCrossed[1] ? 1.0 : 0.0);
				const bool split = bothCrossed && sideOf(m_flankCrossX[0]) * sideOf(m_flankCrossX[1]) == -1;
				const bool same = bothCrossed && sideOf(m_flankCrossX[0]) == sideOf(m_flankCrossX[1]) && sideOf(m_flankCrossX[0]) != 0;
				if (m_phase == 0) {
					m_flankSplit = split;
					m_note = "連携あり：" + result + (split ? "、両端に分かれた" : "、分かれなかった");
					m_flankFirstX[0] = m_flankCrossX[0];
					m_flankFirstX[1] = m_flankCrossX[1];
					// 同じ置き方から、もう一度連携ありで。
					PlaceFlankers(true);
					m_phase = 1;
					break;
				}
				if (m_phase == 1) {
					// 2回目も、同じ端の、ほぼ同じ所を越える（決め方に乱数や並びの揺れが無い）。
					const bool repeated = bothCrossed &&
						std::abs(m_flankCrossX[0] - m_flankFirstX[0]) <= FlankRepeatTolerance &&
						std::abs(m_flankCrossX[1] - m_flankFirstX[1]) <= FlankRepeatTolerance;
					m_flankSplit = m_flankSplit && repeated;
					m_note += repeated ? "。2回目も同じ所を越えた" : "。2回目は " + result;
					// 連携を切って、同じ置き方からもう一度。
					PlaceFlankers(false);
					m_phase = 2;
					break;
				}
				for (const EnemyRefs& each : m_targets.Enemies) {
					each.Controller->SetTacticsEnabled(true, true);
				}
				FinishCase(m_flankSplit && same, m_note + "。連携なし：" + result + (same ? "、同じ側から回った" : "、同じ側にならない"));
				break;
			}
			case CaseKind::TacticsFlankSteady: {
				m_phaseTime += deltaTime;
				// 回り込むのは仲間がまだ見ている間だけなので、見ている仲間の代わりに居場所を叫び続ける（見失った扱いにしない）。
				UpdateAllySighting(FlankPlayerPosition, deltaTime);
				// 戦闘態勢で「追う」「回り込む」を宣言している間の、役が替わった回数を数える。
				for (std::size_t index = 0; index < 2; ++index) {
					const EnemyController& controller = *m_targets.Enemies[index].Controller;
					if (controller.GetState() != EnemyController::State::Combat || !controller.HasTacticIntent()) {
						continue;
					}
					const Game::Component::EnemyTactics::Role role = controller.GetTacticRole();
					if (role != Game::Component::EnemyTactics::Role::Chase && role != Game::Component::EnemyTactics::Role::Flank) {
						continue;
					}
					const int roleNumber = static_cast<int>(role);
					if (m_steadyLastRole[index] >= 0 && m_steadyLastRole[index] != roleNumber) {
						++m_steadyRoleChanges[index];
					}
					m_steadyLastRole[index] = roleNumber;
				}
				if (m_phaseTime < FlankSteadySeconds) {
					break;
				}
				// 多くても「追う → 回り込む → 追う（回り込む点に着いて、中心へ入る）」の2回。どちらか1体は回り込む。
				const bool steady = m_steadyRoleChanges[0] <= 2 && m_steadyRoleChanges[1] <= 2;
				const bool flanked = m_steadyRoleChanges[0] + m_steadyRoleChanges[1] >= 1;
				FinishCase(steady && flanked, Format("%.1f 秒の間に役が替わった回数 鬼A %.0f・鬼B %.0f",
					FlankSteadySeconds, m_steadyRoleChanges[0], m_steadyRoleChanges[1]) +
					"（どちらも2回まで・合わせて1回以上なら合格）");
				break;
			}
			case CaseKind::TacticsLostRoles: {
				TrackLostRoles();
				const LostRecord& record = m_lostRecord;
				const bool arrived = record.ArriveTime >= 0.0f;
				const bool watched = record.DecideTime >= 0.0f && m_caseTime - record.DecideTime >= LostWatchSeconds;
				if (!(arrived && watched) && m_caseTime < LostRolesTimeout) {
					break;
				}
				if (record.DecideTime < 0.0f) {
					FinishCase(false, Format("%.1f 秒たっても、確かめる役1体と見張り役1体に決まらない", m_caseTime));
					break;
				}
				const int watcher = 1 - record.FirstInvestigator;
				const float pendingMove = (std::max)(record.PendingMove[0], record.PendingMove[1]);
				const bool rolesOk = record.MaxInvestigators == 1 && record.InvestigatorChanges == 0 &&
					record.FirstInvestigator == record.Nearest;
				const bool watchOk = record.WatchMinDistance >= record.WatchStartDistance - LostWatchApproachSlack &&
					record.WatchFrames > 0 && record.WatchNotAimingFrames == 0;
				FinishCase(rolesOk && arrived && watchOk && pendingMove <= LostPendingMaxMove,
					Format("%.2f 秒で受け持ちが決まり、確かめる役は", record.DecideTime) + (record.FirstInvestigator == 0 ? "鬼A" : "鬼B") +
					Format("（最後に知った所まで 鬼A %.0f・鬼B %.0f）", record.DecideDistance[0], record.DecideDistance[1]) +
					Format("、同時に確かめる役だった数の最大 %.0f・替わった回数 %.0f", record.MaxInvestigators, record.InvestigatorChanges) +
					(arrived ? Format("。確かめる役は %.2f 秒で着いた", record.ArriveTime)
						: Format("。確かめる役は着かない（最も近づいて %.0f）", record.InvestigatorMinDistance)) +
					Format("。見張り役は %.0f から見張り始め、最も近づいて %.0f", record.WatchStartDistance, record.WatchMinDistance) +
					Format("（構えていないフレーム %.0f / %.0f）", record.WatchNotAimingFrames, record.WatchFrames) +
					Format("。様子見の間に動いた距離 鬼A %.1f・鬼B %.1f", record.PendingMove[0], record.PendingMove[1]) +
					Format("（%.0f まで。見張り役は", LostPendingMaxMove) + (watcher == 0 ? "鬼A）" : "鬼B）"));
				break;
			}
			case CaseKind::TacticsLostAllClear: {
				TrackLostRoles();
				const LostRecord& record = m_lostRecord;
				const bool bothPatrol = m_targets.Enemies[0].Controller->GetState() == EnemyController::State::Patrol &&
					m_targets.Enemies[1].Controller->GetState() == EnemyController::State::Patrol;
				if (!(record.DecideTime >= 0.0f && bothPatrol) && m_caseTime < LostCoolDownTimeout) {
					break;
				}
				if (record.DecideTime < 0.0f) {
					FinishCase(false, Format("%.1f 秒たっても、確かめる役1体と見張り役1体に決まらない", m_caseTime));
					break;
				}
				using State = EnemyController::State;
				const int investigator = record.FirstInvestigator;
				const int watcher = 1 - investigator;
				const std::vector<int> investigatorExpected = { static_cast<int>(State::Combat), static_cast<int>(State::Pursuit),
					static_cast<int>(State::Search), static_cast<int>(State::Caution), static_cast<int>(State::Patrol) };
				const std::vector<int> watcherExpected = { static_cast<int>(State::Combat), static_cast<int>(State::Pursuit),
					static_cast<int>(State::Caution), static_cast<int>(State::Patrol) };
				const auto stateText = [](const std::vector<int>& states) {
					static const char* const names[] = { "巡回", "警戒", "捜索", "発見", "戦闘態勢", "追跡", "眠り" };
					std::string text;
					for (const int state : states) {
						text += (text.empty() ? "" : "→") + std::string(state >= 0 && state < 7 ? names[state] : "?");
					}
					return text;
				};
				const float delay = m_targets.Enemies[EnemyB].Controller->GetCalloutDelay();
				const float gap = record.EndTime[watcher] - record.EndTime[investigator];
				const bool endsOk = record.EndTime[investigator] >= 0.0f && record.EndTime[watcher] >= 0.0f &&
					gap >= 0.0f && gap <= delay + LostAllClearFrameSlack;
				const bool statesOk = record.States[investigator] == investigatorExpected && record.States[watcher] == watcherExpected &&
					record.EndAfterCombat[watcher];
				FinishCase(endsOk && statesOk && record.MaxInvestigators == 1,
					std::string(investigator == 0 ? "確かめる役（鬼A）" : "確かめる役（鬼B）") + Format("は %.2f 秒、", record.EndTime[investigator]) +
					Format("見張り役は %.2f 秒で戦闘扱いを解いた（差 %.2f 秒", record.EndTime[watcher], gap) +
					Format("、%.2f 秒までなら合格）。", delay + LostAllClearFrameSlack) +
					"確かめる役：" + stateText(record.States[investigator]) + "、見張り役：" + stateText(record.States[watcher]) +
					(record.EndAfterCombat[watcher] ? "（戦闘明けの警戒）" : "（戦闘明けの扱いでない）") +
					Format("。%.1f 秒で終えた", m_caseTime));
				break;
			}
			case CaseKind::TacticsLostHandover: {
				TrackLostRoles();
				LostRecord& record = m_lostRecord;
				if (record.DecideTime < 0.0f) {
					if (m_caseTime >= LostRolesTimeout) {
						FinishCase(false, Format("%.1f 秒たっても、確かめる役1体と見張り役1体に決まらない", m_caseTime));
					}
					break;
				}
				const int sleeper = record.FirstInvestigator;
				const int successor = 1 - sleeper;
				if (record.MarkTime < 0.0f) {
					// 受け持ちが決まって少したったら、確かめる役を眠らせる。
					if (m_caseTime - record.DecideTime >= LostHandoverSleepDelay) {
						m_targets.Enemies[static_cast<std::size_t>(sleeper)].Controller->Sleep(LostHandoverSleepSeconds, AlertPlayerAwayPosition);
						record.MarkTime = m_caseTime;
						record.InvestigatorMinDistance = 1.0e9f;
						record.ArriveTime = -1.0f;
					}
					break;
				}
				const EnemyController& next = *m_targets.Enemies[static_cast<std::size_t>(successor)].Controller;
				if (record.HandoverTime < 0.0f && next.IsLostInvestigator()) {
					record.HandoverTime = m_caseTime;
				}
				const auto& tuning = next.GetTacticsTuning();
				const float limit = tuning.IntentForgetSeconds + tuning.CalloutDelay + LostHandoverSlack;
				const bool handedOver = record.HandoverTime >= 0.0f;
				const bool arrived = handedOver && record.Investigator == successor && record.ArriveTime >= 0.0f;
				const bool timedOut = handedOver ? m_caseTime - record.HandoverTime >= LostHandoverArriveTimeout
					: m_caseTime - record.MarkTime >= limit + 1.0f;
				if (!arrived && !timedOut) {
					break;
				}
				const float waited = handedOver ? record.HandoverTime - record.MarkTime : -1.0f;
				FinishCase(arrived && waited <= limit && record.MaxInvestigators == 1,
					std::string(sleeper == 0 ? "確かめる役（鬼A）" : "確かめる役（鬼B）") + Format("を %.2f 秒で眠らせ、", record.MarkTime) +
					(handedOver ? Format("%.2f 秒後に見張り役が引き継いだ（%.2f 秒までなら合格）", waited, limit)
						: Format("%.2f 秒たっても見張り役が引き継がない", m_caseTime - record.MarkTime)) +
					(arrived ? Format("。引き継いで %.2f 秒で最後に知った所へ着いた", record.ArriveTime - record.HandoverTime)
						: Format("。最後に知った所へ着かない（最も近づいて %.0f）", record.InvestigatorMinDistance)) +
					Format("。同時に確かめる役だった数の最大 %.0f", record.MaxInvestigators));
				break;
			}
			case CaseKind::TacticsLostStaleAllClear: {
				using Game::Manager::CalloutManager;
				TrackLostRoles();
				LostRecord& record = m_lostRecord;
				if (record.DecideTime < 0.0f) {
					if (m_caseTime >= LostRolesTimeout) {
						FinishCase(false, Format("%.1f 秒たっても、確かめる役1体と見張り役1体に決まらない", m_caseTime));
					}
					break;
				}
				const int investigator = record.FirstInvestigator;
				const int watcher = 1 - investigator;
				const EnemyController& watching = *m_targets.Enemies[static_cast<std::size_t>(watcher)].Controller;
				if (m_phase == 0) {
					// 受け持ちが決まって少したったら、見つけ直した仲間の代わりに、最後に知った所の新しい居場所を叫ぶ。
					if (m_caseTime - record.DecideTime >= LostStaleSpottedDelay) {
						record.MarkObservedTime = m_targets.Enemies[static_cast<std::size_t>(investigator)].Controller->GetMemory().ObservedTime;
						EmitTestCallout(static_cast<std::uint8_t>(CalloutManager::Kind::Spotted), LostKnownPosition, CalloutManager::Instance().GetNow());
						record.MarkTime = m_caseTime;
						m_phase = 1;
					}
					break;
				}
				if (m_phase == 1) {
					// 少し後に、確かめる役が上げたのと同じ形の、居場所の叫びより古い見つからないの知らせを叫ぶ（居場所の叫びの後に届く）。
					if (m_caseTime - record.MarkTime >= LostStaleGapSeconds) {
						EmitTestCallout(static_cast<std::uint8_t>(CalloutManager::Kind::AllClear), LostKnownPosition, record.MarkObservedTime);
						record.MarkTime = m_caseTime;
						m_phase = 2;
					}
					break;
				}
				for (const EnemyRefs& each : m_targets.Enemies) {
					const EnemyController::State state = each.Controller->GetState();
					if (state != EnemyController::State::Combat && state != EnemyController::State::Pursuit) {
						record.StaleFallback = true;
					}
				}
				const float delay = watching.GetCalloutDelay();
				if (m_caseTime - record.MarkTime < delay + LostStaleWatchSeconds) {
					break;
				}
				// 居場所の叫びを聞いて、見張り役の記憶は古い知らせより新しくなっている（このつくりが成り立っている）。
				const bool heardNewer = watching.GetMemory().ObservedTime > record.MarkObservedTime;
				FinishCase(heardNewer && !record.StaleFallback,
					std::string("見張り役（鬼") + (watcher == 0 ? "A" : "B") + "）は居場所の叫びを" + (heardNewer ? "聞いて記憶が新しくなり" : "聞いていない") +
					Format("、古い知らせ（知った時刻 %.2f）が届いてから %.1f 秒の間", record.MarkObservedTime, LostStaleWatchSeconds) +
					(record.StaleFallback ? "に、どちらかが戦闘扱いを解いた" : "、2体とも戦闘扱いのまま") +
					Format("（見張り役の記憶の知った時刻 %.2f）", watching.GetMemory().ObservedTime));
				break;
			}
			case CaseKind::TacticsChoice: {
				using namespace Game::Component::EnemyTactics;
				Engine::Navigation::NavMesh mesh;
				Engine::Navigation::NavMeshRegions regions;
				const bool built = BuildTwoRoomGrid(mesh, regions);
				// この床は狭いので、開けた所で回り込む点は推定の中心から60にする。
				Settings settings;
				settings.FlankRadius = 60.0f;
				// 1. Playerは左の部屋の奥、自分は扉のすぐ右：扉を押さえる（部屋の外＝右側で、左の部屋の奥を向く）。
				Input exitInput;
				exitInput.SelfId = 3;
				exitInput.SelfPosition = Engine::Vector3(200.0f, 0.0f, 100.0f);
				exitInput.TargetCenter = Engine::Vector3(60.0f, 0.0f, 150.0f);
				exitInput.Now = 5.0f;
				const Decision holds = Decide(exitInput, settings, &mesh, &regions);
				const bool holdOk = holds.DecidedRole == Role::HoldExit && holds.Destination.x > 170.0f &&
					std::abs(holds.Destination.z - 100.0f) <= TwoRoomCell && holds.FacePoint.x < 150.0f;
				// 2. 先に決めた仲間（番号2・時刻1）がその出口を押さえていれば譲る（ほかに先に向かう仲間も無いので、まっすぐ追う）。
				Input yieldInput = exitInput;
				yieldInput.Allies.push_back({ 2, Role::HoldExit, holds.Destination, Engine::Vector3::Zero, 1.0f });
				const Decision yields = Decide(yieldInput, settings, &mesh, &regions);
				const bool yieldOk = yields.DecidedRole == Role::Chase;
				// 3. 後から決めた仲間（時刻5・番号4）の宣言には譲らない（自分は時刻2から押さえている）。
				Input keepInput = exitInput;
				keepInput.Current = { true, Role::HoldExit, holds.Destination, 2.0f };
				keepInput.Allies.push_back({ 4, Role::HoldExit, holds.Destination, Engine::Vector3::Zero, 5.0f });
				const bool keepOk = Decide(keepInput, settings, &mesh, &regions).DecidedRole == Role::HoldExit;
				// 4. Playerは右の部屋（開けた所）。先に決めた仲間が西から（+Xへ進んで）入るなら、違う向きから回り込む。
				Input flankInput;
				flankInput.SelfId = 3;
				flankInput.SelfPosition = Engine::Vector3(280.0f, 0.0f, 30.0f);
				flankInput.TargetCenter = Engine::Vector3(230.0f, 0.0f, 100.0f);
				flankInput.Now = 5.0f;
				flankInput.Allies.push_back({ 1, Role::Chase, Engine::Vector3(230.0f, 0.0f, 100.0f), Engine::Vector3(1.0f, 0.0f, 0.0f), 1.0f });
				flankInput.Allies.push_back({ 2, Role::Flank, Engine::Vector3(230.0f, 0.0f, 170.0f), Engine::Vector3(0.0f, 0.0f, -1.0f), 2.0f });
				const Decision flanks = Decide(flankInput, settings, &mesh, &regions);
				const bool flankOk = flanks.DecidedRole == Role::Flank &&
					flanks.EntryDirection.Dot(Engine::Vector3(1.0f, 0.0f, 0.0f)) <= 1.0e-3f &&
					flanks.EntryDirection.Dot(Engine::Vector3(0.0f, 0.0f, -1.0f)) <= 1.0e-3f;
				// 5. 仲間の宣言の順を入れ替えても、もう一度決めても、同じ答え。
				Input reversed = flankInput;
				std::swap(reversed.Allies[0], reversed.Allies[1]);
				const Decision again = Decide(reversed, settings, &mesh, &regions);
				const bool sameOk = again.DecidedRole == flanks.DecidedRole &&
					Engine::Vector3::DistanceSquared(again.Destination, flanks.Destination) <= 1.0e-6f &&
					Engine::Vector3::DistanceSquared(Decide(flankInput, settings, &mesh, &regions).Destination, flanks.Destination) <= 1.0e-6f;
				FinishCase(built && holdOk && yieldOk && keepOk && flankOk && sameOk,
					std::string("出口：") + GetRoleName(holds.DecidedRole) + Format("（行き先 (%.0f, %.0f)）", holds.Destination.x, holds.Destination.z) +
					"、先の仲間が押さえると「" + GetRoleName(yields.DecidedRole) + "」" +
					(keepOk ? "、後から来た仲間には譲らない" : "、後から来た仲間に譲ってしまう") +
					"、回り込み：" + GetRoleName(flanks.DecidedRole) +
					Format("（入る向き (%.2f, %.2f)）", flanks.EntryDirection.x, flanks.EntryDirection.z) +
					(sameOk ? "、宣言の順を変えても同じ" : "、宣言の順で答えが変わる"));
				break;
			}
			case CaseKind::TacticsClaim: {
				using namespace Game::Component::EnemyTactics;
				constexpr float SameSpot = 150.0f;
				const Engine::Vector3 center(0.0f, 0.0f, 0.0f);
				const Engine::Vector3 nearSpot(50.0f, 0.0f, 0.0f);	// 同じ所とみなす（150以内）
				const Engine::Vector3 farSpot(400.0f, 0.0f, 0.0f);	// 離れた所
				// 仲間の名乗り（番号・道のり・知っている位置）を宣言にする。
				const auto claim = [](std::uint32_t id, float distance, const Engine::Vector3& subject) {
					AllyIntent ally;
					ally.SpeakerId = id;
					ally.IntentRole = Role::Chase;
					ally.ClaimDistance = distance;
					ally.Subject = subject;
					return ally;
				};
				// 1. 自分（番号2・道のり200）より遠い仲間だけなら、自分が確かめる。近い仲間がいれば譲る。
				const bool nearestOk = IsNearestClaimant(2, 200.0f, center, { claim(1, 300.0f, nearSpot) }, SameSpot);
				const bool yieldOk = !IsNearestClaimant(2, 200.0f, center, { claim(3, 150.0f, nearSpot) }, SameSpot);
				// 2. 同じ道のりなら、番号の小さい方が確かめる。
				const bool tieOk = !IsNearestClaimant(2, 200.0f, center, { claim(1, 200.0f, nearSpot) }, SameSpot) &&
					IsNearestClaimant(2, 200.0f, center, { claim(3, 200.0f, nearSpot) }, SameSpot);
				// 3. 離れた所を知っている仲間・名乗っていない仲間とは比べない。自分が名乗っていなければ確かめる役ではない。
				const bool farOk = IsNearestClaimant(2, 200.0f, center, { claim(1, 50.0f, farSpot) }, SameSpot);
				const bool unclaimedOk = IsNearestClaimant(2, 200.0f, center, { claim(1, -1.0f, nearSpot) }, SameSpot) &&
					!IsNearestClaimant(2, -1.0f, center, {}, SameSpot);
				// 4. 宣言の順を入れ替えても同じ答え。同じ所を知る3体では、確かめる役はちょうど1体（道のりのいちばん小さい番号2）。
				const std::vector<AllyIntent> forward = { claim(3, 150.0f, nearSpot), claim(1, 300.0f, nearSpot) };
				const std::vector<AllyIntent> backward = { claim(1, 300.0f, nearSpot), claim(3, 150.0f, nearSpot) };
				const bool orderOk = IsNearestClaimant(2, 200.0f, center, forward, SameSpot) ==
					IsNearestClaimant(2, 200.0f, center, backward, SameSpot);
				const std::vector<AllyIntent> trio = { claim(1, 300.0f, center), claim(2, 200.0f, center), claim(3, 250.0f, center) };
				int investigators = 0;
				bool secondIsInvestigator = false;
				for (const AllyIntent& self : trio) {
					if (IsNearestClaimant(self.SpeakerId, self.ClaimDistance, self.Subject, trio, SameSpot)) {
						++investigators;
						secondIsInvestigator = self.SpeakerId == 2;
					}
				}
				const bool trioOk = investigators == 1 && secondIsInvestigator;
				FinishCase(nearestOk && yieldOk && tieOk && farOk && unclaimedOk && orderOk && trioOk,
					std::string(nearestOk && yieldOk ? "近い方が確かめる" : "近い方を選べない") +
					(tieOk ? "、同じ道のりなら番号の小さい方" : "、同じ道のりの比べ方が違う") +
					(farOk ? "、離れた所の仲間とは比べない" : "、離れた所の仲間と比べてしまう") +
					(unclaimedOk ? "、名乗っていない仲間とは比べない" : "、名乗っていない仲間の扱いが違う") +
					(orderOk ? "、宣言の順に左右されない" : "、宣言の順で答えが変わる") +
					Format("、同じ所を知る3体のうち確かめる役 %.0f 体", static_cast<double>(investigators)) +
					(secondIsInvestigator ? "（道のり200の番号2）" : ""));
				break;
			}
			case CaseKind::CoverChoice: {
				// 300×200の床（マス5）。外周は高い壁。真ん中に横長の低い箱（x 90〜170・z 60〜80・高さ60）。
				// Playerは北 (130, 185)、自分は南東 (200, 20)。光線は、この箱だけを遮る物として計算で確かめる。
				constexpr int Width = 60;
				constexpr int Depth = 40;
				std::vector<unsigned char> walkable(static_cast<std::size_t>(Width * Depth), 1);
				std::vector<float> heights(walkable.size(), 0.0f);
				const auto block = [&](int minX, int maxX, int minZ, int maxZ, float height) {
					for (int z = minZ; z < maxZ; ++z) {
						for (int x = minX; x < maxX; ++x) {
							walkable[static_cast<std::size_t>(z * Width + x)] = 0;
							heights[static_cast<std::size_t>(z * Width + x)] = height;
						}
					}
				};
				block(0, Width, 0, 1, 180.0f);
				block(0, Width, Depth - 1, Depth, 180.0f);
				block(0, 1, 0, Depth, 180.0f);
				block(Width - 1, Width, 0, Depth, 180.0f);
				block(15, 38, 9, 19, 60.0f);	// 箱を体の半径の分だけ太らせた形（x 75〜190・z 45〜95）
				Engine::Navigation::NavMesh mesh;
				Engine::Navigation::NavMeshBuilder::BuildFromGrid(walkable, Width, Depth, Engine::Vector2::Zero, 5.0f, 0.0f, 30, mesh, &heights);
				Engine::Navigation::NavMeshCoverPoints cover;
				cover.Build(mesh, nullptr, Engine::Navigation::NavMeshCoverSettings{});
				// 箱（x 90〜170・y 0〜60・z 60〜80）を線分が通るか（スラブ法）。
				const auto isLineClear = [](const Engine::Vector3& from, const Engine::Vector3& to) {
					const float minimum[3] = { 90.0f, 0.0f, 60.0f };
					const float maximum[3] = { 170.0f, 60.0f, 80.0f };
					const float start[3] = { from.x, from.y, from.z };
					const float delta[3] = { to.x - from.x, to.y - from.y, to.z - from.z };
					float enter = 0.0f;
					float leave = 1.0f;
					for (int axis = 0; axis < 3; ++axis) {
						if (std::abs(delta[axis]) < 1.0e-6f) {
							if (start[axis] < minimum[axis] || start[axis] > maximum[axis]) {
								return true;
							}
							continue;
						}
						float t0 = (minimum[axis] - start[axis]) / delta[axis];
						float t1 = (maximum[axis] - start[axis]) / delta[axis];
						if (t0 > t1) {
							std::swap(t0, t1);
						}
						enter = (std::max)(enter, t0);
						leave = (std::min)(leave, t1);
						if (enter > leave) {
							return true;
						}
					}
					return false;
				};
				using namespace Game::Component;
				const EnemyCover::Settings settings;
				EnemyCover::Input input;
				input.SelfId = 3;
				input.SelfPosition = Engine::Vector3(200.0f, 0.0f, 20.0f);
				input.TargetPosition = Engine::Vector3(130.0f, 0.0f, 185.0f);
				input.Now = 5.0f;
				// Playerから見て別の向きにいる仲間の宣言（2つ。順を入れ替えても同じ答えか見る）。
				input.Allies.push_back({ 1, EnemyTactics::Role::Cover, Engine::Vector3(30.0f, 0.0f, 120.0f), Engine::Vector3::Zero, 1.0f });
				input.Allies.push_back({ 2, EnemyTactics::Role::Chase, Engine::Vector3(260.0f, 0.0f, 150.0f), Engine::Vector3::Zero, 2.0f });
				const EnemyCover::Choice first = EnemyCover::Choose(input, settings, &mesh, &cover, isLineClear);
				const bool southFace = first.Found && first.Position.z < 60.0f &&
					cover.GetPoints()[static_cast<std::size_t>(first.Point)].Normal.z < -0.5f &&
					Engine::Vector3::DistanceSquared(first.ExposePosition, first.Position) < 1.0e-6f;
				EnemyCover::Input reversed = input;
				std::swap(reversed.Allies[0], reversed.Allies[1]);
				const EnemyCover::Choice again = EnemyCover::Choose(reversed, settings, &mesh, &cover, isLineClear);
				const bool sameOk = again.Found == first.Found && again.Point == first.Point;
				// 先に決めた仲間（時刻1）が同じ物陰を宣言していれば、そこ（とその近く）は選ばない。
				EnemyCover::Input claimed = input;
				claimed.Allies.push_back({ 4, EnemyTactics::Role::Cover, first.Position, Engine::Vector3::Zero, 1.0f });
				const EnemyCover::Choice yielded = EnemyCover::Choose(claimed, settings, &mesh, &cover, isLineClear);
				const bool yieldOk = !yielded.Found ||
					std::sqrt(Engine::Vector3::DistanceSquared(yielded.Position, first.Position)) > settings.ClaimRadius;
				// 自分の射線（物陰→Player）の上に仲間が立っていれば、その物陰は選ばない。
				EnemyCover::Input lined = input;
				lined.AllyPositions.push_back((first.Position + input.TargetPosition) * 0.5f);
				const EnemyCover::Choice avoided = EnemyCover::Choose(lined, settings, &mesh, &cover, isLineClear);
				const bool lineOk = !avoided.Found || avoided.Point != first.Point;
				// 今の物陰は、Playerが東へ回り込むと役に立たなくなる。
				const bool goodNow = EnemyCover::IsStillGood(first, input.TargetPosition, settings, &cover, isLineClear);
				const bool flankedOut = !EnemyCover::IsStillGood(first, Engine::Vector3(260.0f, 0.0f, 40.0f), settings, &cover, isLineClear);
				FinishCase(southFace && sameOk && yieldOk && lineOk && goodNow && flankedOut,
					(first.Found ? Format("選んだ物陰 (%.0f, %.0f)", first.Position.x, first.Position.z) + Format("・光線で確かめた候補 %.0f", first.RayChecks)
						: std::string("物陰を選べない")) +
					(southFace ? "、主人公との間に箱を挟む南の面" : "、南の面でない") +
					(sameOk ? "、宣言の順を変えても同じ" : "、宣言の順で答えが変わる") +
					(yieldOk ? "、先の仲間の物陰は避ける" : "、先の仲間の物陰を選んでしまう") +
					(lineOk ? "、射線に仲間がいる物陰は避ける" : "、射線に仲間がいる物陰を選ぶ") +
					(goodNow && flankedOut ? "、回り込まれると役に立たないと分かる" : "、役に立つかの見直しが合わない"));
				break;
			}
			case CaseKind::NavCoverPoints: {
				// 300×200の床（マス5）。外周は高い壁。真ん中の西寄りに箱（高さ60）、東に柱（高さ180・細い）、
				// 北の外周から南へ突き出た高い壁（南の端が空いている）。塞いだマスは、体の半径の分だけ太らせた形で置く。
				constexpr int Width = 60;
				constexpr int Depth = 40;
				constexpr float Cell = 5.0f;
				std::vector<unsigned char> walkable(static_cast<std::size_t>(Width * Depth), 1);
				std::vector<float> heights(walkable.size(), 0.0f);
				const auto block = [&](int minX, int maxX, int minZ, int maxZ, float height) {
					for (int z = minZ; z < maxZ; ++z) {
						for (int x = minX; x < maxX; ++x) {
							walkable[static_cast<std::size_t>(z * Width + x)] = 0;
							heights[static_cast<std::size_t>(z * Width + x)] = height;
						}
					}
				};
				block(0, Width, 0, 1, 180.0f);
				block(0, Width, Depth - 1, Depth, 180.0f);
				block(0, 1, 0, Depth, 180.0f);
				block(Width - 1, Width, 0, Depth, 180.0f);
				block(18, 34, 6, 22, 60.0f);		// 箱 x 90〜170・z 30〜110
				block(45, 54, 10, 19, 180.0f);		// 柱 x 225〜270・z 50〜95（体の分を太らせても細い）
				block(8, 14, 20, Depth, 180.0f);	// 壁 x 40〜70・z 100〜200（南の端 z 100 が空いている）
				Engine::Navigation::NavMesh mesh;
				const bool built = Engine::Navigation::NavMeshBuilder::BuildFromGrid(
					walkable, Width, Depth, Engine::Vector2::Zero, Cell, 0.0f, 30, mesh, &heights);
				Engine::Navigation::NavMeshCoverPoints cover;
				cover.Build(mesh, nullptr, Engine::Navigation::NavMeshCoverSettings{});
				using CoverKind = Engine::Navigation::NavMeshCoverPoints::Kind;
				// 長方形までの水平距離。
				const auto distanceToRect = [](const Engine::Vector3& point, float minX, float maxX, float minZ, float maxZ) {
					const float dx = (std::max)((std::max)(minX - point.x, 0.0f), point.x - maxX);
					const float dz = (std::max)((std::max)(minZ - point.z, 0.0f), point.z - maxZ);
					return std::sqrt(dx * dx + dz * dz);
				};
				int lowCount = 0;
				int lowSides = 0;
				int lowWrong = 0;
				int highCount = 0;
				int highWrong = 0;
				int nearPillar = 0;
				bool sides[4] = {};
				for (const auto& point : cover.GetPoints()) {
					if (distanceToRect(point.Position, 225.0f, 270.0f, 50.0f, 95.0f) <= 2.0f * Cell) {
						++nearPillar;
					}
					if (point.CoverKind == CoverKind::Low) {
						++lowCount;
						// 箱のすぐ脇で、守る向きが箱から離れる向きか。
						const Engine::Vector3 fromCrate = point.Position - Engine::Vector3(130.0f, 0.0f, 70.0f);
						if (distanceToRect(point.Position, 90.0f, 170.0f, 30.0f, 110.0f) > Cell || point.Normal.Dot(fromCrate) <= 0.0f) {
							++lowWrong;
						}
						sides[point.Normal.x < -0.5f ? 0 : point.Normal.x > 0.5f ? 1 : point.Normal.z < -0.5f ? 2 : 3] = true;
					}
					else {
						++highCount;
						// 壁の南の端の近くで、身を出す点が端より南にあるか。
						bool peekOk = !point.PeekPoints.empty();
						for (const Engine::Vector3& peek : point.PeekPoints) {
							peekOk = peekOk && peek.z < 100.0f;
						}
						if (point.Position.z > 100.0f + 45.0f + Cell || !peekOk) {
							++highWrong;
						}
					}
				}
				for (const bool side : sides) {
					lowSides += side ? 1 : 0;
				}
				FinishCase(built && lowSides == 4 && lowWrong == 0 && highCount >= 1 && highWrong == 0 && nearPillar == 0,
					Format("低い物陰 %.0f 点（箱の4面のうち %.0f 面、違う所・向き %.0f）", lowCount, lowSides, lowWrong) +
					Format("、高い物陰 %.0f 点（身を出す点が合わない %.0f）", highCount, highWrong) +
					Format("、柱の脇 %.0f 点（期待 0）", nearPillar));
				break;
			}
			case CaseKind::NavRegions: {
				// 決まった形の床（BuildTwoRoomGrid）。柱と外周の間は狭いが、柱は短いので出入口にしない。
				constexpr float Cell = TwoRoomCell;
				Engine::Navigation::NavMesh mesh;
				Engine::Navigation::NavMeshRegions regions;
				const bool built = BuildTwoRoomGrid(mesh, regions);
				const auto& doorways = regions.GetDoorways();
				const int leftRoom = regions.FindRoom(Engine::Vector3(60.0f, 0.0f, 150.0f));
				const int rightRoom = regions.FindRoom(Engine::Vector3(250.0f, 0.0f, 100.0f));
				const bool oneDoor = doorways.size() == 1;
				const bool doorPlace = oneDoor && std::abs(doorways[0].Center.z - 100.0f) <= Cell &&
					doorways[0].Center.x >= 150.0f && doorways[0].Center.x <= 170.0f && doorways[0].Normal.x > 0.5f;
				const bool doorRooms = oneDoor && leftRoom >= 0 && rightRoom >= 0 && leftRoom != rightRoom &&
					doorways[0].RoomNegative == leftRoom && doorways[0].RoomPositive == rightRoom;
				FinishCase(built && regions.GetRooms().size() == 2 && oneDoor && doorPlace && doorRooms,
					Format("部屋 %.0f・出入口 %.0f（期待 2・1）", static_cast<double>(regions.GetRooms().size()), static_cast<double>(doorways.size())) +
					(oneDoor ? Format("、出入口の中心 (%.0f, %.0f)・幅 %.0f", doorways[0].Center.x, doorways[0].Center.z, doorways[0].Width) : std::string()) +
					(doorRooms ? "、左右の部屋をつなぐ" : "、左右の部屋と合わない"));
				break;
			}
			case CaseKind::NavDistanceField: {
				// 壁の南の点から、いくつかの点への長さを、1本ずつ引いた経路の長さと比べる。測り方は出入口の上の点を
				// 貪欲に選ぶので、角を張った経路より少し長く出てよい（短くは出ない）。
				const Engine::Navigation::NavMesh& mesh = Game::Manager::NavigationManager::Instance().GetMesh();
				const std::array<Engine::Vector3, 4> targets = {
					NavWallNorthPoint, AlertPlayerPosition, LookWatcherPosition, AlertAllyOutsidePosition };
				const auto startTime = std::chrono::steady_clock::now();
				Engine::Navigation::NavMesh::DistanceField field;
				const bool built = mesh.ComputeDistanceField(NavWallSouthPoint, (std::numeric_limits<float>::max)(), field);
				const double milliseconds = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - startTime).count();
				int matched = 0;
				float worstRatio = 1.0f;
				for (const Engine::Vector3& target : targets) {
					std::vector<Engine::Vector3> points;
					if (!mesh.FindPath(NavWallSouthPoint, target, points)) {
						continue;
					}
					float length = 0.0f;
					Engine::Vector3 previous = NavWallSouthPoint;
					for (const Engine::Vector3& point : points) {
						length += HorizontalDistance(previous, point);
						previous = point;
					}
					const float distance = mesh.GetFieldDistance(field, target);
					const float ratio = length > 1.0f ? distance / length : 1.0f;
					worstRatio = (std::max)(worstRatio, ratio);
					if (distance >= length - 0.5f && distance <= length * NavFieldMaxRatio + 1.0f) {
						++matched;
					}
				}
				const bool offFloorUnreached = mesh.GetFieldDistance(field, NavOffFloorPoint) == (std::numeric_limits<float>::max)();
				// 打ち切り：壁の北へは回り込むので、直線（150）より短い所で打ち切ると届かない。
				Engine::Navigation::NavMesh::DistanceField shortField;
				mesh.ComputeDistanceField(NavWallSouthPoint, NavFieldCutoff, shortField);
				const bool cutoffUnreached = mesh.GetFieldDistance(shortField, NavWallNorthPoint) == (std::numeric_limits<float>::max)();
				FinishCase(built && matched == static_cast<int>(targets.size()) && offFloorUnreached && cutoffUnreached,
					Format("経路と合った点 %.0f / %.0f（長さの比の最大 %.3f）", matched, static_cast<double>(targets.size()), worstRatio) +
					(offFloorUnreached ? "、床の外は届かない" : "、床の外に届いてしまう") +
					(cutoffUnreached ? "、打ち切った先は届かない" : "、打ち切った先に届いてしまう") +
					Format("、長方形 %.0f 個で %.3f ms", static_cast<double>(mesh.GetPolygons().size()), milliseconds));
				break;
			}
			case CaseKind::NavPathDetour: {
				const Engine::Navigation::NavMesh& mesh = Game::Manager::NavigationManager::Instance().GetMesh();
				std::vector<Engine::Vector3> points;
				const bool found = Game::Manager::NavigationManager::Instance().FindPath(NavWallSouthPoint, NavWallNorthPoint, points);
				const float straight = HorizontalDistance(NavWallSouthPoint, NavWallNorthPoint);
				float length = 0.0f;
				int blockedSegments = 0;
				Engine::Vector3 previous = NavWallSouthPoint;
				for (const Engine::Vector3& point : points) {
					length += HorizontalDistance(previous, point);
					if (!mesh.IsStraightWalkable(previous, point)) {
						++blockedSegments;
					}
					previous = point;
				}
				const bool endOk = !points.empty() && HorizontalDistance(points.back(), NavWallNorthPoint) <= 0.5f;
				const bool straightBlocked = !mesh.IsStraightWalkable(NavWallSouthPoint, NavWallNorthPoint);
				FinishCase(found && endOk && straightBlocked && points.size() >= 2 &&
					length >= straight * NavDetourMinRatio && blockedSegments == 0,
					Format("経路の長さ %.1f（直線 %.1f）・", length, straight) +
					Format("点 %.0f 個・通れない所を通る区間 %.0f", static_cast<double>(points.size()), static_cast<double>(blockedSegments)) +
					(straightBlocked ? "・直線は壁を通る" : "・直線が通れてしまう") + (endOk ? "" : "・終点が行き先と違う"));
				break;
			}
			case CaseKind::EnemyPathNoise: {
				const EnemyRefs& enemy = m_targets.Enemies[EnemyB];
				const Engine::Vector3 position = enemy.Body->GetPosition();
				m_navMaxDetour = (std::max)(m_navMaxDetour, std::abs(position.x - NavWallPoint.x));
				const EnemyController::SearchReport& report = enemy.Controller->GetLastSearchReport();
				if (report.HasValue) {
					const float endDistance = HorizontalDistance(report.EndPosition, m_noisePosition);
					const bool ok = report.Arrived && report.Retargets == 0 && endDistance <= InvestigateArriveTolerance &&
						m_navMaxDetour >= NavDetourMinOffset;
					FinishCase(ok, Format("%.1f 秒で音の地点の %.1f まで歩いて", m_caseTime, endDistance) +
						(report.Arrived ? "着いた" : "阻まれた") +
						Format("。壁の真ん中から横へ最大 %.1f 離れて回り込んだ", m_navMaxDetour) +
						Format("（経路を引いた回数 %.0f）", static_cast<double>(enemy.Controller->GetPathPlanCount() - m_navStartPlanCount)));
				}
				else if (m_caseTime >= NavPathTimeout) {
					FinishCase(false, Format("%.1f 秒たっても向かい終えない（状態 %.0f", m_caseTime, static_cast<double>(enemy.Controller->GetState())) +
						Format("・位置 %.1f, %.1f）", position.x, position.z));
				}
				break;
			}
			case CaseKind::EnemyPathUnreachable: {
				const EnemyRefs& enemy = m_targets.Enemies[EnemyB];
				const float moved = HorizontalDistance(enemy.Body->GetPosition(), NavOffFloorListener);
				m_minimumDistance = (std::min)(m_minimumDistance, -moved);	// 動いた距離の最大（負で持つ）
				const EnemyController::SearchReport& report = enemy.Controller->GetLastSearchReport();
				if (report.HasValue) {
					const float maxMoved = -m_minimumDistance;
					FinishCase(m_navStaticOk && !report.Arrived && maxMoved <= NavUnreachableMaxMove,
						std::string(m_navStaticOk ? "経路は失敗を返した。" : "経路が失敗を返さない。") +
						Format("%.2f 秒で", m_caseTime) + (report.Arrived ? "着いたことになった" : "諦めて見回しへ移った") +
						Format("（動いた距離の最大 %.1f）", maxMoved));
				}
				else if (m_caseTime >= NavUnreachableTimeout) {
					FinishCase(false, Format("%.1f 秒たっても諦めない（状態 %.0f・", m_caseTime, static_cast<double>(enemy.Controller->GetState())) +
						Format("動いた距離の最大 %.1f）", -m_minimumDistance) + (m_navStaticOk ? "" : "。経路が失敗を返さない"));
				}
				break;
			}
			case CaseKind::EnemyPathAroundBox: {
				const EnemyRefs& enemy = m_targets.Enemies[EnemyB];
				const float distance = HorizontalDistance(enemy.Body->GetPosition(), m_targets.Player->GetPosition());
				m_minimumDistance = (std::min)(m_minimumDistance, distance);
				m_navSawTarget = m_navSawTarget || (enemy.Controller->GetState() == EnemyController::State::Combat && enemy.Vision->CanSeeTarget());
				const float closeDistance = enemy.Controller->GetChaseStopDistance() + CloseApproachMargin;
				if (m_minimumDistance <= closeDistance) {
					FinishCase(m_navSawTarget, Format("%.2f 秒で、体が触れる手前（%.0f）の内側の", m_caseTime, closeDistance) +
						Format(" %.1f まで回り込んで近づいた", m_minimumDistance) +
						(m_navSawTarget ? "（戦闘態勢で箱越しに見えていた）" : "（戦闘態勢で一度も見えていない）"));
				}
				else if (m_caseTime >= NavBoxTimeout) {
					const Engine::Vector3 position = enemy.Body->GetPosition();
					FinishCase(false, Format("%.1f 秒たっても体が触れる手前まで近づけない（最も近づいた距離 %.1f・", m_caseTime, m_minimumDistance) +
						Format("位置 %.1f, %.1f）", position.x, position.z) + (m_navSawTarget ? "" : "。戦闘態勢で一度も見えていない"));
				}
				break;
			}
			case CaseKind::EnemySeparation: {
				const EnemyRefs& enemyA = m_targets.Enemies[EnemyA];
				const EnemyRefs& enemyB = m_targets.Enemies[EnemyB];
				const float gap = HorizontalDistance(enemyA.Body->GetPosition(), enemyB.Body->GetPosition());
				m_minimumDistance = (std::min)(m_minimumDistance, gap);
				const EnemyController::SearchReport& reportA = enemyA.Controller->GetLastSearchReport();
				const EnemyController::SearchReport& reportB = enemyB.Controller->GetLastSearchReport();
				if (reportA.HasValue && reportB.HasValue && m_steer.FinishTime < 0.0f) {
					m_steer.FinishTime = m_caseTime;
				}
				const auto describe = [this](const char* name, const EnemyController::SearchReport& report) {
					return std::string(name) + (report.Arrived ? "は着いた" : "は阻まれた") +
						Format("（物音から %.1f）", HorizontalDistance(report.EndPosition, m_noisePosition));
				};
				if (m_steer.FinishTime >= 0.0f && m_caseTime - m_steer.FinishTime >= SeparationWatchSeconds) {
					FinishCase(m_minimumDistance >= SeparationMinGap,
						Format("2体の間の最小 %.1f（下限 %.0f）、", m_minimumDistance, SeparationMinGap) +
						Format("向かい終えて %.0f 秒後の間 %.1f。", SeparationWatchSeconds, gap) +
						describe("鬼A", reportA) + "、" + describe("鬼B", reportB));
				}
				else if (m_caseTime >= NavPathTimeout) {
					FinishCase(false, Format("%.1f 秒たっても2体とも向かい終えない（間の最小 %.1f）", m_caseTime, m_minimumDistance));
				}
				break;
			}
			case CaseKind::EnemyArriveEase: {
				const EnemyRefs& enemy = m_targets.Enemies[EnemyB];
				const float speed = enemy.Controller->GetMoveSpeed();
				const float walkSpeed = enemy.Controller->GetPatrolSpeed();
				const EnemyController::SearchReport& report = enemy.Controller->GetLastSearchReport();
				const float distance = HorizontalDistance(enemy.Body->GetPosition(), m_noisePosition);
				m_steer.Overshoot = (std::max)(m_steer.Overshoot, EaseArriveDistance - distance);
				if (!report.HasValue) {
					if (m_steer.StartTime < 0.0f && speed > 0.0f) {
						m_steer.StartTime = m_caseTime;
					}
					if (m_steer.StartTime >= 0.0f) {
						if (m_caseTime - m_steer.StartTime <= EaseEarlySeconds) {
							m_steer.EarlySpeed = (std::max)(m_steer.EarlySpeed, speed);
						}
						m_steer.PeakSpeed = (std::max)(m_steer.PeakSpeed, speed);
						m_steer.MaxAcceleration = (std::max)(m_steer.MaxAcceleration, std::abs(speed - m_steer.PreviousSpeed) / deltaTime);
						m_steer.LastSpeed = speed;
					}
					m_steer.PreviousSpeed = speed;
				}
				if (report.HasValue) {
					const float acceleration = enemy.Controller->GetMoveAcceleration();
					const bool earlyOk = m_steer.EarlySpeed <= walkSpeed * EaseEarlyRatio;
					const bool peakOk = m_steer.PeakSpeed >= walkSpeed * EasePeakRatio;
					const bool lastOk = m_steer.LastSpeed >= 0.0f && m_steer.LastSpeed <= walkSpeed * EaseLastRatio;
					const bool overshootOk = m_steer.Overshoot <= EaseOvershootTolerance;
					const bool accelerationOk = m_steer.MaxAcceleration <= acceleration * EaseAccelerationTolerance;
					FinishCase(report.Arrived && earlyOk && peakOk && lastOk && overshootOk && accelerationOk,
						Format("歩き出して %.1f 秒の速さの最大 %.1f、", EaseEarlySeconds, m_steer.EarlySpeed) +
						Format("最高 %.1f（歩く速さ %.0f）、", m_steer.PeakSpeed, walkSpeed) +
						Format("着く直前 %.1f、速さの変わり方の最大 %.0f/秒²", m_steer.LastSpeed, m_steer.MaxAcceleration) +
						Format("（上限 %.0f）、行き先を越えた量 %.2f、", acceleration, (std::max)(0.0f, m_steer.Overshoot)) +
						(report.Arrived ? "着いた" : "阻まれた"));
				}
				else if (m_caseTime >= NavPathTimeout) {
					FinishCase(false, Format("%.1f 秒たっても向かい終えない（速さの最高 %.1f）", m_caseTime, m_steer.PeakSpeed));
				}
				break;
			}
			case CaseKind::EnemyCornerRound: {
				const EnemyRefs& enemy = m_targets.Enemies[EnemyB];
				const Engine::Navigation::NavMesh& mesh = Game::Manager::NavigationManager::Instance().GetMesh();
				const Engine::Vector3 position = enemy.Body->GetPosition();
				// 通れる所（マスの境目の上は、隣のどちらかが通れれば通れる）にいるか。
				if (!mesh.IsStraightWalkable(position, position)) {
					++m_steer.BlockedFrames;
				}
				m_navMaxDetour = (std::max)(m_navMaxDetour, std::abs(position.x - NavWallPoint.x));
				if (m_steer.HasPosition) {
					Engine::Vector3 moved = position - m_steer.PreviousPosition;
					moved.y = 0.0f;
					const float length = moved.Length();
					if (length >= CornerMinMove) {
						const Engine::Vector3 direction = moved / length;
						if (m_steer.HasDirection) {
							const float angle = std::acos(std::clamp(direction.Dot(m_steer.PreviousDirection), -1.0f, 1.0f));
							m_steer.MaxTurnRate = (std::max)(m_steer.MaxTurnRate, DirectX::XMConvertToDegrees(angle) / deltaTime);
						}
						m_steer.PreviousDirection = direction;
						m_steer.HasDirection = true;
					}
				}
				m_steer.PreviousPosition = position;
				m_steer.HasPosition = true;
				const EnemyController::SearchReport& report = enemy.Controller->GetLastSearchReport();
				if (report.HasValue) {
					FinishCase(report.Arrived && m_steer.BlockedFrames == 0 && m_steer.MaxTurnRate <= CornerMaxTurnRate &&
						m_navMaxDetour >= NavDetourMinOffset,
						Format("%.1f 秒で", m_caseTime) + (report.Arrived ? "着いた" : "阻まれた") +
						Format("。進む向きの変わり方の最大 %.0f 度/秒（上限 %.0f）、", m_steer.MaxTurnRate, CornerMaxTurnRate) +
						Format("通れない所にいたフレーム %.0f、", static_cast<double>(m_steer.BlockedFrames)) +
						Format("壁の真ん中から横へ最大 %.1f", m_navMaxDetour));
				}
				else if (m_caseTime >= NavPathTimeout) {
					FinishCase(false, Format("%.1f 秒たっても向かい終えない", m_caseTime));
				}
				break;
			}
			case CaseKind::SoundAsset: {
				auto& audio = Engine::Manager::AudioManager::Instance();
				const auto sound = audio.Load(FootstepSoundPath);
				const WAVEFORMATEX* format = sound ? sound->GetFormat() : nullptr;
				const bool loaded = sound && sound->IsLoaded() && format;
				// 足音の音の組ごとに、何本読めたか・続けて同じ音を選んだか・選ばれなかった音があるかを見る。
				bool variationsOk = true;
				std::string variations;
				for (const char* stem : FootstepVariationStems) {
					Utility::SoundVariations sounds;
					sounds.Load(Utility::SoundVariations::FindNumbered(stem));
					std::vector<const Engine::Resource::SoundResource*> seen;
					const Engine::Resource::SoundResource* previous = nullptr;
					bool repeated = false;
					for (int i = 0; i < FootstepVariationPicks; ++i) {
						const auto picked = sounds.Next();
						repeated = repeated || !picked || picked.get() == previous;
						previous = picked.get();
						if (picked && std::find(seen.begin(), seen.end(), picked.get()) == seen.end()) {
							seen.push_back(picked.get());
						}
					}
					const bool ok = sounds.GetCount() >= 2 && !repeated && seen.size() == sounds.GetCount();
					variationsOk = variationsOk && ok;
					variations += std::string("、") + (std::strrchr(stem, '/') ? std::strrchr(stem, '/') + 1 : stem) +
						Format(" %.0f 本（%.0f 本を選んだ", static_cast<double>(sounds.GetCount()), static_cast<double>(seen.size())) +
						(repeated ? "・続けて同じ音）" : "）");
				}
				const bool tranquilizerSoundOk = m_targets.Tranquilizer && m_targets.Tranquilizer->HasShotSound();
				FinishCase(loaded && audio.IsAvailable() && variationsOk && tranquilizerSoundOk,
					loaded
						? Format("%.0f Hz・%.0f ch・%.0f bit", format->nSamplesPerSec, format->nChannels, format->wBitsPerSample) +
							Format("・%.0f バイト", static_cast<double>(sound->GetData().size())) +
							(audio.IsAvailable() ? "、出力先あり（消音中）" : "、音声の出力先を作れていない") + variations +
							(tranquilizerSoundOk ? "、麻酔銃の発射音あり" : "、麻酔銃の発射音を読めていない")
						: std::string("読み込めない: ") + audio.GetLastError());
				break;
			}
			case CaseKind::BehaviorTreeSwitch: {
				// 根：選ぶ節 { 順に行う節 { 条件「高いか」, 行動「高い」 }, 行動「低い」（中断で片付け） }
				using Engine::AI::NodeStatus;
				Engine::AI::Tree<TreeProbe> tree;
				tree.SetRoot(tree.MakeSelector("根", {
					tree.MakeSequence("高い枝", {
						tree.MakeCondition("高いか", &TreeProbe::IsHigh),
						tree.MakeAction("高い", &TreeProbe::ActHigh) }),
					tree.MakeAction("低い", &TreeProbe::ActLow, &TreeProbe::AbortLow) }));
				TreeProbe probe;
				std::string note;
				// 1. 条件が成り立たない間は、低い行動が走る。
				const bool firstRunning = tree.Tick(probe, 0.1f) == NodeStatus::Running;
				const std::string lowPath = tree.GetActivePath().ToString(">");
				// 2. 条件が成り立つと高い行動へ移り、走っていた低い行動を1回だけ中断する。続けても中断は増えない。
				probe.IsHighWanted = true;
				tree.Tick(probe, 0.1f);
				const std::string highPath = tree.GetActivePath().ToString(">");
				tree.Tick(probe, 0.1f);
				const int abortsAfterSwitch = probe.LowAborts;
				// 3. 条件が崩れると、低い行動へ戻る（高い行動には片付けが無いので、中断の数は変わらない）。
				probe.IsHighWanted = false;
				tree.Tick(probe, 0.1f);
				// 4. 最初からにすると、走っている低い行動を中断する。
				tree.Reset(probe);
				const bool ok = firstRunning && lowPath == "根>低い" && highPath == "根>高い枝>高いか>高い" &&
					probe.HighTicks == 2 && probe.LowTicks == 2 && abortsAfterSwitch == 1 && probe.LowAborts == 2;
				FinishCase(ok, "走った枝「" + lowPath + "」→「" + highPath + "」" +
					Format("、高い行動 %.0f 回・低い行動 %.0f 回・低い行動の中断 %.0f 回", probe.HighTicks, probe.LowTicks, probe.LowAborts) +
					Format("（移った時 %.0f 回。期待：2・2・2、移った時 1）", abortsAfterSwitch));
				break;
			}
			case CaseKind::MemoryUncertainty: {
				// 記憶だけを、時刻を決めて計算する（Enemyは使わない）。最初の半径40・想定の速さ90・上限300。
				using Game::Component::EnemyMemory;
				constexpr float Initial = 40.0f;
				constexpr float Speed = 90.0f;
				constexpr float Maximum = 300.0f;
				EnemyMemory memory;
				const float unknown = memory.GetUncertaintyRadius(5.0f, Initial, Speed, Maximum);
				memory.Remember(Engine::Vector3(100.0f, 0.0f, 200.0f), 10.0f, EnemyMemory::Source::Callout);
				const float atOnce = memory.GetUncertaintyRadius(10.0f, Initial, Speed, Maximum);
				const float afterOne = memory.GetUncertaintyRadius(11.0f, Initial, Speed, Maximum);
				const float afterTen = memory.GetUncertaintyRadius(20.0f, Initial, Speed, Maximum);
				// 知った時刻より前の時刻で聞かれても、縮まない（0秒として扱う）。
				const float before = memory.GetUncertaintyRadius(9.0f, Initial, Speed, Maximum);
				memory.Forget();
				const float forgotten = memory.GetUncertaintyRadius(20.0f, Initial, Speed, Maximum);
				const auto isClose = [](float a, float b) { return std::fabs(a - b) < 1.0e-3f; };
				const bool ok = isClose(unknown, 0.0f) && isClose(atOnce, Initial) && isClose(afterOne, Initial + Speed) &&
					isClose(afterTen, Maximum) && isClose(before, Initial) && isClose(forgotten, 0.0f);
				FinishCase(ok, Format("知った時 %.0f・1 秒後 %.0f・10 秒後 %.0f", atOnce, afterOne, afterTen) +
					Format("（期待 40・130・300）、知る前 %.0f・忘れた後 %.0f・知らない時 %.0f（期待 40・0・0）", before, forgotten, unknown));
				break;
			}
			case CaseKind::CalloutDelivery: {
				// 声を運ぶ役だけを、時刻を手で進めて確かめる（Enemyは使わない）。最後に片付けて、ゲームの声を残さない。
				using Callout = Game::Manager::CalloutManager::Callout;
				auto& callouts = Game::Manager::CalloutManager::Instance();
				callouts.Clear();
				constexpr float Delay = 0.4f;
				constexpr float Radius = 300.0f;
				Callout nearCall;
				nearCall.SpeakerId = 1;
				nearCall.SpeakerPosition = Engine::Vector3(0.0f, 0.0f, 0.0f);
				nearCall.Radius = Radius;
				Callout farCall = nearCall;
				farCall.SpeakerId = 2;
				farCall.SpeakerPosition = Engine::Vector3(1000.0f, 0.0f, 0.0f);
				Callout silentCall = nearCall;
				silentCall.SpeakerId = 3;
				silentCall.Radius = 0.0f;
				const std::uint32_t emittedBefore = callouts.GetEmittedCount();
				callouts.Emit(nearCall, Delay);
				callouts.Emit(farCall, Delay);
				callouts.Emit(silentCall, Delay);	// 半径が0の声は出ない
				const std::uint32_t emitted = callouts.GetEmittedCount() - emittedBefore;
				// 1. 遅れより前には届かない。
				callouts.BeginFrame(0.2f);
				const std::size_t earlyCount = callouts.GetArrived().size();
				// 2. 遅れを過ぎたフレームに、叫んだ順で届く。半径の内側（高さは見ない）には届き、外には届かない。
				callouts.BeginFrame(0.25f);
				const std::vector<Callout> arrived = callouts.GetArrived();
				const bool inOrder = arrived.size() == 2 && arrived[0].SpeakerId == 1 && arrived[1].SpeakerId == 2;
				const bool reachInside = inOrder &&
					Game::Manager::CalloutManager::Reaches(arrived[0], Engine::Vector3(250.0f, 400.0f, 100.0f));
				const bool reachOutside = inOrder &&
					Game::Manager::CalloutManager::Reaches(arrived[0], Engine::Vector3(310.0f, 0.0f, 0.0f));
				const bool sentTimes = inOrder &&
					std::fabs(arrived[0].ArriveTime - arrived[0].SentTime - Delay) < 1.0e-4f;
				// 3. 次のフレームには、もう読めない。
				callouts.BeginFrame(0.1f);
				const std::size_t lateCount = callouts.GetArrived().size();
				callouts.Clear();
				const bool ok = emitted == 2 && earlyCount == 0 && inOrder && reachInside && !reachOutside &&
					sentTimes && lateCount == 0;
				FinishCase(ok, Format("出た声 %.0f（期待 2）、遅れの前に届いた %.0f・遅れの後 %.0f",
						emitted, static_cast<double>(earlyCount), static_cast<double>(arrived.size())) + Format("・次のフレーム %.0f（期待 0・2・0）", static_cast<double>(lateCount)) +
					(reachInside ? "、半径の内側に届く" : "、半径の内側に届かない") +
					(reachOutside ? "、外にも届いてしまう" : "、外には届かない") +
					(sentTimes ? "" : "、届く時刻が遅れと合わない"));
				break;
			}
			case CaseKind::LightCulling: {
				// いろいろな広がりのスポットライトについて、光が届く点（円すいの中）を決まった順でたくさん取り、
				// ・その点が「照らす範囲を包む球」に入っていること（入っていないと、画面に映っているのに人物の影を省く）
				// ・その点にある小さな物へ「この明かりは届く」と答えること（答えないと、その物が照らされない）
				// を確かめる。逆に、明らかに届かない点（明かりの真後ろ・届く距離の外）は「届かない」と答えることも確かめる
				// （何でも「届く」と答える計算では、省けていないので不合格にする）。
				using Engine::Vector3;
				constexpr float Range = 420.0f;
				constexpr float ObjectRadius = 1.0f;
				const Vector3 position(120.0f, 300.0f, -80.0f);
				Vector3 direction(0.3f, -1.0f, 0.2f);
				direction.Normalize();
				// 向きと直交する2本の軸（円すいの中の点を作るのに使う）。
				Vector3 sideA = direction.Cross(Vector3::UnitX);
				sideA.Normalize();
				const Vector3 sideB = direction.Cross(sideA);
				int insideCount = 0;
				int missedBySphere = 0;
				int missedByReach = 0;
				int outsideCount = 0;
				int wronglyReached = 0;
				float worstSphereRatio = 0.0f;
				for (const float degrees : { 5.0f, 20.0f, 37.8f, 45.0f, 46.0f, 60.0f, 80.0f }) {
					const float angle = DirectX::XMConvertToRadians(degrees);
					Engine::LocalLightData light{};
					light.PositionRange = Engine::Vector4(position.x, position.y, position.z, Range);
					light.DirectionCosOuter = Engine::Vector4(direction.x, direction.y, direction.z, std::cos(angle));
					light.Params = Engine::Vector4(std::cos(angle * 0.7f), 1.0f, 0.0f, 0.0f);
					Vector3 sphereCenter;
					float sphereRadius = 0.0f;
					Engine::Component::LocalLight::ComputeLitSphere(position, direction, Range, angle, true, sphereCenter, sphereRadius);
					worstSphereRatio = (std::max)(worstSphereRatio, sphereRadius / Range);
					// 円すいの中の点：距離を8段、軸からの角度を6段、軸まわりを12等分（縁と先の端を含む）。
					for (int distanceStep = 1; distanceStep <= 8; ++distanceStep) {
						for (int angleStep = 0; angleStep <= 5; ++angleStep) {
							for (int turnStep = 0; turnStep < 12; ++turnStep) {
								const float distance = Range * static_cast<float>(distanceStep) / 8.0f;
								const float offAxis = angle * static_cast<float>(angleStep) / 5.0f;
								const float turn = DirectX::XM_2PI * static_cast<float>(turnStep) / 12.0f;
								const Vector3 point = position +
									direction * (distance * std::cos(offAxis)) +
									(sideA * std::cos(turn) + sideB * std::sin(turn)) * (distance * std::sin(offAxis));
								++insideCount;
								if (Vector3::Distance(point, sphereCenter) > sphereRadius + 0.05f) {
									++missedBySphere;
								}
								if (!Engine::Renderer::DoesLightReachSphere(light, point, ObjectRadius)) {
									++missedByReach;
								}
							}
						}
					}
					// 明らかに届かない点：明かりの真後ろと、届く距離の外。
					for (const Vector3& point : { position - direction * 50.0f, position + direction * (Range + 50.0f),
						position + sideA * (Range * 0.9f) - direction * 30.0f }) {
						++outsideCount;
						if (Engine::Renderer::DoesLightReachSphere(light, point, ObjectRadius)) {
							++wronglyReached;
						}
					}
				}
				FinishCase(missedBySphere == 0 && missedByReach == 0 && wronglyReached == 0 && worstSphereRatio <= 1.0f,
					Format("光の届く点 %.0f 個のうち、包む球から外れた %.0f 個・「届かない」とされた %.0f 個",
						static_cast<double>(insideCount), static_cast<double>(missedBySphere), static_cast<double>(missedByReach)) +
					Format("。届かない点 %.0f 個のうち「届く」とされた %.0f 個", static_cast<double>(outsideCount), static_cast<double>(wronglyReached)) +
					Format("。包む球の半径は届く距離の %.2f 倍まで", worstSphereRatio));
				break;
			}
			case CaseKind::OverlayImages: {
				// 倒れた時の見出し・メニューの項目・吹き付けの帯・周辺減光・粒状感の画像を、全部読めている事。
				// 読めない物があると、その絵は描かれない（見出しが出ない、メニューが空になる）。
				Engine::GameObject* owner = m_targets.Stage->GetOwner();
				const StageResultOverlay* overlay = owner ? owner->GetComponent<StageResultOverlay>() : nullptr;
				const bool loaded = overlay && overlay->AreImagesLoaded();
				FinishCase(loaded, overlay ? (loaded ? "画像を全部読めた" : "読めない画像がある（ログの「結果の表示」を見る）") : "結果の扱い（StageResultOverlay）が無い");
				break;
			}
			case CaseKind::MaterialTextures: {
				// SFキットの床：色の画像を持つ材質のうち、法線とORMの画像を持っている数。
				int floorMaterials = 0;
				int floorWithMaps = 0;
				if (auto floor = Engine::Manager::ModelManager::Instance().Load("Assets/Stage/SciFiKit/Platform_Metal.fbx")) {
					for (uint32_t index = 0; index < floor->GetMaterialCount(); ++index) {
						if (!floor->GetDiffuseTexture(index)) {
							continue;
						}
						++floorMaterials;
						const auto& companions = floor->GetCompanionTextures(index);
						if (companions.Normal && companions.Orm) {
							++floorWithMaps;
						}
					}
				}
				// Player：法線・ORM・発光の画像を全部持つ材質の数（Mixamoの2つの材質とも持つ）。
				int heroMaterials = 0;
				int heroWithMaps = 0;
				if (auto hero = Engine::Manager::AnimationManager::Instance().LoadModel("Assets/Characters/AlienSoldier/AlienSoldier.fbx")) {
					for (uint32_t index = 0; index < hero->GetMaterialCount(); ++index) {
						const auto& companions = hero->GetCompanionTextures(index);
						++heroMaterials;
						heroWithMaps += (companions.Normal && companions.Orm && companions.Emissive) ? 1 : 0;
					}
				}
				// 麻酔銃：.mtl の Pm（金属）を読めて、金属の材質がある。
				int pistolMetals = 0;
				if (auto pistol = Engine::Manager::ModelManager::Instance().Load("Assets/Weapons/TranquilizerPistol.obj")) {
					for (uint32_t index = 0; index < pistol->GetMaterialCount(); ++index) {
						pistolMetals += pistol->GetMaterial(index).GetData().Surface.x >= 0.99f ? 1 : 0;
					}
				}
				FinishCase(floorMaterials > 0 && floorWithMaps == floorMaterials && heroMaterials >= 2 && heroWithMaps == heroMaterials &&
					pistolMetals > 0,
					Format("SFキットの床：画像を持つ材質 %.0f のうち、法線・ORMを持つ %.0f", static_cast<double>(floorMaterials),
						static_cast<double>(floorWithMaps)) +
					Format("。主人公：材質 %.0f のうち、法線・ORM・発光を持つ %.0f", static_cast<double>(heroMaterials),
						static_cast<double>(heroWithMaps)) +
					Format("。麻酔銃の金属の材質 %.0f", static_cast<double>(pistolMetals)));
				break;
			}
			case CaseKind::MuteCheck: {
				const auto& audio = Engine::Manager::AudioManager::Instance();
				FinishCase(audio.IsMuted() && audio.GetPlayedCount() == 0,
					Format("再生の要求 %.0f 回・実際に鳴らした回数 %.0f 回",
						static_cast<double>(audio.GetPlayRequestCount()), static_cast<double>(audio.GetPlayedCount())) +
					(audio.IsMuted() ? "（消音中）" : "（消音になっていない）"));
				break;
			}
			}
		}

		//----------------------------------------------------------------------------
		//! 今の項目の結果を記録して、次の項目へ進める。
		//! @detail 結果の行はログにも出す（不合格はエラー）。Playerへの決まった入力も解く。
		//----------------------------------------------------------------------------
		void SelfTest::FinishCase(bool passed, const std::string& detail)
		{
			const std::string line = std::string(passed ? "[合格] " : "[不合格] ") +
				m_cases[m_caseIndex].Name + " : " + detail;
			m_results.push_back(line);
			if (passed) {
				Engine::LogInfo(line);
			}
			else {
				++m_failedCount;
				Engine::LogError(line);
			}
			m_targets.PlayerControl->ClearScriptedInput();
			++m_caseIndex;
			m_isCaseStarted = false;
		}

		//----------------------------------------------------------------------------
		//! 全項目の結果と合否のまとめを selftest_result.txt とログへ出し、ゲームを閉じる。
		//----------------------------------------------------------------------------
		void SelfTest::FinishAll()
		{
			m_isFinished = true;
			const std::string summary = m_failedCount == 0
				? "結果: 全 " + std::to_string(m_results.size()) + " 項目に合格"
				: "結果: " + std::to_string(m_failedCount) + " / " + std::to_string(m_results.size()) + " 項目が不合格";
			std::ofstream file(ResultFileName, std::ios::binary | std::ios::trunc);
			if (file) {
				for (const std::string& line : m_results) {
					file << line << "\n";
				}
				file << summary << "\n";
			}
			else {
				Engine::LogError("selftest_result.txt を書き込めませんでした。");
			}
			Engine::LogInfo(summary);
			// 通常の終了と同じ経路で閉じる（WM_CLOSE → WM_DESTROY → メッセージループの終了）。
			PostMessage(Engine::Application::GetWindowHandle(), WM_CLOSE, 0, 0);
		}

		//----------------------------------------------------------------------------
		//! 麻酔銃の項目で、構えてから撃とうとする。
		//! @detail 構えの切り替えが終わるまで待ってから撃つ要求を出し、次のフレームで撃てたかを見る。
		//! 決めた秒数を過ぎても撃てなければ、項目を不合格で終える。
		//----------------------------------------------------------------------------
		bool SelfTest::AimAndFire(float deltaTime)
		{
			(void)deltaTime;
			// 検証中にマウスでカメラが回っても、撃つ向きは毎フレームそろえ直す。
			m_targets.Camera->SetViewAngles(m_viewYaw, m_viewPitch);
			if (m_shotTime < 0.0f) {
				// 撃つ要求を出した後。直前のLateUpdateで撃てていれば発射回数が増えている。
				if (m_targets.Tranquilizer->GetShotCount() != m_requestShotCount) {
					m_shotTime = 0.0f;
					return true;
				}
				if (m_caseTime >= AimSettleSeconds + ShotTimeout) {
					FinishCase(false, std::string("撃てなかった") +
						(m_targets.Tranquilizer->IsAiming() ? "（構えている）" : "（構えていない）"));
				}
				return false;
			}
			if (m_caseTime >= AimSettleSeconds) {
				m_requestShotCount = m_targets.Tranquilizer->GetShotCount();
				m_targets.Tranquilizer->RequestFire();
				m_shotTime = -1.0f;
			}
			return false;
		}

		//----------------------------------------------------------------------------
		//! 物陰の項目の置き方（EnemyBとPlayerの間に低い箱。EnemyBは物陰を使い、撃つ）。
		//! @detail 物陰の項目の記録も、ここで初めに戻す。
		//----------------------------------------------------------------------------
		void SelfTest::PlaceCoverFight()
		{
			m_targets.CoverCrate->SetPosition(CoverCratePosition);
			// EnemyBは見つけるまで巡回路を歩かない（歩くと TestRoom の壁の向こうへ出て、箱の南が遠くなる）。
			PlaceEnemy(EnemyB, CoverGuardPosition, FaceForward, false);
			m_targets.Enemies[EnemyB].Controller->SetPatrolSpeed(0.0f);
			UseGun(EnemyB);
			m_targets.Enemies[EnemyB].Controller->SetCoverEnabled(true);
			// EnemyAは西で動かず、初めは南を向いてPlayerを見ない（回り込んだ時に北を向かせる）。
			PlaceEnemy(EnemyA, CoverSpotterPosition, FaceBackward, false);
			m_targets.Enemies[EnemyA].Controller->SetPatrolSpeed(0.0f);
			m_targets.Enemies[EnemyA].Controller->SetChaseSpeed(0.0f);
			PlacePlayer(CoverPlayerPosition, false);
			m_targets.PlayerControl->SetScriptedInput(0.0f, 0.0f, false, true);
			m_coverHides = 0;
			m_coverExposes = 0;
			m_coverHiddenShots = 0;
			m_coverHeadSeenFrames = 0;
			m_coverHiddenFrames = 0;
			m_coverReloadHidden = false;
			m_coverLastPhase = -1;
			m_coverLastShots = 0;
			m_coverFlankTime = -1.0f;
			m_coverFirstChoice = Engine::Vector3(-10000.0f, 0.0f, 0.0f);
			m_coverLastChoice = Engine::Vector3(-10000.0f, 0.0f, 0.0f);
			m_coverChoices = 0;
		}

		//----------------------------------------------------------------------------
		//! 出口が1つの小部屋を、仮の壁で組む。
		//! @detail 片付けはHideLowCoverで行う。
		//----------------------------------------------------------------------------
		void SelfTest::PlaceExitRoom()
		{
			// 部屋の中は x 450〜665（東は部屋の外周の壁）・z 450〜610。西の壁の z 495〜565 が扉。
			const Engine::Vector3 positions[] = {
				Engine::Vector3(560.0f, 0.0f, 440.0f), Engine::Vector3(560.0f, 0.0f, 620.0f),
				Engine::Vector3(440.0f, 0.0f, 437.5f), Engine::Vector3(440.0f, 0.0f, 622.5f) };
			for (std::size_t index = 0; index < m_targets.RoomWalls.size() && index < std::size(positions); ++index) {
				m_targets.RoomWalls[index]->SetPosition(positions[index]);
			}
		}

		//----------------------------------------------------------------------------
		//! 回り込みの項目の置き方（2体を壁の南に置き、北のPlayerをすぐ知らせる）。
		//! @detail 2体の状態・視認係数・声を消してから置き、記録（壁の線を越えたか）も初めに戻す。
		//----------------------------------------------------------------------------
		void SelfTest::PlaceFlankers(bool useTactics)
		{
			// 2体を壁の南に置き、Playerは北で動かず、2体からは見えない所から始める（声を経ずにすぐ知らせる）。
			for (const EnemyRefs& each : m_targets.Enemies) {
				each.Controller->ResetState();
				each.Vision->ResetVisibility();
				each.Controller->SetTacticsEnabled(useTactics, useTactics);
			}
			Game::Manager::CalloutManager::Instance().Clear();
			PlaceEnemy(EnemyA, FlankEnemyAPosition, FaceForward, false);
			PlaceEnemy(EnemyB, FlankEnemyBPosition, FaceForward, false);
			PlacePlayer(FlankPlayerPosition, false);
			m_targets.PlayerControl->SetScriptedInput(0.0f, 0.0f, false, true);
			for (std::size_t index = 0; index < 2; ++index) {
				m_targets.Enemies[index].Controller->ReceiveAlert(FlankPlayerPosition);
				m_flankCrossed[index] = false;
				m_flankCrossX[index] = 0.0f;
				m_flankPreviousZ[index] = m_targets.Enemies[index].Body->GetPosition().z;
			}
			m_phaseTime = 0.0f;
			// 見ている仲間の代わりの居場所の叫びは、置いた次のフレームから叫ぶ。
			m_allySightingTimer = 0.0f;
		}

		//----------------------------------------------------------------------------
		//! 見失った後の受け持ちの項目の置き方（2体を最後に知らせる所から違う距離に置き、同じ所を知らせて見失わせる）。
		//! @detail 2体とも見えない設定にし、構えが見えるよう射程を戻す。Playerは離れた所で動かさない。記録も初めに戻す。
		//----------------------------------------------------------------------------
		void SelfTest::PlaceLostPair()
		{
			PlaceEnemy(EnemyA, LostEnemyAPosition, FaceForward, false);
			PlaceEnemy(EnemyB, LostEnemyBPosition, FaceForward, false);
			for (std::size_t index = 0; index < 2; ++index) {
				UseGun(index);
				m_targets.Enemies[index].Vision->SetTarget(nullptr);
				m_targets.Enemies[index].Controller->ReceiveAlert(LostKnownPosition);
			}
			PlacePlayer(AlertPlayerAwayPosition, false);
			m_targets.PlayerControl->SetScriptedInput(0.0f, 0.0f, false, true);
			m_lostRecord = LostRecord{};
		}

		//----------------------------------------------------------------------------
		//! 見失った後の受け持ちの項目で、受け持ち・位置・構え・状態の移り変わりを記録する（毎フレーム呼ぶ）。
		//! @detail 見失った扱いになる時刻（知らせてから決めた秒数）の位置を覚え、受け持ちが決まるまでに動いた距離を測る。
		//! 確かめる役1体と見張り役1体がそろったフレームを「受け持ちが決まった時」とし、その後は確かめる役の替わり・
		//! 最後に知った所へ着いたか・見張り役の近づき方と構えを測る。状態は、替わるたびに並べ、戦闘扱いを解いた時刻も覚える。
		//----------------------------------------------------------------------------
		void SelfTest::TrackLostRoles()
		{
			using State = EnemyController::State;
			LostRecord& record = m_lostRecord;
			const auto isFighting = [](int state) {
				return state == static_cast<int>(State::Combat) || state == static_cast<int>(State::Pursuit);
			};
			for (std::size_t index = 0; index < 2; ++index) {
				const EnemyController& controller = *m_targets.Enemies[index].Controller;
				const int state = static_cast<int>(controller.GetState());
				std::vector<int>& states = record.States[index];
				if (!states.empty() && states.back() == state) {
					continue;
				}
				if (!states.empty() && isFighting(states.back()) && !isFighting(state) && record.EndTime[index] < 0.0f) {
					record.EndTime[index] = m_caseTime;
					record.EndAfterCombat[index] = controller.IsAfterCombat();
				}
				states.push_back(state);
			}
			const float confirmSeconds = m_targets.Enemies[EnemyB].Controller->GetTacticsTuning().LostConfirmSeconds;
			if (!record.HasPendingMark && m_caseTime >= confirmSeconds) {
				for (std::size_t index = 0; index < 2; ++index) {
					record.PendingMark[index] = m_targets.Enemies[index].Body->GetPosition();
				}
				record.HasPendingMark = true;
			}
			int investigators = 0;
			int current = -1;
			for (std::size_t index = 0; index < 2; ++index) {
				if (m_targets.Enemies[index].Controller->IsLostInvestigator()) {
					++investigators;
					current = static_cast<int>(index);
				}
			}
			record.MaxInvestigators = (std::max)(record.MaxInvestigators, investigators);
			if (record.DecideTime < 0.0f) {
				if (record.HasPendingMark) {
					for (std::size_t index = 0; index < 2; ++index) {
						record.PendingMove[index] = (std::max)(record.PendingMove[index],
							HorizontalDistance(m_targets.Enemies[index].Body->GetPosition(), record.PendingMark[index]));
					}
				}
				if (investigators != 1 || !m_targets.Enemies[static_cast<std::size_t>(1 - current)].Controller->IsLostWatcher()) {
					return;
				}
				record.DecideTime = m_caseTime;
				record.FirstInvestigator = current;
				record.Investigator = current;
				for (std::size_t index = 0; index < 2; ++index) {
					record.DecideDistance[index] = HorizontalDistance(m_targets.Enemies[index].Body->GetPosition(), LostKnownPosition);
				}
				record.Nearest = record.DecideDistance[0] <= record.DecideDistance[1] ? 0 : 1;
				record.WatchStartDistance = record.DecideDistance[1 - current];
			}
			else if (current >= 0 && current != record.Investigator) {
				++record.InvestigatorChanges;
				record.Investigator = current;
				record.InvestigatorMinDistance = 1.0e9f;
				record.ArriveTime = -1.0f;
			}
			// 今の確かめる役が、最後に知った所へ着いたか。
			const float investigatorDistance = HorizontalDistance(
				m_targets.Enemies[static_cast<std::size_t>(record.Investigator)].Body->GetPosition(), LostKnownPosition);
			record.InvestigatorMinDistance = (std::min)(record.InvestigatorMinDistance, investigatorDistance);
			if (record.ArriveTime < 0.0f && investigatorDistance <= LostArriveDistance) {
				record.ArriveTime = m_caseTime;
			}
			// 最初に見張り役になった方が、見張っている間の近づき方と構え。
			const std::size_t watcher = static_cast<std::size_t>(1 - record.FirstInvestigator);
			const EnemyController& watching = *m_targets.Enemies[watcher].Controller;
			if (watching.IsLostWatcher()) {
				record.WatchMinDistance = (std::min)(record.WatchMinDistance,
					HorizontalDistance(m_targets.Enemies[watcher].Body->GetPosition(), LostKnownPosition));
				++record.WatchFrames;
				if (m_caseTime - record.DecideTime >= LostAimSettleSeconds && !watching.IsAiming()) {
					++record.WatchNotAimingFrames;
				}
			}
		}

		//----------------------------------------------------------------------------
		//! 検証の側から、Enemyの声（居場所の叫び・見つからないの知らせ）を1つ叫ぶ。
		//! @detail 叫ぶ位置は知らせるPlayerの位置と同じ所で、検証用の部屋の全体へ、Enemyと同じ遅れで届く。
		//! 番号はEnemyと重ならないので、どのEnemyも自分の声として読み飛ばさない。
		//----------------------------------------------------------------------------
		void SelfTest::EmitTestCallout(std::uint8_t kind, const Engine::Vector3& subject, float observedTime)
		{
			using Game::Manager::CalloutManager;
			CalloutManager::Callout callout;
			callout.Type = static_cast<CalloutManager::Kind>(kind);
			callout.SpeakerId = TestSpeakerId;
			callout.SpeakerPosition = subject;
			callout.Radius = TestCalloutRadius;
			callout.Subject = subject;
			callout.ObservedTime = observedTime;
			CalloutManager::Instance().Emit(callout, m_targets.Enemies[EnemyB].Controller->GetCalloutDelay());
		}

		//----------------------------------------------------------------------------
		//! Playerを見ている仲間がいる時と同じに、居場所の叫びを間隔ごとに叫ぶ（毎フレーム呼ぶ）。
		//! @detail 知った時刻は叫んだ時刻にする（見ている仲間は、叫ぶたびに今の位置を知らせる）。間隔はEnemyの叫ぶ間隔。
		//----------------------------------------------------------------------------
		void SelfTest::UpdateAllySighting(const Engine::Vector3& subject, float deltaTime)
		{
			using Game::Manager::CalloutManager;
			m_allySightingTimer -= deltaTime;
			if (m_allySightingTimer > 0.0f) {
				return;
			}
			EmitTestCallout(static_cast<std::uint8_t>(CalloutManager::Kind::Spotted), subject, CalloutManager::Instance().GetNow());
			m_allySightingTimer = m_targets.Enemies[EnemyB].Controller->GetSpottedCalloutInterval();
		}

		//----------------------------------------------------------------------------
		//! index番目のEnemyを置き直し、向きと、止めるかを決める。
		//----------------------------------------------------------------------------
		void SelfTest::PlaceEnemy(std::size_t index, const Engine::Vector3& position, float yaw, bool halted)
		{
			const EnemyRefs& enemy = m_targets.Enemies[index];
			enemy.Body->SetPosition(position);
			enemy.Body->SetRotation(Engine::Quaternion::CreateFromYawPitchRoll(yaw, 0.0f, 0.0f));
			enemy.Controller->SetHalted(halted);
		}

		//----------------------------------------------------------------------------
		//! index番目のEnemyの射程を、最初に読んだ値へ戻す。
		//! @detail 項目の始めは射程が0（撃たない）。銃の項目が配置の中で呼ぶ。
		//----------------------------------------------------------------------------
		void SelfTest::UseGun(std::size_t index)
		{
			// 項目の始めに0にした射程を、最初に読んだ値へ戻す（射程の内側で止まって構え、撃つEnemyにする）。
			if (index < m_enemyDefaults.size()) {
				m_targets.Enemies[index].Controller->SetHoldDistance(m_enemyDefaults[index].HoldDistance);
			}
		}

		//----------------------------------------------------------------------------
		//! 銃の項目で、今の発数までの記録（狙いの良さの合計・時刻・ダメージ・当たった面の向き）を進める。
		//! @detail 前に見た発数から増えていなければ何もしない。
		//----------------------------------------------------------------------------
		void SelfTest::TrackGunShots(const EnemyGun& gun)
		{
			const std::uint32_t shots = gun.GetShotCount();
			if (shots == m_gun.SeenShots) {
				return;
			}
			// 1フレームに2発以上撃った時は、最後の1発の値で数える（ふつうは1フレームに1発まで）。
			const EnemyGun::ShotResult& last = gun.GetLastShot();
			m_gun.QualitySum += last.Quality * static_cast<float>(shots - m_gun.SeenShots);
			if (m_gun.FirstShotTime < 0.0f) {
				m_gun.FirstShotTime = m_caseTime;
			}
			m_gun.LastShotTime = m_caseTime;
			if (last.Hit) {
				m_gun.MinDamage = (std::min)(m_gun.MinDamage, last.Damage);
				m_gun.MaxDamage = (std::max)(m_gun.MaxDamage, last.Damage);
			}
			else if (last.HitSurface) {
				// 火花を散らす向き（当たった面の向き）は、長さ1で、撃った側を向いている。
				++m_gun.SurfaceHits;
				const float length = last.SurfaceNormal.Length();
				if (std::abs(length - 1.0f) > 0.01f || last.SurfaceNormal.Dot(last.From - last.To) <= 0.0f) {
					++m_gun.BadNormals;
				}
			}
			m_gun.SeenShots = shots;
		}

		//----------------------------------------------------------------------------
		//! 全員のEnemyの足音を鳴らそうとした回数の合計を返す。
		//! @detail 足音のComponentが無いEnemyは0として数える。
		//----------------------------------------------------------------------------
		std::uint64_t SelfTest::CountEnemySteps() const noexcept
		{
			std::uint64_t total = 0;
			for (const EnemyRefs& enemy : m_targets.Enemies) {
				total += enemy.Footsteps ? enemy.Footsteps->GetStepCount() : 0;
			}
			return total;
		}

		//----------------------------------------------------------------------------
		//! EnemyAとEnemyBを部屋の隅で外壁へ向けて止め、検証の邪魔をさせない。
		//----------------------------------------------------------------------------
		void SelfTest::ParkEnemies()
		{
			// 部屋の隅で外壁を向かせて止め、検証の邪魔をさせない。
			PlaceEnemy(EnemyA, Engine::Vector3(600.0f, 0.0f, 0.0f), FaceRight, true);
			PlaceEnemy(EnemyB, Engine::Vector3(0.0f, 0.0f, 600.0f), FaceLeft, true);
		}

		//----------------------------------------------------------------------------
		//! Playerを置き直し、しゃがむかを決める。
		//----------------------------------------------------------------------------
		void SelfTest::PlacePlayer(const Engine::Vector3& position, bool crouching)
		{
			m_targets.Player->SetPosition(position);
			m_targets.PlayerControl->SetCrouching(crouching);
		}

		//----------------------------------------------------------------------------
		//! 低い物陰を置く。
		//----------------------------------------------------------------------------
		void SelfTest::PlaceLowCover(const Engine::Vector3& position)
		{
			m_targets.LowCover->SetPosition(position);
		}

		//----------------------------------------------------------------------------
		//! 検証用の物陰・箱・樽・小部屋の仮の壁を、全部床の下へ退かす。
		//! @detail 細い物の項目が縮めた角の箱の大きさも、ここで元へ戻す。
		//----------------------------------------------------------------------------
		void SelfTest::HideLowCover()
		{
			m_targets.LowCover->SetPosition(HiddenCoverPosition);
			m_targets.CornerBox->SetPosition(HiddenCoverPosition);
			m_targets.BarrelA->SetPosition(HiddenCoverPosition);
			m_targets.BarrelB->SetPosition(HiddenCoverPosition);
			for (Engine::Component::Transform* wall : m_targets.RoomWalls) {
				wall->SetPosition(HiddenCoverPosition);
			}
			m_targets.CoverCrate->SetPosition(HiddenCoverPosition);
			// 細い物の項目が縮めた大きさを、途中で終わった時も元へ戻す。
			m_targets.CornerBox->SetScale(Engine::Vector3::One);
		}

		//----------------------------------------------------------------------------
		//! 全員のEnemyの視認係数を0へ戻す。
		//----------------------------------------------------------------------------
		void SelfTest::ResetAllVisibility()
		{
			for (const EnemyRefs& enemy : m_targets.Enemies) {
				enemy.Vision->ResetVisibility();
			}
		}

		//----------------------------------------------------------------------------
		//! index番目のEnemyとPlayerの水平な距離を返す。
		//----------------------------------------------------------------------------
		float SelfTest::GetEnemyDistance(std::size_t index) const noexcept
		{
			return HorizontalDistance(m_targets.Enemies[index].Body->GetPosition(), m_targets.Player->GetPosition());
		}

		//----------------------------------------------------------------------------
		//! 企画書「警備兵の視界（初版の値）」「走る・しゃがむ（初版の値）」から、視認係数が0から100になるまでの秒数を求める。
		//! @detail 近い距離と遠い距離の秒数を距離で直線に補間し、Playerが走っている・匍匐している・しゃがんでいる時は、
		//! それぞれの倍率で割る。
		//----------------------------------------------------------------------------
		float SelfTest::ExpectedFillSeconds(float distance) const noexcept
		{
			const float ratio = std::clamp(
				(distance - SpecNearDistance) / (SpecViewDistance - SpecNearDistance), 0.0f, 1.0f);
			const float seconds = SpecNearFillSeconds + (SpecFarFillSeconds - SpecNearFillSeconds) * ratio;
			const PlayerController* player = m_targets.PlayerControl;
			if (player->IsRunning()) {
				return seconds / SpecRunMultiplier;
			}
			if (player->IsProne()) {
				return seconds / SpecProneMultiplier;
			}
			return player->IsCrouching() ? seconds / SpecCrouchMultiplier : seconds;
		}
	} // namespace Component
} // namespace Game
