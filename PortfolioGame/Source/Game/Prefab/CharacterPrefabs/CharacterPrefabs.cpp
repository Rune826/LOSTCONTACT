//! @file CharacterPrefabs.cpp
//! @brief 人型のキャラクターの組み立て方の実装

#include "CharacterPrefabs.h"

#include <string>
#include <vector>

#include "../PrefabSettings.h"
#include "../../../Engine/Component/Animator/Animator.h"
#include "../../../Engine/Component/Collider/CapsuleCollider/CapsuleCollider.h"
#include "../../../Engine/Component/ModelRenderer/ModelRenderer.h"
#include "../../../Engine/Component/SkinnedModelRenderer/SkinnedModelRenderer.h"
#include "../../../Engine/Component/Transform/Transform.h"
#include "../../../Engine/Manager/AnimationManager/AnimationManager.h"
#include "../../../Engine/Resource/Model/SkinnedModelResource/SkinnedModelResource.h"
#include "../../../Engine/Utility/Debug/Debug.h"
#include "../../Component/CharacterFigure/CharacterFigure.h"
#include "../../Component/CharacterPreview/CharacterPreview.h"
#include "../../Component/EnemyAwarenessHud/EnemyAwarenessHud.h"
#include "../../Component/EnemyController/EnemyController.h"
#include "../../Component/EnemyFootsteps/EnemyFootsteps.h"
#include "../../Component/EnemyGun/EnemyGun.h"
#include "../../Component/EnemyVision/EnemyVision.h"
#include "../../Component/PlayerCamera/PlayerCamera.h"
#include "../../Component/PlayerController/PlayerController.h"
#include "../../Component/PlayerCover/PlayerCover.h"
#include "../../Component/PlayerDamageScreen/PlayerDamageScreen.h"
#include "../../Component/PlayerFillLight/PlayerFillLight.h"
#include "../../Component/PlayerFootsteps/PlayerFootsteps.h"
#include "../../Component/PlayerHealth/PlayerHealth.h"
#include "../../Component/PlayerHiding/PlayerHiding.h"
#include "../../Component/PlayerTranquilizer/PlayerTranquilizer.h"
#include "../../Utility/SoundVariations/SoundVariations.h"

using namespace Engine;
using namespace Engine::Component;

namespace Game {
	namespace Prefab {
		namespace {
			//--------------------------------------------------------------
			//! @name 足音の効果音
			//! @detail Playerは裸足、Enemyは革靴で、どちらも厚い金属の床を歩く音。歩きと走りで別の音。
			//! どれも「名前_1.wav」から番号の続く限りの何本かで、鳴らすたびに前と違う1本を選ぶ
			//! （10 秒ほど続けて歩いた音から、`Tools/import_sounds.py` が 1 歩ずつ切り出した物）。
			//--------------------------------------------------------------
			//!@{

			constexpr const char* PlayerWalkFootstepSoundStem = "Assets/Sounds/Footstep_Player_Walk";	//!< Playerの歩きの足音
			constexpr const char* PlayerRunFootstepSoundStem = "Assets/Sounds/Footstep_Player_Run";		//!< Playerの走りの足音
			//! Enemyの歩きの足音（Playerに聞かせる効果音）。
			constexpr const char* EnemyWalkFootstepSoundStem = "Assets/Sounds/Footstep_Enemy_Walk";
			//! Enemyの走りの足音（Playerに聞かせる効果音）。
			constexpr const char* EnemyRunFootstepSoundStem = "Assets/Sounds/Footstep_Enemy_Run";

			//!@}

			//! 体力が減った時に画面の端へ重ねる血しぶきの画像（透明度つき。透明度の濃い所から順に現れる）。
			//! @detail 無ければ無い物として動く（画面は赤みだけ）。
			constexpr const char* BloodOverlayPath = "Assets/Texture/blood.png";
			//! 撃たれた時の音。無ければ鳴らない。
			constexpr const char* HitSoundPath = "Assets/Sounds/Hit.wav";

			//--------------------------------------------------------------
			//! @name 銃の音
			//! @detail 元の音（mp3）から `Tools/import_sounds.py` で作る。無ければ鳴らさない。
			//--------------------------------------------------------------
			//!@{

			constexpr const char* TranquilizerSoundPath = "Assets/Sounds/SleepGun.wav";			//!< 麻酔銃の発射音（消音器を付けたような音）
			constexpr const char* GunShotSoundPath = "Assets/Sounds/ShotSubMachineGun.wav";		//!< Enemyの銃声（1発ぶん）
			constexpr const char* MagazineOutSoundPath = "Assets/Sounds/RemoveSubMachineGun.wav";	//!< Enemyが弾倉を外す音
			constexpr const char* MagazineInSoundPath = "Assets/Sounds/SetSubMachineGun.wav";		//!< Enemyが弾倉を入れる音

			//!@}

			//! Enemyが麻酔で眠って倒れる音。無ければ鳴らさない。
			constexpr const char* EnemyCollapseSoundPath = "Assets/Sounds/EnemyCollapse.wav";
			constexpr float EnemyCollapseVolume = 0.8f;	//!< Enemyが倒れる音の大きさ（0～1）

			//--------------------------------------------------------------
			//! @name 倒れる音を鳴らす時刻
			//! @detail 眠ってからの秒数。倒れるモーション（GasMask/EnemySleep.fbx。3.53秒）の骨の高さを測って決めた：
			//! 膝が床に着くのが1.36秒（膝の高さが約5まで下がる）、
			//! 手と胸が床に着くのが2.24秒（手が2.19～2.23秒、胸が止まるのが2.26～2.30秒）。
			//! 膝の音は、体の音の半分の大きさで鳴らす。モーションを替えたら、測り直す。
			//--------------------------------------------------------------
			//!@{

