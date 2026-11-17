"""SFのモジュールキット（Quaternius Modular Sci-Fi MegaKit、CC0）から、使う部品だけをゲームへ取り込む。

元のキット（PortfolioGame/AssetSources/Stage/ の下。コミットしない）の FBX フォルダから、下の PIECES に書いた部品を
PortfolioGame/Assets/Stage/SciFiKit/ へ写し、その部品が指している色の画像（BaseColor など）を Textures/ へ写す。
FBX はサブフォルダ（Walls・Platforms など）に分かれているが、取り込み先では1つのフォルダへまとめる
（材質の画像を「モデルと同じフォルダの Textures/」から探すため）。

色の画像（X_BaseColor.png・X_BaseColor_Red.png など）ごとに、同じ X の法線（X_Normal.png）・遮蔽と粗さと金属（X_ORM.png）・
発光（X_Emissive.png）の画像があれば、それも写す（ゲームは、色の画像の名前から、この名前の規則で隣の画像を探す）。
FBX はこれらを指していない（指していても一部だけ）ので、名前の規則で拾う。キットの綴りが違う物は COMPANION_ALIASES で直して写す。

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

# FBX が指している画像のうち、写さない物（名前の終わり方）。法線・ORM・発光は、下の COMPANIONS で色の画像から拾う。
SKIP_SUFFIXES = ("_Normal.png", "_ORM.png", "_Emissive.png", "_DetailMask.png")

# 色の画像 X_BaseColor[_色].png に添える画像の種類。ゲーム側（ResourcePath の FindCompanionTexture）と同じ規則。
COMPANIONS = ("Normal", "ORM", "Emissive")

# キットの綴りが、名前の規則と違う画像（元の名前 → 取り込み先の名前）。
# T_PaddingWall_Emissive.png（T_PaddedWall の発光）は全面が黒（発光しない）ので、取り込まない。
COMPANION_ALIASES = {}


def companion_names(texture):
    """色の画像の名前から、添える画像の名前（取り込み先の名前）を返す。色の画像でなければ空。"""
    match = re.match(r"(.+)_BaseColor(_[A-Za-z]+)?\.png$", texture)
    if not match:
        return []
    return ["%s_%s.png" % (match.group(1), kind) for kind in COMPANIONS]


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
    companions = set()
    for texture in sorted(textures):
        if texture.endswith(SKIP_SUFFIXES):
            continue
        source = os.path.join(SOURCE, "Textures", texture)
        if os.path.isfile(source):
            shutil.copyfile(source, os.path.join(TARGET, "Textures", texture))
            copied.append(texture)
            companions.update(companion_names(texture))
        else:
            print("画像が元のキットにありません: " + texture)
    # 法線・ORM・発光。元のキットに無い物（発光しない部品など）は写さない。
    aliases = {target: source for source, target in COMPANION_ALIASES.items()}
    for texture in sorted(companions):
        source = os.path.join(SOURCE, "Textures", aliases.get(texture, texture))
        if os.path.isfile(source):
            shutil.copyfile(source, os.path.join(TARGET, "Textures", texture))
            copied.append(texture)
    # ライセンス（CC0）の文面も一緒に置く。
    shutil.copyfile(os.path.join(SOURCE, "License_Standard.txt"), os.path.join(TARGET, "License.txt"))
    print("部品 %d 個、画像 %d 枚を取り込みました: %s" % (len(PIECES) - len(missing), len(copied), ", ".join(copied)))
    if missing:
        print("見つからない部品: " + ", ".join(missing))
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
