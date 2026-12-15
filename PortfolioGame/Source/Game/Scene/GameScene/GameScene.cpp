//! @file GameScene.cpp
//! @brief GameSceneの実装（物の組み立てとつなぎ。確認の組み立てはGameSceneDiagnostics.cpp）

#include "GameScene.h"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "../../../Engine/Component/Transform/Transform.h"
#include "../../../Engine/Utility/Debug/Debug.h"
#include "../../Component/EnemyController/EnemyController.h"
#include "../../Component/EnemyFootsteps/EnemyFootsteps.h"
#include "../../Component/EnemyVision/EnemyVision.h"
#include "../../Component/HidingSpot/HidingSpot.h"
#include "../../Component/Minimap/Minimap.h"
#include "../../Component/NavMeshGizmo/NavMeshGizmo.h"
#include "../../../Engine/Component/EffectEmitter/LooseEffectLayer/LooseEffectLayer.h"
#include "../../../Engine/Manager/EffectManager/EffectManager.h"
#include "../../Component/PauseMenu/PauseMenu.h"
#include "../../Component/PlayerCamera/PlayerCamera.h"
#include "../../Component/PlayerController/PlayerController.h"
#include "../../Component/PlayerHealth/PlayerHealth.h"
#include "../../Component/PlayerHiding/PlayerHiding.h"
#include "../../Component/SelfTest/SelfTest.h"
#include "../../Component/StageAmbience/StageAmbience.h"
#include "../../Component/StageFlow/StageFlow.h"
#include "../../Manager/NavigationManager/NavigationManager.h"
#include "../../Manager/FlashLightManager/FlashLightManager.h"
#include "../../Manager/NoiseManager/NoiseManager.h"
#include "../../Manager/CalloutManager/CalloutManager.h"
#include "../../Map/MapList.h"
#include "../../Prefab/CharacterPrefabs/CharacterPrefabs.h"
#include "../../Prefab/PrefabKind/PrefabKind.h"
#include "../../Prefab/PrefabSettings.h"
#include "../../Prefab/StagePrefabs/StagePrefabs.h"
#include "../../Utility/DiagnosticRun/DiagnosticRun.h"
#include "../../Core/GamePause.h"

namespace Game {
	namespace Scene {
		namespace {
			using Engine::GameObject;
			using Engine::Component::Transform;
			using Game::Map::MapObjectRecord;
			namespace Kind = Game::Prefab::Kind;

			//! 施設の環境音（ElevenLabsのループで作った20秒の音）。
			constexpr const char* AmbienceSoundPath = "Assets/Sounds/Ambience_Facility.wav";
			//! 施設の環境音を鳴らす大きさ（0～1。これに設定画面の環境音の音量が掛かる）。
			//! @detail 足音や銃声の邪魔にならないよう、控えめにする（0.6 だとうるさかったので、0.4 を経て 0.1 へ下げた）。
			constexpr float AmbienceVolume = 0.1f;
		}

		//----------------------------------------------------------------------------
		//! 種類SceneType::GameのSceneとして作る。
		//----------------------------------------------------------------------------
		GameScene::GameScene() noexcept
			: DocumentScene(SceneType::Game)
		{
		}

		//----------------------------------------------------------------------------
		//! 使うマップを選ぶ。
		//! @detail 自己検証（Debugビルド）なら検証用の部屋、それ以外はステージ。
		//----------------------------------------------------------------------------
		const char* GameScene::SelectMap() const
		{
			// 自己検証は、配置を決めてある検証用の部屋（読み取り専用）で行う。それ以外はステージで遊ぶ。
#ifdef _DEBUG
			if (Game::Component::SelfTest::IsRequested()) {
				return Map::MapList::TestRoom;
			}
#endif
			return Map::MapList::Stage01;
		}

