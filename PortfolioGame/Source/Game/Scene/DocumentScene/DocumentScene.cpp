//! @file DocumentScene.cpp
//! @brief DocumentSceneの実装

#include "DocumentScene.h"

#include <algorithm>
#include <cstdio>
#include <set>

#include "../../Manager/SceneManager/SceneManager.h"
#include "../../Map/GameMap/GameMap.h"
#include "../../Map/GameMapStore/GameMapStore.h"
#include "../../Prefab/PrefabKind/PrefabKind.h"
#include "../../Prefab/PrefabValues/PrefabValues.h"
#include "../../../Engine/Reflection/JsonPropertyVisitor/JsonPropertyVisitor.h"
#include "../../../Engine/Manager/GameObjectManager/GameObjectManager.h"
#include "../../../Engine/Utility/Debug/Debug.h"

namespace Game {
	namespace Scene {
		namespace {
			using Engine::Reflection::Json;
			using Game::Map::MapObjectRecord;

			//! マップが無い時にGetRecordsが返す、空の一覧。
			const std::vector<MapObjectRecord> EmptyRecords;
		}

		//----------------------------------------------------------------------------
		//! 自分の種類を受け取って作る。
		//----------------------------------------------------------------------------
		DocumentScene::DocumentScene(SceneType type) noexcept
			: m_type(type)
		{
		}

		//----------------------------------------------------------------------------
		//! マップを読む → OnBuild → （Debugで、登録すべきなら）エディタへ登録。
		//! @detail 種類ごとの調整値（PrefabValues）も読む。知らない種類の物があれば、エラーで知らせる（その物は作れない）。
		//----------------------------------------------------------------------------
		void DocumentScene::Init()
		{
			m_map = &Map::GameMapStore::Instance().Get(SelectMap());
			m_map->EnsureLoaded();
			Prefab::PrefabValues::Instance().EnsureLoaded();
			// 知らない種類は作れない。マップの書き間違いに気づけるよう知らせる。
			for (const MapObjectRecord& record : m_map->GetObjects()) {
				if (!Prefab::IsKnownKind(record.Kind)) {
					Engine::LogError("知らない種類の物は作れません: " + record.Name + "（" + record.Kind + "）");
				}
			}

			OnBuild();

#ifdef _DEBUG
			if (ShouldRegisterEditor()) {
				Engine::Editor::SceneEditor::Instance().SetHost(this);
			}
#endif
		}

		//----------------------------------------------------------------------------
		//! 全GameObjectを更新する（衝突とLateUpdateはGame全体側で後から行う）。
		//----------------------------------------------------------------------------
		void DocumentScene::Update(float deltaTime)
		{
			Engine::Manager::GameObjectManager::Instance().Update(deltaTime);
		}

		//----------------------------------------------------------------------------
		//! 全GameObjectを描く。
		//----------------------------------------------------------------------------
		void DocumentScene::Draw()
		{
			// カメラを含む全GameObjectのコンポーネントを描画する。
			Engine::Manager::GameObjectManager::Instance().Draw();
		}

		//----------------------------------------------------------------------------
		//! エディタの登録を外す → 所有物を作った逆順に破棄 → Managerの一覧を空にする → OnDestroyed。
		//! @detail 後から作った物ほど先に作った物を参照するので、逆順なら参照元が先に消える。
		//----------------------------------------------------------------------------
		void DocumentScene::Uninit()
		{
#ifdef _DEBUG
			// 破棄するGameObjectをエディタが触らないよう、先に登録を外す（登録もDebugビルドだけ）。
			Engine::Editor::SceneEditor::Instance().SetHost(nullptr);
#endif

			// 作った逆順に破棄する（clearは要素を壊す順番を決めていないので、後ろから1つずつ外す）。
			while (!m_objects.empty()) {
				m_objects.pop_back();
			}
			m_map = nullptr;

			// 所有Object破棄後、Manager側に残る非所有一覧も空にする。
			Engine::Manager::GameObjectManager::Instance().ClearGameObjects();
			OnDestroyed();
		}

