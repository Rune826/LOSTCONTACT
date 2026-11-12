"""SFのモジュールキット（Quaternius Modular Sci-Fi MegaKit、CC0）から、使う部品だけをゲームへ取り込む。

元のキット（PortfolioGame/AssetSources/Stage/ の下。コミットしない）の FBX フォルダから、下の PIECES に書いた部品を
PortfolioGame/Assets/Stage/SciFiKit/ へ写し、その部品が指している色の画像（BaseColor など）を Textures/ へ写す。
FBX はサブフォルダ（Walls・Platforms など）に分かれているが、取り込み先では1つのフォルダへまとめる
（材質の画像を「モデルと同じフォルダの Textures/」から探すため）。

法線・粗さ（Normal・ORM）・発光（Emissive）の画像は、エンジンがまだ使わないので写さない。使うようになったら COPY_SUFFIXES に足す。

使い方:
    python Tools/import_stage_kit.py
部品を増やす時は PIECES に名前（拡張子なし）を足して、もう一度実行する。
"""

import os
import re
import shutil
import sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SOURCE = os.path.join(REPO, "PortfolioGame", "AssetSources", "Stage", "Modular SciFi MegaKit[Standard]")
TARGET = os.path.join(REPO, "PortfolioGame", "Assets", "Stage", "SciFiKit")

# 取り込む部品（FBX のファイル名から拡張子を除いた名前）。
PIECES = [
    # 床（4×4 の板）
    "Platform_Metal", "Platform_Simple", "Platform_DarkPlates", "Platform_Squares",
    # 壁（高さ 0〜3 の板）と、その上に積む部分（高さ 3〜5）
    "WallAstra_Straight_Flat", "WallAstra_Straight_Flat_Window", "WallAstra_Straight", "WallBand_Straight",
    "TopSimple_Straight", "TopCables_Straight", "TopPlastic_Straight",
    "ShortWall_MetalPlates_Straight", "BottomMetal_Straight",
    # 扉
    "Door_Frame_Square", "Door_Simple",
    # 柱
    "Column_Simple", "Column_Round", "Column_Pipes",
    # 小物
    "Prop_Crate3", "Prop_Crate4", "Prop_Barrel_Large", "Prop_Computer", "Prop_Chest",
    "Prop_Light_Wide", "Prop_Light_Small", "Prop_Vent_Wide", "Prop_AccessPoint",
    "Prop_Cable_1", "Prop_Cable_3", "Prop_Fan_Small", "Prop_ItemHolder", "Prop_PipeHolder",
    "Prop_Vent_Big", "Prop_Vent_Small",
]

# FBX が指している画像のうち、写す物（名前の終わり方）。色の画像だけ。
SKIP_SUFFIXES = ("_Normal.png", "_ORM.png", "_Emissive.png", "_DetailMask.png")


def find_piece(name):
    for folder in sorted(os.listdir(os.path.join(SOURCE, "FBX"))):
        path = os.path.join(SOURCE, "FBX", folder, name + ".fbx")
        if os.path.isfile(path):
            return path
    return None


def main():
    if not os.path.isdir(SOURCE):
        print("元のキットがありません: " + SOURCE)
        return 1
    os.makedirs(os.path.join(TARGET, "Textures"), exist_ok=True)
    textures = set()
    missing = []
    for name in PIECES:
        source = find_piece(name)
        if not source:
            missing.append(name)
            continue
        shutil.copyfile(source, os.path.join(TARGET, name + ".fbx"))
        # FBX（バイナリ）の中に書かれている画像のファイル名を拾う。
        data = open(source, "rb").read()
        for match in re.findall(rb"T_[A-Za-z0-9_]+\.png", data):
            textures.add(match.decode("ascii"))
    copied = []
    for texture in sorted(textures):
        if texture.endswith(SKIP_SUFFIXES):
            continue
        source = os.path.join(SOURCE, "Textures", texture)
        if os.path.isfile(source):
            shutil.copyfile(source, os.path.join(TARGET, "Textures", texture))
            copied.append(texture)
        else:
            print("画像が元のキットにありません: " + texture)
    # ライセンス（CC0）の文面も一緒に置く。
    shutil.copyfile(os.path.join(SOURCE, "License_Standard.txt"), os.path.join(TARGET, "License.txt"))
    print("部品 %d 個、画像 %d 枚を取り込みました: %s" % (len(PIECES) - len(missing), len(copied), ", ".join(copied)))
    if missing:
        print("見つからない部品: " + ", ".join(missing))
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
