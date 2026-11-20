"""銃のパック（Quaternius Ultimate Gun Pack、CC0）から、使う銃だけをゲームへ取り込む。

元のパック（PortfolioGame/AssetSources/ の下。コミットしない）の OBJ フォルダから、下の WEAPONS に書いた銃を
PortfolioGame/Assets/Weapons/ へ、役割の名前（TranquilizerPistol・GuardRifle）で書き出す。

- 部品（サイレンサーなど）を足す銃は、銃口の位置へ部品を重ねて、1つのモデルにまとめる（エンジンは銃を1つのモデルとして手に持たせる）。
  銃口の位置は、銃の一番前（+X の端）にある頂点の中心から求める。
- パックのモデルは画像を持たず、材質の色（MTL の Kd）だけで塗られている。Kd は光の計算用の値（リニア）で書かれていて、
  エンジンは材質の色をそのまま画面へ出すので、画面用の明るさ（sRGB）へ直して書く。直さないと、ほぼ真っ黒になる。
  （2026-11-17 から、エンジンは材質の色を sRGB として読み、光の計算の前にリニアへ直す。書いた値はそのまま使える。）
- 金属・粗さ（MTL の Pm / Pr）は、パックに無いので、材質の名前から決めて書く（SURFACES）。
- モデルの向き：銃口が +X、上が +Y、原点はグリップの中心（どの銃も同じ）。大きさと手での向きは、エンジン側で合わせる
  （Source/Game/Prefab/CharacterPrefabs.cpp と、Prefabs.json の weaponOffset など）。

使い方:
    python Tools/import_gun_pack.py
銃を替える時は WEAPONS の名前（OBJ フォルダからの、拡張子なしの名前）を変えて、もう一度実行する。
"""

import os
import shutil
import sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SOURCE = os.path.join(REPO, "PortfolioGame", "AssetSources", "Ultimate Gun Pack by Quaternius")
TARGET = os.path.join(REPO, "PortfolioGame", "Assets", "Weapons")

# 役割の名前 → （銃、銃口へ付ける部品の一覧）
WEAPONS = {
    # プレイヤーの麻酔銃：ピストルに短いサイレンサー。
    "TranquilizerPistol": ("Pistol_4", ["Accessories/Silencer_Short"]),
    # 警備兵のライフル：M4 風のアサルトライフル（長い銃身・筒形のハンドガード・伸ばした銃床）。
    "GuardRifle": ("AssaultRifle2_1", []),
}

# 銃口とみなす範囲（+X の端からこの距離までの頂点）。
MUZZLE_DEPTH = 0.03
# 部品を銃口へ差し込む深さ（隙間が見えないよう、少し重ねる）。
ATTACH_OVERLAP = 0.02


def read_obj(name):
    """OBJ を読んで、頂点・法線・UV・面（材質の名前つき）を返す。"""
    path = os.path.join(SOURCE, "OBJ", name + ".obj")
    positions, normals, uvs, faces = [], [], [], []
    material = None
    with open(path, encoding="utf-8", errors="replace") as file:
        for line in file:
            parts = line.split()
            if not parts:
                continue
            if parts[0] == "v":
                positions.append([float(value) for value in parts[1:4]])
            elif parts[0] == "vn":
                normals.append([float(value) for value in parts[1:4]])
            elif parts[0] == "vt":
                uvs.append([float(value) for value in parts[1:3]])
            elif parts[0] == "usemtl":
                material = parts[1]
            elif parts[0] == "f":
                corners = []
                for token in parts[1:]:
                    fields = token.split("/")
                    position = int(fields[0])
                    uv = int(fields[1]) if len(fields) > 1 and fields[1] else 0
                    normal = int(fields[2]) if len(fields) > 2 and fields[2] else 0
                    corners.append((position, uv, normal))
                faces.append((material, corners))
    return {"positions": positions, "normals": normals, "uvs": uvs, "faces": faces}


def read_materials(name):
    """MTL を読んで、材質の名前 → Kd（リニアの色）を返す。"""
    path = os.path.join(SOURCE, "OBJ", name + ".mtl")
    colors = {}
    material = None
    with open(path, encoding="utf-8", errors="replace") as file:
        for line in file:
            parts = line.split()
            if not parts:
                continue
            if parts[0] == "newmtl":
                material = parts[1]
            elif parts[0] == "Kd" and material:
                colors[material] = [float(value) for value in parts[1:4]]
    return colors


def to_display(value):
    """光の計算用の値（リニア）を、画面用の明るさ（sRGB）へ直す。"""
    value = min(max(value, 0.0), 1.0)
    return 12.92 * value if value <= 0.0031308 else 1.055 * (value ** (1.0 / 2.4)) - 0.055


def find_muzzle(mesh):
    """銃の一番前（+X の端）にある頂点の中心。部品を付ける位置になる。"""
    front = max(position[0] for position in mesh["positions"])
    points = [position for position in mesh["positions"] if position[0] >= front - MUZZLE_DEPTH]
    return [front,
            (min(point[1] for point in points) + max(point[1] for point in points)) * 0.5,
            (min(point[2] for point in points) + max(point[2] for point in points)) * 0.5]


# 材質の名前に含まれる語 → （金属、粗さ）。先に一致した物を使う。どれにも当たらない材質は、塗装や樹脂（非金属）とする。
SURFACES = [
    ("LightMetal", (1.0, 0.3)),
    ("Metal", (1.0, 0.35)),
]
DEFAULT_SURFACE = (0.0, 0.5)