		//----------------------------------------------------------------------------
		//! 今のマップの置いてある物の一覧を返す（Init〜Uninitの間）。
		//----------------------------------------------------------------------------
		const std::vector<MapObjectRecord>& DocumentScene::GetRecords() const
		{
			return m_map ? m_map->GetObjects() : EmptyRecords;
		}

		//----------------------------------------------------------------------------
		//! 作った物へ名前と種類を付け、調整値と1体ごとの値を読み込み、所有する。
		//! @detail 種類ごとの調整値（ShouldApplySavedKindValuesがtrueの時）、1体ごとの値の順に読み込む。
		//----------------------------------------------------------------------------
		Engine::GameObject* DocumentScene::Spawn(std::unique_ptr<Engine::GameObject> object, const MapObjectRecord& record)
		{
			object->SetName(record.Name);
			object->SetKind(record.Kind);
			if (ShouldApplySavedKindValues()) {
				const Json& kindValues = Prefab::PrefabValues::Instance().GetKindValues();
				const auto kind = kindValues.find(record.Kind);
				if (kind != kindValues.end()) {
					Engine::Reflection::ReadObjectValues(*object, *kind, Engine::Reflection::PropertyScopeFilter::KindOnly);
				}
			}
			Engine::Reflection::ReadObjectValues(*object, record.Values, Engine::Reflection::PropertyScopeFilter::InstanceOnly);
			return Own(std::move(object));
		}

		//----------------------------------------------------------------------------
		//! マップに無い物（自己検証用の箱など）を所有する。
		//! @detail 作った順の一覧の最後へ足すので、Uninitでは先に作った物より先に破棄する。
		//----------------------------------------------------------------------------
		Engine::GameObject* DocumentScene::Own(std::unique_ptr<Engine::GameObject> object)
		{
			m_objects.push_back(std::move(object));
			return m_objects.back().get();
		}

		//----------------------------------------------------------------------------
		//! 所有する全GameObjectを、作った順に回る。
		//----------------------------------------------------------------------------
		void DocumentScene::ForEachOwnedObject(const std::function<void(Engine::GameObject&)>& function)
		{
			for (const auto& object : m_objects) {
				function(*object);
			}
		}

		//----------------------------------------------------------------------------
		//! ヒエラルキーの見出しに出す、種類の表示名を返す。
		//----------------------------------------------------------------------------
		const char* DocumentScene::GetKindLabel(std::string_view kind) const
		{
			return Prefab::GetKindDisplayLabel(kind);
		}

		//----------------------------------------------------------------------------
		//! 「足す」の一覧で、この種類をまとめる見出しを返す。
		//! @detail 小物の種類は「小物」の見出しにまとめ、ほかは見出し無し（空）にする。
		//----------------------------------------------------------------------------
		const char* DocumentScene::GetKindGroup(std::string_view kind) const
		{
			// 小物は種類が多いので、「足す」の一覧では1つの見出しにまとめる。
			return Prefab::FindPropDefinition(kind) ? Prefab::PropGroupLabel : "";
		}

		//----------------------------------------------------------------------------
		//! 編集できるSceneかを返す。
		//! @detail マップを読んであり、読み取り専用（自己検証用の部屋）でない時だけ編集できる。
		//----------------------------------------------------------------------------
		bool DocumentScene::CanEdit() const
		{
			return m_map && !m_map->IsReadOnly();
		}

		//----------------------------------------------------------------------------
		//! マップの中の、この名前の物の記録を探す。
		//----------------------------------------------------------------------------
		Map::MapObjectRecord* DocumentScene::FindRecord(const std::string& name)
		{
			if (!m_map || name.empty()) {
				return nullptr;
			}
			for (MapObjectRecord& record : m_map->GetObjects()) {
				if (record.Name == name) {
					return &record;
				}
			}
			return nullptr;
		}

