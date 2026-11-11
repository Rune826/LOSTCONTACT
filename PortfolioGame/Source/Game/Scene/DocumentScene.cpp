#include "DocumentScene.h"

#include <set>

#include "../Manager/SceneManager/SceneManager.h"
#include "../Map/GameMap.h"
#include "../Map/GameMapStore.h"
#include "../Prefab/PrefabKind.h"
#include "../Prefab/PrefabValues.h"
#include "../../Engine/Editor/JsonPropertyVisitor.h"
#include "../../Engine/Manager/GameObjectManager/GameObjectManager.h"
#include "../../Engine/Utility/Debug.h"

namespace Game {
	namespace Scene {
		namespace {
			using Engine::Editor::Json;
			using Game::Map::MapObjectRecord;

			const std::vector<MapObjectRecord> EmptyRecords;
		}

		DocumentScene::DocumentScene(SceneType type) noexcept
			: m_type(type)
		{
		}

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

		void DocumentScene::Update(float deltaTime)
		{
			Engine::Manager::GameObjectManager::Instance().Update(deltaTime);
		}

		void DocumentScene::Draw()
		{
			// カメラを含む全GameObjectのコンポーネントを描画する。
			Engine::Manager::GameObjectManager::Instance().Draw();
		}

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

		const std::vector<MapObjectRecord>& DocumentScene::GetRecords() const
		{
			return m_map ? m_map->GetObjects() : EmptyRecords;
		}

		Engine::GameObject* DocumentScene::Spawn(std::unique_ptr<Engine::GameObject> object, const MapObjectRecord& record)
		{
			object->SetName(record.Name);
			object->SetKind(record.Kind);
			if (ShouldApplySavedKindValues()) {
				const Json& kindValues = Prefab::PrefabValues::Instance().GetKindValues();
				const auto kind = kindValues.find(record.Kind);
				if (kind != kindValues.end()) {
					Engine::Editor::ReadObjectValues(*object, *kind, Engine::Editor::PropertyScopeFilter::KindOnly);
				}
			}
			Engine::Editor::ReadObjectValues(*object, record.Values, Engine::Editor::PropertyScopeFilter::InstanceOnly);
			return Own(std::move(object));
		}

		Engine::GameObject* DocumentScene::Own(std::unique_ptr<Engine::GameObject> object)
		{
			m_objects.push_back(std::move(object));
			return m_objects.back().get();
		}

		void DocumentScene::ForEachOwnedObject(const std::function<void(Engine::GameObject&)>& function)
		{
			for (const auto& object : m_objects) {
				function(*object);
			}
		}

		const char* DocumentScene::GetKindLabel(std::string_view kind) const
		{
			return Prefab::GetKindDisplayLabel(kind);
		}

		bool DocumentScene::CanEdit() const
		{
			return m_map && !m_map->IsReadOnly();
		}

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
				Json values = Engine::Editor::WriteObjectValues(object, Engine::Editor::PropertyScopeFilter::KindOnly);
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
			const Json instanceValues = Engine::Editor::WriteObjectValues(object, Engine::Editor::PropertyScopeFilter::InstanceOnly);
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

		bool DocumentScene::HasPlayDrift(Engine::GameObject& object)
		{
			MapObjectRecord* record = FindRecord(object.GetName());
			if (!record || !record->Values.is_object()) {
				return false;
			}
			// マップにある値のうち、今の値と違う物があれば、プレイ中に動いている。
			const Json instanceValues = Engine::Editor::WriteObjectValues(object, Engine::Editor::PropertyScopeFilter::InstanceOnly);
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

		void DocumentScene::RequestRebuild()
		{
			// リトライと同じ経路。次のフレームの冒頭で、このSceneを終了してマップから作り直す。
			Game::Manager::SceneManager::Instance().ChangeScene(m_type);
		}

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

		bool DocumentScene::HasUnsavedChanges() const
		{
			return (m_map && m_map->IsDirty()) || Prefab::PrefabValues::Instance().IsDirty();
		}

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
						record.Values = Engine::Editor::WriteObjectValues(object, Engine::Editor::PropertyScopeFilter::InstanceOnly);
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
				const Json live = Engine::Editor::WriteObjectValues(object, Engine::Editor::PropertyScopeFilter::KindOnly);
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