		//----------------------------------------------------------------------------
		//! マップの物を作ってつなぐ。
		//! @detail Player・カメラ → 床・壁・柱 → 目標地点・箱・小物 → 隠れ場所・照明・プローブ → Enemy → 進行 →
		//! 名前の無い物（ミニマップ・ギズモ・粒子・設定画面・環境音）→ 確認 の順に作り、最後に経路探索のメッシュを組み立てる。
		//! カメラ・Player・目標地点・進行が1つずつ揃っていなければ、何も置かない。
		//----------------------------------------------------------------------------
		void GameScene::OnBuild()
		{
			// 前のSceneの物音・Enemyの声・飛んでいる粒子と経路探索のメッシュを持ち越さない。
			Engine::Manager::EffectManager::Instance().ClearLoose();
			Game::Manager::FlashLightManager::Instance().Clear();
			Game::Manager::NoiseManager::Instance().Clear();
			Game::Manager::CalloutManager::Instance().Clear();
			Game::Manager::NavigationManager::Instance().Clear();

			// 遊べる形に必要な物（カメラ・Player・目標地点・進行が1つずつ）が揃っていなければ、何も置かない。
			const std::vector<MapObjectRecord>& records = GetRecords();
			const MapObjectRecord* cameraRecord = Map::FindSingleRecord(records, Kind::Camera);
			const MapObjectRecord* playerRecord = Map::FindSingleRecord(records, Kind::Player);
			if (!cameraRecord || !playerRecord ||
				!Map::FindSingleRecord(records, Kind::Goal) || !Map::FindSingleRecord(records, Kind::StageFlow)) {
				const std::string reason = std::string(SelectMap()) + " に、カメラ・主人公・目標地点・進行が1つずつ揃っていません。";
				Engine::LogError(reason + "何も置きません。");
				// 診断を頼まれていれば、普通のゲームとして動き続けないよう「始められない」と書いて閉じる。
				Game::Utility::DiagnosticRun::Abort(reason);
				return;
			}

			// Playerとカメラ（カメラが先に作られ、先に更新される）。開始位置はマップのPlayerの位置。
			// 組み立て方のコードの値が初期値で、Spawnがマップの調整値と置き方をその上から読み込む。
			// カメラはPlayerの向きを基準に追従の角度を決めるので、Playerを先に読む。カメラの位置は追従が決める。
			Prefab::PlayerParts parts = Prefab::CreatePlayer(Map::ReadRecordPosition(*playerRecord));
			m_player = Spawn(std::move(parts.Player), *playerRecord);
			parts.Camera->SetTransformDerived(true);
			m_camera = Spawn(std::move(parts.Camera), *cameraRecord);

			StageParts stage;
			// 床・壁・柱。
			stage.Floors = SpawnEach(Kind::Floor, [](const MapObjectRecord&) { return Prefab::CreateFloor(); });
			SpawnEach(Kind::Wall, [](const MapObjectRecord& record) {
				return Prefab::CreateWall(Map::ReadRecordFlag(record, "window"));
			});
			SpawnEach(Kind::Pillar, [](const MapObjectRecord&) { return Prefab::CreatePillar(); });

			// 目標地点の見た目と、物陰の箱。クリアの判定に使う目標地点の中心と大きさは、置いた位置と拡大率から決める
			// （エディタで拡大しても見た目と判定がずれないように。判定は軸に沿った正方形なので、狭い方の辺に合わせる）。
			GameObject* goal = SpawnSingle(Kind::Goal, [](const MapObjectRecord&) { return Prefab::CreateGoalMarker(); });
			const Transform* goalTransform = goal->GetComponent<Transform>();
			stage.GoalCenter = goalTransform->GetPosition();
			stage.GoalHalfSize = Prefab::GoalHalfSize * (std::min)(goalTransform->GetScale().x, goalTransform->GetScale().z);
			SpawnEach(Kind::Crate, [](const MapObjectRecord&) { return Prefab::CreateCrate(); });
			// 小物（樽・端末・ケーブルなど）。表にある種類を、同じ作り方で置く。
			for (const Prefab::PropDefinition& definition : Prefab::GetPropDefinitions()) {
				SpawnEach(definition.Kind, [&](const MapObjectRecord&) { return Prefab::CreateProp(definition); });
			}

			// 隠れ場所を置き、Playerが出入りできるよう登録する。
			auto* playerHiding = m_player->GetComponent<Game::Component::PlayerHiding>();
			for (GameObject* locker : SpawnEach(Kind::Locker, [](const MapObjectRecord&) { return Prefab::CreateHidingSpot(); })) {
				auto* spot = locker->GetComponent<Game::Component::HidingSpot>();
				playerHiding->AddHidingSpot(spot);
				stage.HidingSpots.push_back(spot);
			}
			SpawnEach(Kind::Light, [](const MapObjectRecord&) { return Prefab::CreateLight(); });
			SpawnEach(Kind::Lamp, [](const MapObjectRecord&) { return Prefab::CreateLamp(); });
			SpawnEach(Kind::ReflectionProbe, [](const MapObjectRecord&) { return Prefab::CreateReflectionProbe(); });

			// Enemyを置く。巡回路は壁を避け、開始直後にPlayerが視界へ入らない向きから歩き出す（--stagecheckで確かめる）。
			Transform* playerTransform = m_player->GetComponent<Transform>();
			auto* playerController = m_player->GetComponent<Game::Component::PlayerController>();
			stage.Enemies = SpawnEach(Kind::Enemy, [&](const MapObjectRecord& record) {
				return Prefab::CreateEnemy(Map::ReadRecordWaypoints(record), playerTransform, playerController, playerHiding,
					m_player->GetComponent<Game::Component::PlayerHealth>(), m_camera->GetComponent<Game::Component::PlayerCamera>());
			});
			std::vector<Game::Component::EnemyController*> enemyControllers;
			for (GameObject* enemy : stage.Enemies) {
				enemyControllers.push_back(enemy->GetComponent<Game::Component::EnemyController>());
				// 隠れる瞬間を見ているかを、Enemyごとの視界で調べる。
				playerHiding->AddWatcher(enemy->GetComponent<Game::Component::EnemyVision>());
			}
			// 声で名乗る番号を、置いた順に1から振る（自分の声を聞かない・譲る順を決める）。
			for (std::size_t index = 0; index < enemyControllers.size(); ++index) {
				enemyControllers[index]->SetCalloutId(static_cast<std::uint32_t>(index + 1));
			}
			// 眠っている仲間に気づけるよう、Enemyどうしを互いに登録する。
			for (Game::Component::EnemyController* watcher : enemyControllers) {
				for (Game::Component::EnemyController* ally : enemyControllers) {
					if (watcher != ally) {
						watcher->AddAlly(ally);
					}
				}
			}

			// ステージの決着と結果表示・リトライ。PlayerとEnemyのLateUpdateの後で判定するため、それらの後に作る。
			GameObject* flow = SpawnSingle(Kind::StageFlow, [&](const MapObjectRecord&) {
				return Prefab::CreateStageFlow(
					playerTransform, playerController, playerHiding, m_player->GetComponent<Game::Component::PlayerHealth>(),
					stage.GoalCenter, stage.GoalHalfSize, enemyControllers);
			});
			stage.Flow = flow->GetComponent<Game::Component::StageFlow>();

			// 画面左上のミニマップ。名前と種類を付けないので、保存もヒエラルキーへの表示もしない。
			{
				std::vector<const Game::Component::EnemyFootsteps*> footsteps;
				for (GameObject* enemy : stage.Enemies) {
					footsteps.push_back(enemy->GetComponent<Game::Component::EnemyFootsteps>());
				}
				auto minimap = std::make_unique<GameObject>();
				minimap->AddComponent<Game::Component::Minimap>(playerTransform, m_camera->GetComponent<Game::Component::PlayerCamera>(),
					stage.Flow, stage.GoalCenter, std::move(footsteps));
				Own(std::move(minimap));
			}

			// 経路探索のメッシュを、エディタのギズモで描く物。名前と種類を付けないので、保存もヒエラルキーへの表示もしない。
			{
				auto gizmo = std::make_unique<GameObject>();
				gizmo->AddComponent<Game::Component::NavMeshGizmo>();
				Own(std::move(gizmo));
			}
			// 持ち主の居ない粒子（火花・弾の筋）を描く物。名前と種類を付けないので、保存もヒエラルキーへの表示もしない。
			{
				auto effects = std::make_unique<GameObject>();
				effects->AddComponent<Engine::Component::LooseEffectLayer>();
				Own(std::move(effects));
			}
			// ゲーム中の設定画面（ESC）。名前と種類を付けないので、保存もヒエラルキーへの表示もしない。Updateから毎フレーム先に動かす。
			{
				auto pause = std::make_unique<GameObject>();
				m_pauseMenu = pause->AddComponent<Game::Component::PauseMenu>();
				Own(std::move(pause));
			}
			// 施設の環境音。Sceneにいる間ずっと繰り返し、抜ける時に止める。名前と種類を付けないので、保存もヒエラルキーへの表示もしない。
			{
				auto ambience = std::make_unique<GameObject>();
				ambience->AddComponent<Game::Component::StageAmbience>(AmbienceSoundPath, AmbienceVolume);
				Own(std::move(ambience));
			}

			InstallDiagnostics(stage);

			// 置いた物（診断が置く物も含む）が全部そろってから、Enemyが経路を引くメッシュを組み立てる。
			Game::Manager::NavigationManager::Instance().Build();
		}