		//----------------------------------------------------------------------------
		//! 種類ごとの調整値を、今のシーンから調整値（PrefabValues）へ写す。
		//! @detail 種類ごとに最初の1体から取る。名前と種類の無い物は写さない。
		//! 写して中身が変わった時は、未保存の印を付ける（ファイルへはSaveSceneで書く）。
		//----------------------------------------------------------------------------
		bool DocumentScene::CaptureKindValues()
		{
			// 読み取り専用のマップ（検証用の部屋）は、書き戻さない。
			if (!CanEdit()) {
				return false;
			}
			Prefab::PrefabValues& prefabValues = Prefab::PrefabValues::Instance();
			Json& kindValues = prefabValues.GetKindValues();
			std::set<std::string> capturedKinds;
			bool hasChanged = false;
			ForEachOwnedObject([&](Engine::GameObject& object) {
				// 名前と種類の無い物（自己検証用の箱など）は保存しない。
				if (object.GetName().empty() || object.GetKind().empty()) {
					return;
				}
				// 種類ごとの調整値は全個体で同じなので、最初の1体から取る。
				if (!capturedKinds.insert(object.GetKind()).second) {
					return;
				}
				Json values = Engine::Reflection::WriteObjectValues(object, Engine::Reflection::PropertyScopeFilter::KindOnly);
				if (!values.empty()) {
					Json& stored = kindValues[object.GetKind()];
					if (stored != values) {
						stored = std::move(values);
						hasChanged = true;
					}
				}
			});
			// 写して中身が変わった時は、ファイルと違うので未保存の印を付ける（黙って書き換えない）。
			if (hasChanged) {
				prefabValues.MarkDirty();
			}
			return hasChanged;
		}

		//----------------------------------------------------------------------------
		//! エディタの1回の操作で変わった値を、マップと調整値へ写す。
		//! @detail 種類ごとの調整値は、CaptureKindValuesでそのまま写す。
		//! 1体ごとの置き方（Transform・巡回路）は、変える前の値がマップの値と同じだった値だけを写す
		//! （プレイ中に動いた位置を、最初の配置にしない）。
		//----------------------------------------------------------------------------
		Engine::Editor::ISceneEditorHost::EditCapture DocumentScene::CaptureEdit(
			Engine::GameObject& object, const Json& before, const Json& after)
		{
			EditCapture capture;
			if (!CanEdit()) {
				return capture;
			}
			capture.HasChanged = CaptureKindValues();

			// 1体ごとの置き方。今の物が持つ値（どのキーが1体ごとの値か）を基に、この操作で変わった値を1つずつ見る。
			MapObjectRecord* record = FindRecord(object.GetName());
			if (!record) {
				return capture;
			}
			const auto findValue = [](const Json& values, const std::string& component, const std::string& key) -> const Json* {
				if (!values.is_object()) {
					return nullptr;
				}
				const auto foundComponent = values.find(component);
				if (foundComponent == values.end() || !foundComponent->is_object()) {
					return nullptr;
				}
				const auto foundKey = foundComponent->find(key);
				return foundKey == foundComponent->end() ? nullptr : &*foundKey;
			};
			const Json instanceValues = Engine::Reflection::WriteObjectValues(object, Engine::Reflection::PropertyScopeFilter::InstanceOnly);
			bool hasInstanceChanged = false;
			for (auto component = instanceValues.begin(); component != instanceValues.end(); ++component) {
				if (!component.value().is_object()) {
					continue;
				}
				for (auto item = component.value().begin(); item != component.value().end(); ++item) {
					const Json* valueBefore = findValue(before, component.key(), item.key());
					const Json* valueAfter = findValue(after, component.key(), item.key());
					if (!valueBefore || !valueAfter || *valueBefore == *valueAfter) {
						continue;
					}
					// 変える前の値がマップの値と同じなら、マップの値を編集したことになる。違っていれば、プレイ中に動いた値を
					// その場で動かしただけなので、マップ（最初の配置）は変えない。マップに値が無い時は、書き足す。
					const Json* saved = findValue(record->Values, component.key(), item.key());
					if (saved && *saved != *valueBefore) {
						capture.HasSkipped = true;
						continue;
					}
					record->Values[component.key()][item.key()] = *valueAfter;
					hasInstanceChanged = true;
				}
			}
			if (hasInstanceChanged) {
				m_map->MarkDirty();
				capture.HasChanged = true;
			}
			return capture;
		}

