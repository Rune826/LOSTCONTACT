#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "../../Utility/CommonTypes.h"

namespace Engine {
	namespace Navigation {
		class NavMesh;

		// 出入口と部屋の見分け方。値はワールドの単位。
		struct NavMeshRegionSettings {
			float DoorMaxWidth = 130.0f;		// これより広い通り道は出入口にしない（体の半径の分だけ狭く測った幅）
			float ProbeOffset = 60.0f;			// 出入口の前後で、広がっているかを見る距離
			float WidenMin = 60.0f;				// 前か後ろの幅が、これだけ広がっていれば出入口とみなす
			float WallMinLength = 100.0f;		// 通り道の両脇の塞がりが、通り道の向きにこれだけ続けば壁とみなす（柱のそばの隙間を除く）
			float SearchPointSpacing = 200.0f;	// 部屋の中の探す地点どうしを、これだけ離す
			float MinRoomArea = 3000.0f;		// これより狭い部屋（物の脇のくぼみ・出入口のつなぎ目）は、隣の部屋とまとめる
		};

		// ナビゲーションメッシュのマス目から、出入口（狭い通り口）と部屋（出入口で区切られた通れる所）を見分ける。
		// 組み立てた時に1回だけ作る（NavigationManager）。警備兵が「主人公より先に出口へ着けるか」「仲間と違う入口から入るか」
		// 「どこを探すか」を決める材料にする。
		//  1. マスの行（Xの並び）と列（Zの並び）それぞれで、通れるマスの続き（通り道）を調べ、
		//     狭く・両脇の塞がりが壁のように続き・前か後ろへ少し離れると広がる所を、出入口の候補にする
		//  2. 隣り合う行（列）の、ほぼ同じ範囲の候補を1つにまとめ、その真ん中の行を出入口の線にする
		//  3. 出入口の線のマスを渡らずに、通れるマスを塗り広げて部屋の番号を付ける。両側が同じ部屋になる候補
		//     （回り道がある＝区切っていない）は捨てる。狭すぎる部屋は、いちばん狭い出入口を1つ捨てて隣とまとめる。
		//     捨てる物が無くなるまで塗り直す
		//  4. 部屋ごとに、出入口の一覧と、探す地点（メッシュの長方形の中心を広い順に、間隔をあけて選ぶ）を持つ
		// 乱数・ポインターの値の並びは使わず、マスの番号順に調べるので、同じメッシュからは毎回同じ結果になる。
		class NavMeshRegions {
		public:
			struct Doorway {
				Vector3 Center = Vector3::Zero;		// 出入口の線の真ん中（床の高さ）
				Vector3 Normal = Vector3::Zero;		// 線を横切る向き（軸に沿った単位ベクトル。RoomNegative→RoomPositiveの向き）
				Vector3 Start = Vector3::Zero;		// 線の両端（通れる所の端）
				Vector3 End = Vector3::Zero;
				float Width = 0.0f;
				int RoomNegative = -1;
				int RoomPositive = -1;
			};
			struct Room {
				std::size_t CellCount = 0;
				float Area = 0.0f;
				Vector3 Center = Vector3::Zero;		// マスの重心（通れるとは限らない）
				std::vector<int> Doorways;			// この部屋の出入口（番号順）
				std::vector<Vector3> SearchPoints;	// 探す地点（広い所から順）
			};

			void Build(const NavMesh& mesh, const NavMeshRegionSettings& settings);
			void Clear() noexcept;
			bool IsEmpty() const noexcept { return m_rooms.empty(); }

			// 点がある部屋の番号。通れない所・範囲の外は-1（出入口の線の上は、RoomNegativeの側とする）。
			int FindRoom(const Vector3& point) const noexcept;
			const std::vector<Doorway>& GetDoorways() const noexcept { return m_doorways; }
			const std::vector<Room>& GetRooms() const noexcept { return m_rooms; }
			// 出入口の線の候補にした行（列）の数（調査用）。
			std::size_t GetCandidateCount() const noexcept { return m_candidateCount; }

			// マス目を文字で描いた図（#通れない・.通れる・=出入口の線・A〜Z部屋の番号の下1桁を英字で）。調査用。
			std::string DescribeGrid() const;

		private:
			float m_originX = 0.0f;
			float m_originZ = 0.0f;
			float m_cellSize = 1.0f;
			float m_height = 0.0f;
			int m_width = 0;
			int m_depth = 0;
			std::vector<int> m_cellRooms;		// マスごとの部屋の番号。通れないマスは-1
			std::vector<char> m_doorCells;		// 出入口の線のマスか
			std::vector<Doorway> m_doorways;
			std::vector<Room> m_rooms;
			std::size_t m_candidateCount = 0;
		};
	} // namespace Navigation
} // namespace Engine