		//----------------------------------------------------------------------------
		//! 物音を、出たフレームと次のフレームだけ聞こえるよう片付けてから、全GameObjectを更新する。
		//! @detail ゲーム中の設定画面（ESC）は先に動かし、一時停止している間は、ほかの物を更新しない。
		//! Enemyの声と一瞬の明かり（銃口の閃光）の時間も、ここで進める。
		//----------------------------------------------------------------------------
		void GameScene::Update(float deltaTime)
		{
			// ゲーム中の設定画面（ESC）。止めている間も動かし、止めている間はほかの物を更新しない。
			if (m_pauseMenu) {
				m_pauseMenu->Tick(deltaTime);
			}
			if (GamePause::IsPaused()) {
				return;
			}
			// 物音は出たフレームと次のフレームだけ聞こえる。Componentが出す前に、古い物音を片付ける。
			Game::Manager::NoiseManager::Instance().BeginFrame();
			// Enemyの声の時刻を進め、届く時刻になった声を、このフレームに聞ける声へ移す。
			Game::Manager::CalloutManager::Instance().BeginFrame(deltaTime);
			// 一瞬の明かり（銃口の閃光）の時間を進め、切れた物を消す。
			Game::Manager::FlashLightManager::Instance().Update(deltaTime);
			DocumentScene::Update(deltaTime);
		}