		//----------------------------------------------------------------------------
		//! 物の今の置き方が、マップ（最初の配置）と違うかを返す。
		//! @detail マップに記録が無い物は、違わない扱い。
		//----------------------------------------------------------------------------
		bool DocumentScene::HasPlayDrift(Engine::GameObject& object)
		{
			MapObjectRecord* record = FindRecord(object.GetName());
			if (!record || !record->Values.is_object()) {
				return false;
			}
			// マップにある値のうち、今の値と違う物があれば、プレイ中に動いている。
			const Json instanceValues = Engine::Reflection::WriteObjectValues(object, Engine::Reflection::PropertyScopeFilter::InstanceOnly);
			for (auto component = instanceValues.begin(); component != instanceValues.end(); ++component) {
				const auto savedComponent = record->Values.find(component.key());
				if (!component.value().is_object() || savedComponent == record->Values.end() || !savedComponent->is_object()) {
					continue;
				}
				for (auto item = component.value().begin(); item != component.value().end(); ++item) {
					const auto saved = savedComponent->find(item.key());
					if (saved != savedComponent->end() && *saved != item.value()) {
						return true;
					}
				}
			}
			return false;
		}

		// -----------------------------------------------------------------------------
		// エディタから物を足す・複製する・消す
		// -----------------------------------------------------------------------------

		//----------------------------------------------------------------------------
		//! エディタから足せる・消せる種類を返す。読み取り専用のマップでは空。
		//----------------------------------------------------------------------------
		std::vector<std::string> DocumentScene::GetAddableKinds() const
		{
			return CanEdit() ? GetSpawnableKinds() : std::vector<std::string>();
		}

		//----------------------------------------------------------------------------
		//! 種類kindの新しい物の名前を作る。
		//! @detail 名前はマップの中で重ならないようにする。ほかの種類の名前と重なる時は、番号を進める。
		//----------------------------------------------------------------------------
		std::string DocumentScene::MakeNewName(std::string_view kind) const
		{
			// 同じ種類の今ある名前から、「_数字」の前の部分と、一番大きい番号を拾う。
			std::string prefix;
			int maximum = 0;
			for (const MapObjectRecord& record : m_map->GetObjects()) {
				if (record.Kind != kind) {
					continue;
				}
				const std::size_t underscore = record.Name.rfind('_');
				if (underscore == std::string::npos || underscore + 1 >= record.Name.size() ||
					!std::all_of(record.Name.begin() + static_cast<std::ptrdiff_t>(underscore) + 1, record.Name.end(),
						[](char character) { return character >= '0' && character <= '9'; })) {
					continue;
				}
				if (prefix.empty()) {
					prefix = record.Name.substr(0, underscore);
				}
				if (record.Name.compare(0, underscore, prefix) == 0 && record.Name.size() - underscore - 1 <= 6) {
					maximum = (std::max)(maximum, std::stoi(record.Name.substr(underscore + 1)));
				}
			}
			if (prefix.empty()) {
				prefix = Prefab::GetKindDisplayLabel(kind);
			}
			// 名前はマップの中で重ならないこと。ほかの種類と重なる時は、番号を進める。
			for (int number = maximum + 1; ; ++number) {
				char suffix[16];
				std::snprintf(suffix, sizeof(suffix), "_%03d", number);
				std::string name = prefix + suffix;
				const bool isUsed = std::any_of(m_map->GetObjects().begin(), m_map->GetObjects().end(),
					[&](const MapObjectRecord& record) { return record.Name == name; });
				if (!isUsed) {
					return name;
				}
			}
		}