			constexpr float EnemyCollapseKneeSeconds = 1.36f;		//!< 膝が床に着く音を鳴らす時刻（眠ってからの秒数）
			constexpr float EnemyCollapseBodySeconds = 2.24f;		//!< 手と胸が床に着く音を鳴らす時刻（眠ってからの秒数）
			constexpr float EnemyCollapseKneeVolumeRate = 0.5f;	//!< 膝の音の大きさ（体の音に対する割合）

			//!@}

			//! 弾倉を抜き始める音を鳴らす時（弾倉を替える秒数に対する割合）。
			//! @detail 弾倉を替えるモーション（Slim Shooter Pack の reloading。3.3秒）で、左手が銃のどこにあるかを測って決めた：
			//! 弾倉をつかんで下へ抜き始めるのが0.19、新しい弾倉を差し込み終えるのが0.48
			//! （その後0.58～0.66で、銃の上のレバーを引く。この音は無い）。モーションを替えたら、測り直す。
			constexpr float ReloadMagazineOutRatio = 0.19f;
			//! 新しい弾倉を差し込み終える音を鳴らす時（弾倉を替える秒数に対する割合）。測り方はReloadMagazineOutRatioと同じ。
			constexpr float ReloadMagazineInRatio = 0.48f;

			//! 企画書「鬼の視界」の目の高さ。人型の目（腰から68）もほぼこの高さにある。
			constexpr float EnemyEyeHeight = 80.0f;
			//! 頭上の印（捜索の「？」・発見の「！」・眠りの「Zz」）を出す高さ。頭の少し上に出す。
			constexpr float EnemyGaugeHeight = PlayerHeight + 20.0f;

			//--------------------------------------------------------------
			//! @name カバー
			//! @detail 企画書「カバー（初版の値）」。体の表面から12以内の壁へ、壁へ向かう向きから35°以内で0.2秒押し続けると入る。
			//! 企画書の初版の横移動は毎秒40（今の初期値はCoverSideSpeed）。
			//--------------------------------------------------------------
			//!@{

			constexpr float CoverReach = 12.0f;				//!< カバーへ入れる、体の表面から壁までの距離
			constexpr float CoverPushSeconds = 0.2f;		//!< カバーへ入るまで壁へ押し続ける秒数
			constexpr float CoverMaxAngleDegrees = 35.0f;	//!< カバーへ入れる、壁へ向かう向きからの角度（度）
			constexpr float CoverSideSpeed = 60.0f;			//!< カバー中の横移動の速さ（毎秒）
			//! 壁の端で構えた時に体を出す距離（体の幅30と少し）。
			constexpr float CoverLeanDistance = 32.0f;
			//! 壁の端で構えた時に、体を出す・戻すのにかける秒数。
			constexpr float CoverLeanSeconds = 0.15f;
			//! 角を回り込む時に動く速さ。
			//! @detail 企画書「カバー（初版の値）」の「角」。回り込む道は1面あたり約40〜70なので、0.2〜0.4秒で回る。
			constexpr float CoverCornerSpeed = 180.0f;

			//!@}

			//--------------------------------------------------------------
			//! @name 麻酔銃
			//! @detail 企画書「麻酔銃（初版の値）」。
			//--------------------------------------------------------------
			//!@{

			constexpr int TranquilizerAmmo = 3;							//!< 弾の数
			constexpr float TranquilizerRange = 1000.0f;				//!< 射程（カメラからの距離）
			constexpr float TranquilizerCooldownSeconds = 1.0f;			//!< 次に撃てるまでの秒数
			constexpr float TranquilizerSleepSeconds = 30.0f;			//!< 当たったEnemyが眠る秒数
			constexpr float TranquilizerShotNoiseRadius = 150.0f;		//!< 撃った時の物音の届く半径
			constexpr float TranquilizerImpactNoiseRadius = 300.0f;		//!< 弾が当たった所の物音の届く半径
			//! 麻酔の眠りから起きた時の、Enemyの視認係数（EnemyController::SetWakeVisibility）。
			constexpr float EnemyWakeVisibility = 20.0f;

			//!@}

			//--------------------------------------------------------------
			//! @name 構えの視点
			//! @detail 構えの肩越し視点：右肩のすぐ後ろ。
			//! 視点が水平の時、Playerの腰から上が画面の左下に大きく映り、頭の上が画面の上から約3割に来る。
			//--------------------------------------------------------------
			//!@{

			constexpr float AimCameraDistance = 40.0f;		//!< 構えた時に、注視点から寄る距離
			constexpr float AimShoulderOffset = 19.0f;		//!< 構えた時に、注視点を右へずらす幅
			constexpr float AimBlendSeconds = 0.25f;		//!< ふだんの視点と構えの視点を切り替える秒数
			//! 構えの時の、見る高さ（足元から。ふだんは70）。
			constexpr float AimLookAtHeight = 83.0f;
			//! 構えの時の画角（度。ふだんは60。狭めてズームする）。
			constexpr float AimFieldOfViewDegrees = 50.0f;

			//!@}