		//----------------------------------------------------------------------------
		//! エディタへ登録するかを返す。
		//! @detail 組み立てられて（Playerがいて）、確認を置いていない時だけ登録する。
		//----------------------------------------------------------------------------
		bool GameScene::ShouldRegisterEditor() const
		{
			// 自己検証・ステージの検査・性能の計測の間は、決まった配置と操作で測るので登録しない
			// （F1を押しても編集モードに入らない）。組み立てられなかった時も登録しない。
			return m_player && !m_diagnostics;
		}

		//----------------------------------------------------------------------------
		//! 種類ごとの調整値（Prefabs.json）を、作った物へ読み込むかを返す。
		//! @detail 自己検証（Debugビルド）の時だけ読み込まない。
		//----------------------------------------------------------------------------
		bool GameScene::ShouldApplySavedKindValues() const
		{
			// 自己検証は、コードの初期値で動かす。調整値（Prefabs.json）はエディタで頻繁に変えるので、
			// それに左右されず、いつも同じ条件で「仕組みが壊れていないか」を確かめる。
#ifdef _DEBUG
			if (Game::Component::SelfTest::IsRequested()) {
				return false;
			}
#endif
			return true;
		}

		//----------------------------------------------------------------------------
		//! エディタから足せる種類（ほかの物とつなぐ必要が無いか、つなぎ方が決まっている物）を返す。
		//! @detail 照明・反射のプローブ・箱・隠れ場所・壁・柱・床と、小物の表にある全部の種類。
		//----------------------------------------------------------------------------
		std::vector<std::string> GameScene::GetSpawnableKinds() const
		{
			std::vector<std::string> kinds = { Kind::Lamp, Kind::ReflectionProbe, Kind::Crate, Kind::Locker, Kind::Wall, Kind::Pillar, Kind::Floor };
			for (const Prefab::PropDefinition& definition : Prefab::GetPropDefinitions()) {
				kinds.emplace_back(definition.Kind);
			}
			return kinds;
		}