		//----------------------------------------------------------------------------
		//! 記録をマップへ足し（同じ種類の最後の記録の後ろ）、その物を作る。
		//! @detail 作れたら、1体ごとの値を記録へ書き戻し、マップに未保存の印を付けて名前を返す。
		//! 作れなかった記録は残さず、エラーを出す。
		//----------------------------------------------------------------------------
		std::string DocumentScene::AddRecordAndSpawn(MapObjectRecord record)
		{
			std::vector<MapObjectRecord>& records = m_map->GetObjects();
			// 同じ種類の最後の記録の後ろへ入れる（ファイルの中で種類ごとにまとまる）。無ければ末尾。
			std::size_t index = records.size();
			for (std::size_t position = records.size(); position > 0; --position) {
				if (records[position - 1].Kind == record.Kind) {
					index = position;
					break;
				}
			}
			const std::string name = record.Name;
			records.insert(records.begin() + static_cast<std::ptrdiff_t>(index), std::move(record));
			Engine::GameObject* object = SpawnAddedRecord(records[index]);
			if (!object) {
				// 作れなかった記録は残さない。
				records.erase(records.begin() + static_cast<std::ptrdiff_t>(index));
				Engine::LogError("この種類の物は、エディタから足せません: " + name);
				return {};
			}
			// 作った物の1体ごとの値（位置・回転・拡大率など）を全部、記録へ書いておく（保存の往復で値が増減しないように）。
			records[index].Values =
				Engine::Reflection::WriteObjectValues(*object, Engine::Reflection::PropertyScopeFilter::InstanceOnly);
			m_map->MarkDirty();
			return name;
		}

		//----------------------------------------------------------------------------
		//! 種類kindの物を1つ、マップへ記録を足してその場で作る（SpawnAddedRecord）。
		//! @detail 足せる種類（GetAddableKinds）でなければ何もしない。位置はAdjustAddPositionで種類に合わせて直す。
		//----------------------------------------------------------------------------
		std::string DocumentScene::AddObject(std::string_view kind, const Engine::Vector3& position)
		{
			const std::vector<std::string> kinds = GetAddableKinds();
			if (!m_map || std::find(kinds.begin(), kinds.end(), kind) == kinds.end()) {
				return {};
			}
			MapObjectRecord record;
			record.Kind = std::string(kind);
			record.Name = MakeNewName(kind);
			record.Values["Transform"]["position"] = Engine::Reflection::ToJsonArray(AdjustAddPosition(kind, position));
			return AddRecordAndSpawn(std::move(record));
		}

		//----------------------------------------------------------------------------
		//! 物を複製し、マップへ記録を足してその場で作る（SpawnAddedRecord）。
		//! @detail 記録が無い物と、足せる種類（GetAddableKinds）でない物は複製しない。
		//----------------------------------------------------------------------------
		std::string DocumentScene::DuplicateObject(const std::string& name)
		{
			const MapObjectRecord* source = FindRecord(name);
			const std::vector<std::string> kinds = GetAddableKinds();
			if (!source || std::find(kinds.begin(), kinds.end(), source->Kind) == kinds.end()) {
				return {};
			}
			// 種類・組み立て方の値（窓の有無など）・1体ごとの値をそのまま写し、位置だけ横へずらす（重なって選べなくならないように）。
			constexpr float DuplicateOffset = 50.0f;
			MapObjectRecord record = *source;
			record.Name = MakeNewName(record.Kind);
			Engine::Vector3 position = Map::ReadRecordPosition(record);
			position.x += DuplicateOffset;
			record.Values["Transform"]["position"] = Engine::Reflection::ToJsonArray(position);
			return AddRecordAndSpawn(std::move(record));
		}