			//! 企画書「見た目（初版の値）」の人型のモデルとモーション（Mixamoの素材）のパス。
			//! @detail PlayerはAlien Soldier、EnemyはGas Mask。
			//! モーションはモデルごとに落とした物を使う（骨の長さがモデルごとに違うため）。nullptrのモーションは使わない。
			struct FigureAssets {
				const char* Model = nullptr;			//!< 骨で動かす人型のモデル
				const char* Idle = nullptr;				//!< 立って待つ
				const char* Walk = nullptr;				//!< 歩く
				const char* Run = nullptr;				//!< 走る
				const char* CrouchIdle = nullptr;		//!< しゃがんで待つ
				const char* CrouchWalk = nullptr;		//!< しゃがんで歩く
				const char* Aim = nullptr;				//!< 構え（上半身へ重ねる）
				const char* Sleep = nullptr;			//!< 麻酔で眠って倒れる（Enemy）
				//! カバーで止まった時の、背中を壁に付けた姿勢（立ち・顔を左へ向ける）。
				const char* CoverStandLeft = nullptr;
				//! カバーで止まった時の、背中を壁に付けた姿勢（立ち・顔を右へ向ける）。
				const char* CoverStandRight = nullptr;
				//! カバーで止まった時の、背中を壁に付けた姿勢（しゃがみ・顔を左へ向ける）。
				const char* CoverCrouchLeft = nullptr;
				//! カバーで止まった時の、背中を壁に付けた姿勢（しゃがみ・顔を右へ向ける）。
				const char* CoverCrouchRight = nullptr;
				const char* ProneIdle = nullptr;		//!< 匍匐（企画書「匍匐（初版の値）」）：伏せた待機
				const char* ProneForward = nullptr;		//!< 匍匐：這い進む
				const char* CrouchToProne = nullptr;	//!< 匍匐：しゃがみから伏せる
				const char* ProneToCrouch = nullptr;	//!< 匍匐：伏せた所からしゃがむ
				const char* ProneToStand = nullptr;		//!< 匍匐：伏せた所から立つ
				//! その場で足を踏み替えて左へ向きを変える（Enemy）。
				const char* TurnLeft = nullptr;
				//! その場で足を踏み替えて右へ向きを変える（Enemy）。
				const char* TurnRight = nullptr;
				const char* Death = nullptr;			//!< 体力が尽きて倒れる（Player）
				const char* Fire = nullptr;				//!< 撃つ間（反動）に、上半身へ重ねる（Enemy）
				const char* Reload = nullptr;			//!< 弾倉を替える間に、上半身へ重ねる（Enemy）
				const char* StandToCrouch = nullptr;	//!< 止まったまま、立ちからしゃがむ時のつなぎ（Player）
				const char* CrouchToStand = nullptr;	//!< 止まったまま、しゃがみから立つ時のつなぎ（Player）
				//! 高い壁のカバーで、背中を壁に付けたまま左へ横歩きする（Player。左は体から見て進む向き）。
				const char* CoverSneakLeft = nullptr;
				//! 高い壁のカバーで、背中を壁に付けたまま右へ横歩きする（Player。右は体から見て進む向き）。
				const char* CoverSneakRight = nullptr;
				const char* AimIdle = nullptr;			//!< 構えたまま立って止まる時の、全身のモーション（Player）
				const char* AimCrouchIdle = nullptr;	//!< 構えたまましゃがんで止まる時の、全身のモーション（Player）
				const char* AimWalkForward = nullptr;	//!< 構えたまま前へ歩く時の、全身のモーション（Player）
				const char* AimWalkBackward = nullptr;	//!< 構えたまま後ろへ歩く時の、全身のモーション（Player）
				const char* AimStrafeLeft = nullptr;	//!< 構えたまま左へ歩く時の、全身のモーション（Player）
				const char* AimStrafeRight = nullptr;	//!< 構えたまま右へ歩く時の、全身のモーション（Player）
			};
			//! Playerの人型のモデルとモーション（Alien Soldier）。
			constexpr FigureAssets PlayerAssets = {
				"Assets/Characters/AlienSoldier/AlienSoldier.fbx",
				"Assets/Characters/AlienSoldier/Idle.fbx",
				"Assets/Characters/AlienSoldier/Walking.fbx",
				"Assets/Characters/AlienSoldier/Running.fbx",
				// しゃがみは素手のモーション（麻酔銃は構えている間だけ持つので、ふだんは手が空いている）。
				"Assets/Characters/AlienSoldier/Crouch Idle Unarmed.fbx",
				"Assets/Characters/AlienSoldier/Crouch Walking Unarmed.fbx",
				"Assets/Characters/AlienSoldier/Pistol Idle.fbx",
				nullptr,
				"Assets/Characters/AlienSoldier/Cover Stand Look Left.fbx",
				"Assets/Characters/AlienSoldier/Cover Stand Look Right.fbx",
				"Assets/Characters/AlienSoldier/Cover Crouch Look Left.fbx",
				"Assets/Characters/AlienSoldier/Cover Crouch Look Right.fbx",
				"Assets/Characters/AlienSoldier/Prone Idle.fbx",
				"Assets/Characters/AlienSoldier/Prone Forward.fbx",
				"Assets/Characters/AlienSoldier/Crouch To Prone.fbx",
				"Assets/Characters/AlienSoldier/Prone To Crouch.fbx",
				// 伏せた所から立つ専用のモーションは使わない。
				// Mixamo の Getting Up は顔を床に付けた姿勢から始まり（伏せた待機とつながらない）、立ち上がるのに4秒かかるので、
				// しゃがみへ起きるモーションの後に立ち・走りへ混ぜる（CharacterFigure）。
				nullptr,
				nullptr,
				nullptr,
				// Mixamo の Dying（後ろへ倒れて仰向けになる。4.4秒）。
				"Assets/Characters/AlienSoldier/PlayerDying.fbx",
				nullptr,
				nullptr,
				// Mixamo の Standing To Crouched / Crouched To Standing（素手。約0.6秒。しゃがむ・立つ秒数に合わせて速めて再生する）。
				"Assets/Characters/AlienSoldier/Stand To Crouch.fbx",
				"Assets/Characters/AlienSoldier/Crouch To Stand.fbx",
				// Mixamo の Left / Right Cover Sneak（背中を壁に付けたまま横へ歩く）。
				"Assets/Characters/AlienSoldier/Cover Sneak Left.fbx",
				"Assets/Characters/AlienSoldier/Cover Sneak Right.fbx",
				// Mixamo の Pistol Idle（上半身の構えと同じ物を全身で）・Pistol Kneeling Idle（片膝を突いて構える）・
				// Pistol Walk / Pistol Walk Backward。
				// 左右へ歩く Pistol Strafe（置いてある）は使わない。足を交差させて素早く横へ跳ぶ運びで、
				// 構えて歩く速さに合わせると約0.6倍の遅回しになり、不自然に見えた。
				// 左右・斜めへは、前へ歩く脚に上半身の構えを重ねる（企画書「見た目（初版の値）」の「麻酔銃」）。
				"Assets/Characters/AlienSoldier/Pistol Idle.fbx",
				"Assets/Characters/AlienSoldier/Pistol Kneeling Idle.fbx",
				"Assets/Characters/AlienSoldier/Pistol Walk.fbx",
				"Assets/Characters/AlienSoldier/Pistol Walk Backward.fbx",
				nullptr,
				nullptr };
			//! Enemyの人型のモデルとモーション（Gas Mask）。
			//! @detail 追跡の走りは、追跡の速さ（毎秒120）に近い Rifle Run Slow を使う（Rifle Run Fast は自然な速さが約2倍で、遅回しになり過ぎる）。
			constexpr FigureAssets GuardAssets = {
				"Assets/Characters/GasMask/GasMask.fbx",
				"Assets/Characters/GasMask/Rifle Idle.fbx",
				"Assets/Characters/GasMask/Walk With Rifle.fbx",
				"Assets/Characters/GasMask/Rifle Run Slow.fbx",
				// しゃがみ待機：Mixamo の Idle Crouching（ライフルを持ってしゃがむ）。物陰に隠れている間に使う。
				// 同じく置いてある Crouch Idle に替えてもよい（どちらが自然かは遊ぶ画面で決める）。
				"Assets/Characters/GasMask/Idle Crouching.fbx",
				nullptr,
				// 構え：Mixamo の Rifle Aiming Idle（ライフルを肩に付けて狙う）。上半身へ重ねる。
				"Assets/Characters/GasMask/Rifle Aiming Idle.fbx",
				// 眠り：麻酔銃が当たると、膝から崩れてうつ伏せに倒れる（1回だけ再生して、倒れた姿勢で止める）。
				"Assets/Characters/GasMask/EnemySleep.fbx",
				nullptr,
				nullptr,
				nullptr,
				nullptr,
				nullptr,
				nullptr,
				nullptr,
				nullptr,
				nullptr,
				// Mixamo の Turn 90 Left / Right（ライフルを持ったまま、その場で 90° 回る。1秒）。
				"Assets/Characters/GasMask/Rifle Turn Left 90.fbx",
				"Assets/Characters/GasMask/Rifle Turn Right 90.fbx",
				nullptr,
				// 撃つ間の反動：Mixamo の Firing Rifle。弾倉を替える：Slim Shooter Pack の reloading。
				"Assets/Characters/GasMask/Firing Rifle.fbx",
				"Assets/Characters/GasMask/Slim Shooter Pack/reloading.fbx" };