		//----------------------------------------------------------------------------
		//! 足す位置の高さを、種類に合わせて直す。
		//----------------------------------------------------------------------------
		Engine::Vector3 GameScene::AdjustAddPosition(std::string_view kind, const Engine::Vector3& position) const
		{
			// 照明は壁の上の縁あたりの高さ、反射のプローブは人の目の高さ（部屋の真ん中あたり）、
			// 床は厚みの分だけ下（上面がY=0になる）、ほかは床の上。
			constexpr float LampHeight = 170.0f;
			constexpr float ProbeHeight = 90.0f;
			Engine::Vector3 adjusted(position.x, 0.0f, position.z);
			if (kind == Kind::Lamp) {
				adjusted.y = LampHeight;
			}
			else if (kind == Kind::ReflectionProbe) {
				adjusted.y = ProbeHeight;
			}
			else if (kind == Kind::Floor) {
				adjusted.y = -Prefab::FloorThickness;
			}
			return adjusted;
		}

		//----------------------------------------------------------------------------
		//! エディタで足した記録の物を、今のSceneへ作る。
		//----------------------------------------------------------------------------
		Engine::GameObject* GameScene::SpawnAddedRecord(const MapObjectRecord& record)
		{
			// OnBuildと同じ作り方で1つ作る。
			// Player・Enemy・進行など、ほかの物とのつなぎを組み直す必要がある種類は足せない。
			if (record.Kind == Kind::Lamp) {
				return Spawn(Prefab::CreateLamp(), record);
			}
			if (record.Kind == Kind::ReflectionProbe) {
				return Spawn(Prefab::CreateReflectionProbe(), record);
			}
			if (record.Kind == Kind::Crate) {
				return Spawn(Prefab::CreateCrate(), record);
			}
			if (record.Kind == Kind::Wall) {
				return Spawn(Prefab::CreateWall(Map::ReadRecordFlag(record, "window")), record);
			}
			if (record.Kind == Kind::Pillar) {
				return Spawn(Prefab::CreatePillar(), record);
			}
			if (record.Kind == Kind::Floor) {
				return Spawn(Prefab::CreateFloor(), record);
			}
			if (const Prefab::PropDefinition* definition = Prefab::FindPropDefinition(record.Kind)) {
				return Spawn(Prefab::CreateProp(*definition), record);
			}
			if (record.Kind == Kind::Locker && m_player) {
				// 隠れ場所は、Playerが出入りできるよう登録する（OnBuildと同じ）。
				GameObject* locker = Spawn(Prefab::CreateHidingSpot(), record);
				if (auto* playerHiding = m_player->GetComponent<Game::Component::PlayerHiding>()) {
					playerHiding->AddHidingSpot(locker->GetComponent<Game::Component::HidingSpot>());
				}
				return locker;
			}
			return nullptr;
		}

		//----------------------------------------------------------------------------
		//! カメラ・Player・確認・設定画面への参照を手放し、物音・Enemyの声・経路探索のメッシュ・持ち主の居ない粒子・一瞬の明かりを片付ける。
		//----------------------------------------------------------------------------
		void GameScene::OnDestroyed()
		{
			m_camera = nullptr;
			m_player = nullptr;
			m_diagnostics = nullptr;
			m_pauseMenu = nullptr;
			Game::Manager::NoiseManager::Instance().Clear();
			Game::Manager::CalloutManager::Instance().Clear();
			Game::Manager::NavigationManager::Instance().Clear();
			Engine::Manager::EffectManager::Instance().ClearLoose();
			Game::Manager::FlashLightManager::Instance().Clear();
		}
	} // namespace Scene
} // namespace Game