		//----------------------------------------------------------------------------
		//! その物を消せるかを返す。
		//! @detail 名前があり、足せる種類（GetAddableKinds）の物だけ消せる。
		//----------------------------------------------------------------------------
		bool DocumentScene::CanRemoveObject(const Engine::GameObject& object) const
		{
			const std::vector<std::string> kinds = GetAddableKinds();
			return !object.GetName().empty() && std::find(kinds.begin(), kinds.end(), object.GetKind()) != kinds.end();
		}

		//----------------------------------------------------------------------------
		//! 物をマップの記録から消す。Sceneはエディタが作り直す。
		//! @detail 消したら、マップに未保存の印を付ける。
		//----------------------------------------------------------------------------
		bool DocumentScene::RemoveObject(const std::string& name)
		{
			if (!CanEdit()) {
				return false;
			}
			std::vector<MapObjectRecord>& records = m_map->GetObjects();
			const std::vector<std::string> kinds = GetAddableKinds();
			const auto found = std::find_if(records.begin(), records.end(),
				[&](const MapObjectRecord& record) { return record.Name == name; });
			if (found == records.end() || std::find(kinds.begin(), kinds.end(), found->Kind) == kinds.end()) {
				return false;
			}
			records.erase(found);
			m_map->MarkDirty();
			return true;
		}

		//----------------------------------------------------------------------------
		//! マップからSceneを作り直すよう、SceneManagerへ頼む。
		//----------------------------------------------------------------------------
		void DocumentScene::RequestRebuild()
		{
			// リトライと同じ切り替え口。次のフレームの冒頭で、このSceneを終了してマップから作り直す
			// （エディタの作り直しなので、暗転は挟まない）。
			Game::Manager::SceneManager::Instance().ChangeScene(m_type, Game::Manager::SceneTransition::Immediate);
		}

		//----------------------------------------------------------------------------
		//! マップと種類ごとの調整値を、ファイルへ書く。
		//! @detail どちらかを保存できない時は、エラーを出して両方とも書かない。
		//----------------------------------------------------------------------------
		bool DocumentScene::SaveScene()
		{
			if (!m_map) {
				return false;
			}
			// どちらかを保存できない（読み取り専用・読めていない）時は、片方だけ書いて食い違わないよう両方とも書かない。
			Prefab::PrefabValues& prefabValues = Prefab::PrefabValues::Instance();
			std::string reason;
			if (!m_map->CanSave(reason) || !prefabValues.CanSave(reason)) {
				Engine::LogError(reason);
				return false;
			}
			// 書き込みの途中で片方が失敗しても、もう片方は書く。
			const bool isMapSaved = m_map->Save();
			const bool isPrefabSaved = prefabValues.Save();
			return isMapSaved && isPrefabSaved;
		}

		//----------------------------------------------------------------------------
		//! 保存していない変更を捨てて、マップと種類ごとの調整値をファイルから読み直す。
		//! @detail 両方を読めた時だけ、両方を差し替える。作り直しはRequestRebuildで別に頼む。
		//----------------------------------------------------------------------------
		bool DocumentScene::RevertScene()
		{
			if (!m_map) {
				return false;
			}
			// 両方を読めた時だけ、両方を差し替える（片方だけ戻ると、画面とデータと未保存の印が食い違う）。
			Prefab::PrefabValues& prefabValues = Prefab::PrefabValues::Instance();
			Map::GameMap::Contents contents;
			Json kindValues;
			if (!m_map->ReadFile(contents) || !prefabValues.ReadFile(kindValues)) {
				return false;
			}
			m_map->Replace(std::move(contents));
			prefabValues.Replace(std::move(kindValues));
			return true;
		}