			//! 手に持つ銃のモデルと、手への持たせ方。
			//! @detail モデルは Quaternius の Ultimate Gun Pack（CC0）から `Tools/import_gun_pack.py` で取り込んだ物。
			//! モデルの向きは、銃口が+X、上が+Y、原点はグリップの中心。画像は無く、材質の色で塗られている。
			struct WeaponSpec {
				const char* ModelPath;	//!< 銃のモデルのパス
				//! モデルの1を、人型のモデルの単位（Mixamo。背丈が約180）でいくつにするか。
				float Scale;
				//! 右手の骨から見た、グリップの中心の位置（人型のモデルの単位）。
				//! @detail 初期値。調整値として保存されていれば、そちらを使う（Prefabs.json の weaponOffset など）。
				Vector3 GripOffset;
				//! 右手の骨から見た、グリップの向き（度。縦・横・ひねり）。初期値。
				Vector3 GripDegrees;
				//! いつも手に持つか（falseなら、構えている間だけ出す）。
				bool AlwaysHeld;
				//! 左の手のひらを当てる、銃の上の点（銃のモデルの座標）。初期値。
				Vector3 SupportGunPoint;
				//! 左手の骨から見た手のひらの中心（人型のモデルの単位）。初期値。
				Vector3 SupportPalmOffset;
				//! 銃口の位置（銃のモデルの座標。`Tools/import_gun_pack.py` が取り込む時に出す値）。弾の線と銃口の光を出す所。
				Vector3 Muzzle;
			};
			//! Playerの麻酔銃：サイレンサー付きのピストル。構えている間だけ右手に出す（企画書「見た目」）。
			const WeaponSpec PlayerWeapon = {
				"Assets/Weapons/TranquilizerPistol.obj", 9.5f, Vector3(-1.3f, 10.6f, -1.9f), Vector3(11.0f, -178.0f, 93.0f), false, Vector3(0.0f, -0.18f, 0.26f), Vector3(0.0f, 9.0f, -1.2f), Vector3(1.61f, 0.96f, 0.0f) };
			//! Enemyのライフル：M4風のアサルトライフル。いつも持つ。
			//! @detail 左手は、ハンドガード（銃身を覆う筒）の真ん中の下へ添える。
			const WeaponSpec GuardWeapon = {
				"Assets/Weapons/GuardRifle.obj", 17.0f, Vector3(0.45f, 9.0f, -1.8f), Vector3(6.0f, -161.0f, 99.0f), true, Vector3(1.75f, 0.55f, 0.0f), Vector3(0.0f, 9.5f, -1.2f), Vector3(3.61f, 0.64f, 0.0f) };