def surface_of(material):
    for word, surface in SURFACES:
        if word in material:
            return surface
    return DEFAULT_SURFACE


def write_weapon(role, gun_name, part_names):
    gun = read_obj(gun_name)
    colors = dict(read_materials(gun_name))
    meshes = [(gun_name, gun, [0.0, 0.0, 0.0])]
    muzzle = find_muzzle(gun)
    for part_name in part_names:
        part = read_obj(part_name)
        # 部品の原点を、銃口より少し手前へ置く。部品の色は、名前が重ならないよう部品ごとに分ける。
        offset = [muzzle[0] - ATTACH_OVERLAP, muzzle[1], muzzle[2]]
        prefix = os.path.basename(part_name) + "_"
        for material, color in read_materials(part_name).items():
            colors[prefix + material] = color
        part["faces"] = [(prefix + material if material else material, corners) for material, corners in part["faces"]]
        meshes.append((part_name, part, offset))

    os.makedirs(TARGET, exist_ok=True)
    lines = [
        "# %s: Quaternius Ultimate Gun Pack (CC0) の %s" % (role, " + ".join([gun_name] + part_names)),
        "# Tools/import_gun_pack.py が書き出した。手で直さず、スクリプトを直して実行し直す。",
        "# 向き：銃口が +X、上が +Y、原点はグリップの中心。",
        "mtllib %s.mtl" % role,
    ]
    position_base = uv_base = normal_base = 0
    face_count = 0
    for name, mesh, offset in meshes:
        lines.append("o %s" % os.path.basename(name))
        for position in mesh["positions"]:
            lines.append("v %.6f %.6f %.6f" % (position[0] + offset[0], position[1] + offset[1], position[2] + offset[2]))
        for uv in mesh["uvs"]:
            lines.append("vt %.6f %.6f" % (uv[0], uv[1]))
        for normal in mesh["normals"]:
            lines.append("vn %.4f %.4f %.4f" % (normal[0], normal[1], normal[2]))
        current = None
        for material, corners in mesh["faces"]:
            if material != current:
                lines.append("usemtl %s" % material)
                current = material
            tokens = []
            for position, uv, normal in corners:
                token = str(position + position_base)
                if uv or normal:
                    token += "/" + (str(uv + uv_base) if uv else "")
                if normal:
                    token += "/" + str(normal + normal_base)
                tokens.append(token)
            lines.append("f " + " ".join(tokens))
            face_count += 1
        position_base += len(mesh["positions"])
        uv_base += len(mesh["uvs"])
        normal_base += len(mesh["normals"])
    with open(os.path.join(TARGET, role + ".obj"), "w", encoding="utf-8", newline="\n") as file:
        file.write("\n".join(lines) + "\n")

    material_lines = ["# %s の材質。色は、画面用の明るさ（sRGB）へ直してある。" % role]
    for material in sorted(colors):
        color = [to_display(value) for value in colors[material]]
        material_lines += [
            "",
            "newmtl %s" % material,
            "Ka 0.000000 0.000000 0.000000",
            "Kd %.6f %.6f %.6f" % (color[0], color[1], color[2]),
            "Ks 0.000000 0.000000 0.000000",
            "Ke 0.000000 0.000000 0.000000",
            "Ns 24.0",
            "Pm %.2f" % surface_of(material)[0],
            "Pr %.2f" % surface_of(material)[1],
            "d 1.0",
        ]
    with open(os.path.join(TARGET, role + ".mtl"), "w", encoding="utf-8", newline="\n") as file:
        file.write("\n".join(material_lines) + "\n")

    positions = [[position[index] + offset[index] for index in range(3)] for _, mesh, offset in meshes for position in mesh["positions"]]
    minimum = [min(position[index] for position in positions) for index in range(3)]
    maximum = [max(position[index] for position in positions) for index in range(3)]
    print("%s: %s  頂点 %d・面 %d・材質 %d  範囲 X %.2f〜%.2f / Y %.2f〜%.2f / Z %.2f〜%.2f  銃口 (%.2f, %.2f, %.2f)" % (
        role, " + ".join([gun_name] + part_names), len(positions), face_count, len(colors),
        minimum[0], maximum[0], minimum[1], maximum[1], minimum[2], maximum[2], muzzle[0], muzzle[1], muzzle[2]))


def main():
    if not os.path.isdir(os.path.join(SOURCE, "OBJ")):
        print("元のパックが見つかりません: " + SOURCE)
        return 1
    for role, (gun_name, part_names) in WEAPONS.items():
        write_weapon(role, gun_name, part_names)
    # ライセンスの文を、取り込んだ素材の隣に置く（CC0。表記は要らないが、出どころを残す）。
    shutil.copyfile(os.path.join(SOURCE, "License.txt"), os.path.join(TARGET, "License.txt"))
    with open(os.path.join(TARGET, "License.txt"), "a", encoding="utf-8", newline="\n") as file:
        file.write("\n\nSource: Ultimate Gun Pack by Quaternius  https://quaternius.itch.io/50-lowpoly-guns\n")
        file.write("Imported by Tools/import_gun_pack.py (models merged, material colors converted for display).\n")
    return 0


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")
    sys.exit(main())