		//----------------------------------------------------------------------------
		//! マップか種類ごとの調整値に、保存していない変更があるかを返す。
		//----------------------------------------------------------------------------
		bool DocumentScene::HasUnsavedChanges() const
		{
			return (m_map && m_map->IsDirty()) || Prefab::PrefabValues::Instance().IsDirty();
		}

		//----------------------------------------------------------------------------
		//! 読み込んだマップと、今のシーンから書き出した内容が同じかを確かめる（`--stagecheck` 用）。
		//! @detail 置いてある物の数と、見つかった違い（シーンに無い物の数・変わった調整値の数と最初の1つなど）をdetailへ書く。
		//----------------------------------------------------------------------------
		bool DocumentScene::CheckSavedScene(std::string& detail)
		{
			if (!m_map || m_map->GetObjects().empty()) {
				detail = "マップを読めていない";
				return false;
			}
			const std::vector<MapObjectRecord>& loaded = m_map->GetObjects();
			const Json& kindValues = Prefab::PrefabValues::Instance().GetKindValues();
			// 今のシーンから書き出した一覧が、読み込んだ一覧と1文字も違わないこと（保存するたびに値が揺れない）。
			std::vector<MapObjectRecord> captured = loaded;
			int missing = 0;
			for (MapObjectRecord& record : captured) {
				bool found = false;
				ForEachOwnedObject([&](Engine::GameObject& object) {
					if (!found && object.GetName() == record.Name) {
						record.Values = Engine::Reflection::WriteObjectValues(object, Engine::Reflection::PropertyScopeFilter::InstanceOnly);
						found = true;
					}
				});
				missing += found ? 0 : 1;
			}
			const std::string loadedText = Map::GameMap::DumpObjects(loaded);
			const std::string capturedText = Map::GameMap::DumpObjects(captured);
			// 書き出した文字列を読み直して、もう一度書き出しても同じになること。
			std::vector<MapObjectRecord> reparsed;
			std::string error;
			const bool canReparse = Map::GameMap::ParseObjects(capturedText, reparsed, error) &&
				Map::GameMap::DumpObjects(reparsed) == capturedText;

			// 保存してある調整値が、読み込んだ後のComponentの値と同じこと。
			int changedKindValues = 0;
			std::string firstChanged;
			std::set<std::string> checkedKinds;
			ForEachOwnedObject([&](Engine::GameObject& object) {
				const auto saved = kindValues.find(object.GetKind());
				if (object.GetKind().empty() || saved == kindValues.end() ||
					!checkedKinds.insert(object.GetKind()).second) {
					return;
				}
				const Json live = Engine::Reflection::WriteObjectValues(object, Engine::Reflection::PropertyScopeFilter::KindOnly);
				for (auto component = saved->begin(); component != saved->end(); ++component) {
					if (!component.value().is_object()) {
						continue;
					}
					for (auto item = component.value().begin(); item != component.value().end(); ++item) {
						const auto liveComponent = live.find(component.key());
						if (liveComponent == live.end() || !liveComponent->contains(item.key()) ||
							(*liveComponent)[item.key()] != item.value()) {
							if (changedKindValues == 0) {
								firstChanged = object.GetKind() + "." + component.key() + "." + item.key();
							}
							++changedKindValues;
						}
					}
				}
			});

			const bool passed = missing == 0 && loadedText == capturedText && canReparse && changedKindValues == 0;
			detail = "置いてある物 " + std::to_string(captured.size()) + " 個";
			if (missing > 0) {
				detail += "、シーンに無い物 " + std::to_string(missing) + " 個";
			}
			if (loadedText != capturedText) {
				detail += "、書き出すと一覧が変わる";
			}
			if (!canReparse) {
				detail += "、書き出した一覧を読み直せない";
			}
			if (changedKindValues > 0) {
				detail += "、読み込み後に変わった調整値 " + std::to_string(changedKindValues) + " 個（" + firstChanged + "）";
			}
			return passed;
		}
	} // namespace Scene
} // namespace Game