			//----------------------------------------------------------------------------
			//! モーションを読み込む。
			//! @detail requiredでないモーションが無い時は、近いモーションで代用する（CharacterFigure）ので知らせるだけ。
			//! @param [in] path     モーションのパス。nullptrなら読まない
			//! @param [in] required trueなら、読めない時にエラーとしてログへ出す
			//! @return 読んだモーション。pathがnullptr・読めなかった時はnullptr
			//----------------------------------------------------------------------------
			Game::Component::CharacterFigure::Clip LoadMotion(const char* path, bool required)
			{
				if (!path) {
					return nullptr;
				}
				auto clip = Engine::Manager::AnimationManager::Instance().LoadClip(path);
				if (!clip) {
					const std::string reason = Engine::Manager::AnimationManager::Instance().GetLastError();
					if (required) {
						Engine::LogError("人型のモーションを読み込めませんでした: " + reason);
					}
					else {
						// 理由も出す（「ファイルが無い」のか「壊れている・版が違う」のかを、ログで見分けられるように）。
						Engine::LogInfo(std::string("人型のモーションを読めないので、近いモーションで代用します: ") + path + "（" + reason + "）");
					}
				}
				return clip;
			}

			//----------------------------------------------------------------------------
			//! 骨で動かす人型のモデル・Animator・手に持つ銃を足し、状態に合わせてモーションを選ぶCharacterFigureを最後に足す。
			//! @detail 銃のモデルを読み込めなかった時は、銃なしで続ける。
			//! @param [in,out] object     見た目を足すGameObject
			//! @param [in]     assets     人型のモデルとモーションのパス
			//! @param [in]     weaponSpec 手に持つ銃
			//! @return 足したCharacterFigure。モデルを読み込めなかった時はnullptr（理由はログへ出す）
			//----------------------------------------------------------------------------
			Game::Component::CharacterFigure* AddCharacterFigure(
				GameObject& object,
				const FigureAssets& assets,
				const WeaponSpec& weaponSpec)
			{
				auto* model = object.AddComponent<SkinnedModelRenderer>(assets.Model);
				if (!model->IsReady()) {
					Engine::LogError("人型のモデルを読み込めませんでした: " + model->GetLastError());
					return nullptr;
				}
				auto* animator = object.AddComponent<Animator>();

				Game::Component::CharacterFigure::Clips clips;
				clips.Idle = LoadMotion(assets.Idle, true);
				clips.Walk = LoadMotion(assets.Walk, true);
				clips.Run = LoadMotion(assets.Run, true);
				clips.CrouchIdle = LoadMotion(assets.CrouchIdle, false);
				clips.CrouchWalk = LoadMotion(assets.CrouchWalk, false);
				clips.Aim = LoadMotion(assets.Aim, false);
				clips.Sleep = LoadMotion(assets.Sleep, false);
				clips.CoverStandLeft = LoadMotion(assets.CoverStandLeft, false);
				clips.CoverStandRight = LoadMotion(assets.CoverStandRight, false);
				clips.CoverCrouchLeft = LoadMotion(assets.CoverCrouchLeft, false);
				clips.CoverCrouchRight = LoadMotion(assets.CoverCrouchRight, false);
				clips.ProneIdle = LoadMotion(assets.ProneIdle, false);
				clips.ProneForward = LoadMotion(assets.ProneForward, false);
				clips.CrouchToProne = LoadMotion(assets.CrouchToProne, false);
				clips.ProneToCrouch = LoadMotion(assets.ProneToCrouch, false);
				clips.ProneToStand = LoadMotion(assets.ProneToStand, false);
				clips.TurnLeft = LoadMotion(assets.TurnLeft, false);
				clips.TurnRight = LoadMotion(assets.TurnRight, false);
				clips.Death = LoadMotion(assets.Death, false);
				clips.Fire = LoadMotion(assets.Fire, false);
				clips.Reload = LoadMotion(assets.Reload, false);
				clips.StandToCrouch = LoadMotion(assets.StandToCrouch, false);
				clips.CrouchToStand = LoadMotion(assets.CrouchToStand, false);
				clips.CoverSneakLeft = LoadMotion(assets.CoverSneakLeft, false);
				clips.CoverSneakRight = LoadMotion(assets.CoverSneakRight, false);
				clips.AimIdle = LoadMotion(assets.AimIdle, false);
				clips.AimCrouchIdle = LoadMotion(assets.AimCrouchIdle, false);
				clips.AimWalkForward = LoadMotion(assets.AimWalkForward, false);
				clips.AimWalkBackward = LoadMotion(assets.AimWalkBackward, false);
				clips.AimStrafeLeft = LoadMotion(assets.AimStrafeLeft, false);
				clips.AimStrafeRight = LoadMotion(assets.AimStrafeRight, false);

				// 銃のモデルを読み込めなかった時は、銃なしで続ける（人型は出す）。
				// 銃の出し方はCharacterFigureが決めるので、インスペクターと保存データには出さない。
				ModelRenderer* weapon = object.AddComponent<ModelRenderer>(weaponSpec.ModelPath);
				weapon->SetEditorHidden(true);
				if (!weapon->IsReady()) {
					Engine::LogError("銃のモデルを読み込めませんでした: " + weapon->GetLastError());
					weapon->SetActive(false);
					weapon = nullptr;
				}

				auto* figure = object.AddComponent<Game::Component::CharacterFigure>(
					model, animator, weapon, std::move(clips), PlayerHeight);
				figure->SetWeaponShape(Matrix4x4::CreateScale(weaponSpec.Scale));
				figure->SetWeaponGrip(weaponSpec.GripOffset, Vector3(
					DirectX::XMConvertToRadians(weaponSpec.GripDegrees.x),
					DirectX::XMConvertToRadians(weaponSpec.GripDegrees.y),
					DirectX::XMConvertToRadians(weaponSpec.GripDegrees.z)));
				figure->SetWeaponAlwaysHeld(weaponSpec.AlwaysHeld);
				figure->SetWeaponSupport(weaponSpec.SupportGunPoint, weaponSpec.SupportPalmOffset);
				figure->SetWeaponMuzzle(weaponSpec.Muzzle);
				figure->SetBodyRadius(PlayerRadius);
				return figure;
			}
		}

