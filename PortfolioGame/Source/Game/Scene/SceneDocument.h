#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "../../Engine/Editor/JsonPropertyVisitor.h"
#include "../../Engine/Utility/NonCopyable.h"

namespace Game {
	namespace Scene {
		using Json = Engine::Editor::Json;

		// シーンに置く1体ぶんの保存データ。
		struct SceneObjectRecord {
			std::string Name;				// 1体ごとの名前（「鬼A」「壁_012」）。シーンの中で重ならない。
			std::string Kind;				// 種類（"Wall"、"Enemy"）。どの組み立て方で作るかを決める。
			Json Params = Json::object();	// 組み立て方を決める値（壁の窓の有無など）。作った後は変えられない。
			Json Values = Json::object();	// 1体ごとの値。{ "Transform": { ... }, "EnemyController": { "waypoints": ... } } の形。
		};

		// ステージの保存データ。置いてある物の一覧（Assets/Scenes/Stage.json）と、
		// 種類ごとに共通の調整値（Assets/Scenes/Prefabs.json）を持つ。
		// Sceneを作り直しても残るので、エディタで変えてまだ保存していない内容もここに入っている。
		class StageDocument final : public Engine::NonCopyable {
		public:
			static StageDocument& Instance()
			{
				static StageDocument instance;
				return instance;
			}

			// まだ読んでいなければファイルから読む。物の一覧を読めなかった時はfalse（調整値だけ読めない時は、空のまま続ける）。
			bool EnsureLoaded();
			// 編集中の内容を捨てて、ファイルから読み直す。
			bool Reload();
			// 両方のファイルへ書く。Debugビルドでは、次のビルドのコピーで消えないようソース側のAssetsにも書く。
			bool Save();

			std::vector<SceneObjectRecord>& GetObjects() noexcept { return m_objects; }
			const std::vector<SceneObjectRecord>& GetObjects() const noexcept { return m_objects; }
			// 種類 → { Componentの型名 → { キー → 値 } }。
			Json& GetKindValues() noexcept { return m_kindValues; }
			const Json& GetKindValues() const noexcept { return m_kindValues; }

			// 保存していない変更があるか。
			bool IsDirty() const noexcept { return m_isDirty; }
			void MarkDirty() noexcept { m_isDirty = true; }

			// 最後に保存した先（表示用）と、読み書きに失敗した理由。
			const std::string& GetLastSavedLocation() const noexcept { return m_lastSavedLocation; }
			const std::string& GetLastError() const noexcept { return m_lastError; }

			// 一覧と調整値を、ファイルへ書く時と同じ文字列にする（書いて読み直しても同じになるかの検査に使う）。
			static std::string DumpObjects(const std::vector<SceneObjectRecord>& objects);
			static std::string DumpKindValues(const Json& kindValues);
			// DumpObjectsの文字列から一覧を読む。形が違えばfalseを返し、errorへ理由を入れる。
			static bool ParseObjects(const std::string& text, std::vector<SceneObjectRecord>& objects, std::string& error);

		private:
			StageDocument() = default;

			bool Load();

			std::vector<SceneObjectRecord> m_objects;
			Json m_kindValues = Json::object();
			bool m_isLoaded = false;
			bool m_isDirty = false;
			std::string m_lastSavedLocation;
			std::string m_lastError;
		};
	} // namespace Scene
} // namespace Game