		//----------------------------------------------------------------------------
		//! 人型のPlayerと、肩越しに追うカメラを作る。
		//! @detail Playerには、当たり判定・操作・カバー・見た目・足音・隠れる・体力・画面の血と赤み・麻酔銃・弱い照らしを付ける。
		//! 同じフレームの値を読む順に合わせて、Componentを足す順を決めている（各所のコメント）。
		//----------------------------------------------------------------------------
		PlayerParts CreatePlayer(const Vector3& start)
		{
			PlayerParts parts;
			// カメラオブジェクトを生成。
			parts.Camera = std::make_unique<GameObject>();
			// Playerオブジェクトを生成。
			parts.Player = std::make_unique<GameObject>();
			// カメラにトランスフォームコンポーネントを追加
			parts.Camera->AddComponent<Transform>();
			// Playerにトランスフォームコンポーネントを追加。
			auto* pTransform = parts.Player->AddComponent<Transform>(start);
			// カメラにPlayerCameraコンポーネントを追加（追従対象をPlayerに設定）
			auto* playerCamera = parts.Camera->AddComponent<Game::Component::PlayerCamera>(pTransform);
			// 背丈90の仮Playerを、頭の少し上の後方から見下ろす。
			playerCamera->SetFollowOffset(Vector3(0.0f, 110.0f, -120.0f));
			playerCamera->SetLookAtOffset(Vector3(0.0f, 70.0f, 0.0f));
			playerCamera->SetAimView(AimCameraDistance, AimShoulderOffset, AimBlendSeconds);
			playerCamera->SetAimFraming(AimLookAtHeight, DirectX::XMConvertToRadians(AimFieldOfViewDegrees));
			playerCamera->SetPerspective(
				DirectX::XMConvertToRadians(60.0f),
				0.1f,
				2000.0f);
			auto* playerCollider = parts.Player->AddComponent<CapsuleCollider>(
				PlayerRadius, PlayerHeight, Vector3(0.0f, PlayerHeight * 0.5f, 0.0f));
			playerCollider->SetLayer(CollisionLayer::Player);
			playerCollider->SetLayerMask(LayerMask::FromLayers(
				{ CollisionLayer::Wall, CollisionLayer::Enemy,
					CollisionLayer::Ground, CollisionLayer::Item,
					CollisionLayer::Goal }));
			playerCollider->SetStatic(false);
			// Colliderを先に生成し、移動側が接触情報を安全に参照できるようにする。
			auto* pController =
				parts.Player->AddComponent<Game::Component::PlayerController>(
					playerCamera,
					playerCollider);
			pController->SetTurnSpeed(DirectX::XMConvertToRadians(540.0f));	// 1秒あたり540度回転する。
			// カメラは、Playerの姿勢（立ち・しゃがみ・匍匐）で見る高さを変える。
			playerCamera->SetPostureSource(pController);
			// カバー。同じフレームのPlayerController::Updateが決めた入力の向きを読み、LateUpdateで壁の端に止めるため直後に追加する。
			auto* cover = parts.Player->AddComponent<Game::Component::PlayerCover>(pController, PlayerRadius);
			cover->SetEnterParameters(CoverReach, CoverPushSeconds, DirectX::XMConvertToRadians(CoverMaxAngleDegrees));
			cover->SetSideSpeed(CoverSideSpeed);
			cover->SetLeanParameters(CoverLeanDistance, CoverLeanSeconds);
			cover->SetCornerSpeed(CoverCornerSpeed);
			cover->SetCamera(playerCamera);
			// 見た目（黒い潜入スーツの人型のモデルと、構えた時だけ右手に持つ麻酔銃）。PlayerControllerの姿勢を読むため、その後に追加する。
			auto* playerFigure = AddCharacterFigure(*parts.Player, PlayerAssets, PlayerWeapon);
			if (playerFigure) {
				playerFigure->SetPlayerSource(pController);
				// 構え中の視点の上下は、構えた上半身が曲がる範囲までにする（上限は見た目の調整値から読む）。
				playerCamera->SetAimPitchSource(playerFigure);
				// 伏せた体の前後の長さを、見た目の体から測って渡す（壁へ頭から這い寄った時に、壁の手前で止めるため）。
				Game::Component::CharacterFigure::CoverExtent proneExtent;
				if (playerFigure->GetProneExtent(proneExtent)) {
					pController->SetProneBodyExtents(proneExtent.Front, proneExtent.Back);
				}
			}
			// カバーは見た目の体の広がりで、体が全部壁の陰に入る所を決める（見た目を作れなかった時は当たり判定の半径を使う）。
			cover->SetFigure(playerFigure);
			// 足音（Enemyが聞く物音と、スピーカーの効果音）。PlayerControllerの姿勢を読むため、その後に追加する。
			// 効果音は、見た目の足が床に着いたフレームに鳴らす。見た目がそのフレームに数えた結果を読むため、見た目より後に追加する。
			auto* footsteps = parts.Player->AddComponent<Game::Component::PlayerFootsteps>(
				pController, Game::Utility::SoundVariations::FindNumbered(PlayerWalkFootstepSoundStem),
				Game::Utility::SoundVariations::FindNumbered(PlayerRunFootstepSoundStem));
			footsteps->SetFigure(playerFigure);
			// 隠れ場所への出入り。隠れ場所とEnemyの視界は、それらを作った後で登録する。
			auto* hiding = parts.Player->AddComponent<Game::Component::PlayerHiding>(pController, playerFigure, playerCollider);
			// 体力。押し戻し後の位置の差から「どれだけ動いているか」を測るためLateUpdateで動く。隠れ場所の中は止まっている扱いにする。
			auto* health = parts.Player->AddComponent<Game::Component::PlayerHealth>(pController, hiding);
			if (playerFigure) {
				// 倒れた後は、倒れるモーションを再生する。
				playerFigure->SetHealthSource(health);
			}
			// 体力を、画面の端の血と赤みで示す（ゲージは出さない）。体力がそのフレームに決めた値を読むので、体力の後に追加する。
			parts.Player->AddComponent<Game::Component::PlayerDamageScreen>(health, playerCamera, BloodOverlayPath, HitSoundPath);
			// 麻酔銃。押し戻し後のカメラで撃つためLateUpdateで動き、Enemyの視界（EnemyのLateUpdate）より先に当たりを決める。
			auto* tranquilizer = parts.Player->AddComponent<Game::Component::PlayerTranquilizer>(pController, playerCamera);
			tranquilizer->SetMaxAmmo(TranquilizerAmmo);
			tranquilizer->SetRange(TranquilizerRange);
			tranquilizer->SetCooldownSeconds(TranquilizerCooldownSeconds);
			tranquilizer->SetSleepSeconds(TranquilizerSleepSeconds);
			tranquilizer->SetNoiseRadii(TranquilizerShotNoiseRadius, TranquilizerImpactNoiseRadius);
			tranquilizer->SetShotSound(TranquilizerSoundPath);
			// 暗い所でも姿が分かるよう、カメラ側からPlayerの体と銃だけを弱く照らす。
			// 押し戻し後のカメラの向きを読むので、カバーより後ろに追加する。
			if (playerFigure) {
				parts.Player->AddComponent<Game::Component::PlayerFillLight>(
					playerCamera, playerFigure->GetModelRenderer(), playerFigure->GetWeaponRenderer());
			}
			return parts;
		}

		//----------------------------------------------------------------------------
		//! 巡回路を歩くEnemyを作る。
		//! @detail 見た目は、戦闘服にガスマスクの人型と、いつも持つライフル。
		//! 視界でPlayerを探し、頭上に状態の印を出す（視認係数そのものは出さない）。足音を鳴らし、止まって構えている間だけ撃つ。
		//! 同じフレームの値を読む順に合わせて、Componentを足す順を決めている（各所のコメント）。
		//----------------------------------------------------------------------------
		std::unique_ptr<GameObject> CreateEnemy(
			std::vector<Vector3> waypoints,
			Transform* player,
			const Game::Component::PlayerController* playerPosture,
			const Game::Component::PlayerHiding* playerHiding,
			Game::Component::PlayerHealth* playerHealth,
			const Game::Component::PlayerCamera* playerCamera)
		{
			auto enemy = std::make_unique<GameObject>();
			// Enemyの位置と向きは巡回路の最初の地点から決まる（EnemyController）。Transformは保存しない。
			enemy->SetTransformDerived(true);
			enemy->AddComponent<Transform>(waypoints.empty() ? Vector3::Zero : waypoints.front());

			// Enemyは壁・柱に押し戻されて通り抜けず、Playerとは押し合う。
			// 床とは判定せず、高さはEnemyControllerが巡回路の高さに保つ（重力を持たない）。
			auto* collider = enemy->AddComponent<CapsuleCollider>(
				PlayerRadius, PlayerHeight, Vector3(0.0f, PlayerHeight * 0.5f, 0.0f));
			collider->SetLayer(CollisionLayer::Enemy);
			collider->SetLayerMask(LayerMask::FromLayers(
				{ CollisionLayer::Player, CollisionLayer::Wall }));
			collider->SetStatic(false);

			// EnemyControllerがInitでEnemyVisionを参照するため、視界を先に追加する。
			auto* vision = enemy->AddComponent<Game::Component::EnemyVision>(player);
			vision->SetEyeHeight(EnemyEyeHeight);
			// 頭は背丈の少し下、胴は背丈の半分へ視線を通す。しゃがむと両方が低くなる。
			vision->SetTargetSightHeights(PlayerHeight - 10.0f, PlayerHeight * 0.5f);
			vision->SetTargetCrouchSightHeights(PlayerCrouchHeight - 5.0f, PlayerCrouchHeight * 0.5f);
			vision->SetTargetPosture(playerPosture);
			vision->SetTargetHiding(playerHiding);
			auto* controller = enemy->AddComponent<Game::Component::EnemyController>(std::move(waypoints));
			// 戦闘態勢の間は、Playerの体とEnemyの体が触れる手前で止まる（触れても捕まらない）。
			controller->SetChaseStopDistance(EnemyChaseStopDistance);
			controller->SetWakeVisibility(EnemyWakeVisibility);
			controller->SetCollapseSound(EnemyCollapseSoundPath, EnemyCollapseVolume);
			controller->SetCollapseSoundTiming(EnemyCollapseKneeSeconds, EnemyCollapseBodySeconds, EnemyCollapseKneeVolumeRate);
			enemy->AddComponent<Game::Component::EnemyAwarenessHud>(EnemyGaugeHeight);
			// 見た目（戦闘服にガスマスクの人型のモデルと、いつも持つライフル）。
			// EnemyControllerの状態（走る・眠り）を読むため、その後に追加する。
			auto* figure = AddCharacterFigure(*enemy, GuardAssets, GuardWeapon);
			if (figure) {
				figure->SetEnemySource(controller);
			}
			// 足音（Playerに聞かせる効果音）。見た目がそのフレームに数えた、足が床に着いた回数を読むため、見た目の後に追加する。
			auto* footsteps = enemy->AddComponent<Game::Component::EnemyFootsteps>(
				controller, figure, Game::Utility::SoundVariations::FindNumbered(EnemyWalkFootstepSoundStem),
				Game::Utility::SoundVariations::FindNumbered(EnemyRunFootstepSoundStem));
			footsteps->SetListener(player, playerCamera);
			// 銃。止まって構えている間だけ撃つ。そのフレームの視界の結果と、見た目の銃口の位置を使うので、視界・見た目の後に追加する。
			Game::Component::EnemyGun::Sounds gunSounds;
			gunSounds.Shot = GunShotSoundPath;
			gunSounds.MagazineOut = MagazineOutSoundPath;
			gunSounds.MagazineIn = MagazineInSoundPath;
			auto* gun = enemy->AddComponent<Game::Component::EnemyGun>(
				controller, vision, figure, player, playerPosture, playerHealth, std::move(gunSounds));
			gun->SetMagazineSoundRatios(ReloadMagazineOutRatio, ReloadMagazineInRatio);
			if (figure) {
				figure->SetEnemyGun(gun);
			}
			return enemy;
		}

		//----------------------------------------------------------------------------
		//! キャラクターのモデルとモーションの確認用に、骨で動かすモデル1体を作る。
		//! @detail ModelPathが無い時と、モデルを読み込めなかった時はnullptr。読めなかったモーションは飛ばす。
		//----------------------------------------------------------------------------
		std::unique_ptr<GameObject> CreateCharacterPreview(const CharacterPreviewDesc& desc)
		{
			if (!desc.ModelPath) {
				return nullptr;
			}
			auto object = std::make_unique<GameObject>();
			object->AddComponent<Transform>(
				desc.Position,
				Quaternion::CreateFromYawPitchRoll(desc.Yaw, 0.0f, 0.0f),
				Vector3::One);

			auto* renderer = object->AddComponent<SkinnedModelRenderer>(desc.ModelPath);
			if (!renderer->IsReady()) {
				Engine::LogError("確認用のキャラクターを読み込めませんでした: " + renderer->GetLastError());
				return nullptr;
			}
			// モデルの背丈（バインド姿勢の頭の上）をPlayerの背丈に合わせる。
			// Mixamoのモデルは左手座標系へ直すと-Zを向くので、GameObjectの前（+Z）を向くよう半回転させる。
			// TransformのScaleは1のままにする（当たり判定などへ影響させない）。
			const float modelHeight = renderer->GetModel()->GetBounds().Max.y;
			const float scale = modelHeight > 0.0f ? PlayerHeight / modelHeight : 1.0f;
			renderer->SetModelOffset(
				Matrix4x4::CreateScale(scale) * Matrix4x4::CreateRotationY(Engine::PI));

			auto* animator = object->AddComponent<Animator>();
			auto& animations = Engine::Manager::AnimationManager::Instance();
			std::vector<std::shared_ptr<Engine::Resource::AnimationClipResource>> clips;
			for (const char* clipPath : desc.ClipPaths) {
				auto clip = animations.LoadClip(clipPath);
				if (!clip) {
					Engine::LogError("確認用のモーションを読み込めませんでした: " + animations.GetLastError());
					continue;
				}
				clips.push_back(std::move(clip));
			}

			int upperLayer = -1;
			std::shared_ptr<Engine::Resource::AnimationClipResource> upperClip;
			if (desc.UpperBone && desc.UpperClipPath) {
				upperClip = animations.LoadClip(desc.UpperClipPath);
				if (!upperClip) {
					Engine::LogError("確認用の上半身のモーションを読み込めませんでした: " + animations.GetLastError());
				}
				else {
					upperLayer = animator->AddLayer(desc.UpperBone, desc.KeepUpperOrientation);
				}
			}
			object->AddComponent<Game::Component::CharacterPreview>(
				animator, std::move(clips), desc.SecondsPerClip, upperLayer, std::move(upperClip));
			return object;
		}
	} // namespace Prefab
} // namespace Game
