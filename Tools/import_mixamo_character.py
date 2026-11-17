# -*- coding: utf-8 -*-
"""Mixamo から落としたキャラ本体の FBX を、ゲームが読む形へ変換する。

Mixamo の本体 FBX は 4K の画像を全部埋め込んでいて 100MB 前後ある（GitHub の 1 ファイル上限も超える）。
このスクリプトは、
  1. 埋め込み画像を取り出し、縮小して PNG として保存する
  2. 画像を抜いた軽い FBX を書き出す（メッシュ・ボーン・ウェイトはそのまま）
の 2 つを行う。元の FBX は読むだけで、書き換えない。

使い方（リポジトリ直下で）:
    python Tools/import_mixamo_character.py <元の.fbx> <出力フォルダ> [--size 1024] [--maps diffuse,emissive] [--orm]

例:
    python Tools/import_mixamo_character.py PortfolioGame/AssetSources/Characters/GasMask/GasMask.fbx PortfolioGame/Assets/Characters/GasMask

出力:
    <出力フォルダ>/<元と同じ名前>.fbx          画像を抜いた FBX
    <出力フォルダ>/Textures/<画像の元の名前>   縮小した画像（--maps で選んだ種類だけ）
    <出力フォルダ>/Textures/<名前>_ORM.png     --orm の時、光沢（Glossiness）の画像から作る、遮蔽・粗さ・金属の画像
                                              （R=1（遮蔽なし）、G=1−光沢（粗さ）、B=0（金属なし））。光沢の画像そのものは保存しない
法線（Normal）と ORM は、ゲームが色の画像（<名前>_Diffuse.png）の名前から探す。

モーションの FBX（Without Skin で落とした物）は画像を持たないので、変換は要らない。
"""
import argparse
import io
import os
import struct
import sys

from PIL import Image

MAGIC = b"Kaydara FBX Binary  \x00"
HEADER_SIZE = 27


class Node:
    """FBX バイナリの 1 レコード。プロパティは中身を解釈せず、バイト列のまま持つ。"""

    __slots__ = ("name", "prop_count", "props", "children", "has_terminator")

    def __init__(self, name, prop_count, props, children, has_terminator):
        self.name = name
        self.prop_count = prop_count
        self.props = props
        self.children = children
        self.has_terminator = has_terminator


class Layout:
    """バージョンで変わるレコード先頭の形（7500 以降は 64bit）。"""

    def __init__(self, version):
        if version >= 7500:
            self.fmt = "<QQQB"
        else:
            self.fmt = "<IIIB"
        self.head = struct.calcsize(self.fmt)
        self.null = b"\x00" * self.head


def read_node(data, offset, layout):
    """offset のレコードを読む。終端（全部 0）なら (None, 次の位置) を返す。"""
    end, prop_count, prop_len, name_len = struct.unpack_from(layout.fmt, data, offset)
    if end == 0:
        return None, offset + layout.head
    cursor = offset + layout.head
    name = data[cursor:cursor + name_len]
    cursor += name_len
    props = data[cursor:cursor + prop_len]
    cursor += prop_len
    children = []
    has_terminator = cursor < end
    while cursor < end:
        child, cursor = read_node(data, cursor, layout)
        if child is None:
            break
        children.append(child)
    return Node(name, prop_count, props, children, has_terminator), end


def node_size(node, layout):
    size = layout.head + len(node.name) + len(node.props)
    for child in node.children:
        size += node_size(child, layout)
    if node.has_terminator:
        size += layout.head
    return size


def write_node(node, out, layout):
    """out（bytearray）の末尾へ書く。終わりの位置はファイル先頭からの絶対位置で入れる。"""
    start = len(out)
    end = start + node_size(node, layout)
    out += struct.pack(layout.fmt, end, node.prop_count, len(node.props), len(node.name))
    out += node.name
    out += node.props
    for child in node.children:
        write_node(child, out, layout)
    if node.has_terminator:
        out += layout.null
    assert len(out) == end


def first_string(node):
    """プロパティが文字列 1 つ（'S' + 長さ + 本体）のノードから、その文字列を取り出す。"""
    if node.prop_count < 1 or node.props[:1] != b"S":
        return ""
    (length,) = struct.unpack_from("<I", node.props, 1)
    return node.props[5:5 + length].decode("utf-8", errors="replace")


def raw_bytes(node):
    """プロパティが生データ 1 つ（'R' + 長さ + 本体）のノードから、その中身を取り出す。"""
    if node.prop_count < 1 or node.props[:1] != b"R":
        return b""
    (length,) = struct.unpack_from("<I", node.props, 1)
    return node.props[5:5 + length]


def collect_videos(nodes, found):
    """Video ノード（埋め込み画像）を集め、その Content を取り除く。"""
    for node in nodes:
        if node.name == b"Video":
            file_name = ""
            content = b""
            kept = []
            for child in node.children:
                if child.name in (b"RelativeFilename", b"Filename", b"FileName") and not file_name:
                    file_name = first_string(child)
                if child.name == b"Content":
                    content = raw_bytes(child) or content
                    continue
                kept.append(child)
            node.children = kept
            if content:
                found.append((os.path.basename(file_name.replace("\\", "/")), content))
        else:
            collect_videos(node.children, found)


def main():
    parser = argparse.ArgumentParser(description="Mixamo のキャラ本体 FBX から画像を分離して軽くする。")
    parser.add_argument("source", help="Mixamo から落とした本体の .fbx")
    parser.add_argument("output", help="出力フォルダ（Assets/Characters/<名前>）")
    parser.add_argument("--size", type=int, default=1024, help="画像の長い辺の上限（既定 1024）")
    parser.add_argument("--maps", default="diffuse",
                        help="保存する画像の種類。ファイル名に含まれる語をカンマ区切りで（既定 diffuse）。all で全部")
    parser.add_argument("--orm", action="store_true",
                        help="光沢（Glossiness）の画像から、遮蔽・粗さ・金属の画像（<名前>_ORM.png）を作る")
    args = parser.parse_args()

    with open(args.source, "rb") as file:
        data = file.read()
    if data[:len(MAGIC)] != MAGIC:
        sys.exit("バイナリ形式の FBX ではありません: " + args.source)
    (version,) = struct.unpack_from("<I", data, 23)
    layout = Layout(version)

    nodes = []
    cursor = HEADER_SIZE
    while True:
        node, cursor = read_node(data, cursor, layout)
        if node is None:
            break
        nodes.append(node)
    footer = data[cursor:]

    videos = []
    collect_videos(nodes, videos)

    os.makedirs(args.output, exist_ok=True)
    texture_dir = os.path.join(args.output, "Textures")
    wanted = [word.strip().lower() for word in args.maps.split(",") if word.strip()]
    saved = 0
    for file_name, content in videos:
        lowered = file_name.lower()
        make_orm = args.orm and "glossiness" in lowered
        if not make_orm and "all" not in wanted and not any(word in lowered for word in wanted):
            continue
        os.makedirs(texture_dir, exist_ok=True)
        image = Image.open(io.BytesIO(content))
        image.load()
        original = image.size
        if max(image.size) > args.size:
            scale = args.size / float(max(image.size))
            image = image.resize(
                (max(1, round(image.size[0] * scale)), max(1, round(image.size[1] * scale))),
                Image.LANCZOS)
        target = os.path.join(texture_dir, file_name)
        if make_orm:
            # 光沢が高いほど、つるつる（粗さが小さい）。人物の服や装備は金属として扱わない（Specular の画像は使わない）。
            gloss = image.convert("L")
            rough = gloss.point(lambda value: 255 - value)
            white = Image.new("L", gloss.size, 255)
            black = Image.new("L", gloss.size, 0)
            image = Image.merge("RGB", (white, rough, black))
            stem = os.path.splitext(file_name)[0]
            stem = stem[:lowered.rfind("glossiness")] if "glossiness" in stem.lower() else stem
            target = os.path.join(texture_dir, stem + "ORM.png")
        image.save(target, optimize=True)
        saved += 1
        print("画像 %s  %dx%d -> %dx%d  %.1f MB -> %.1f MB" % (
            os.path.basename(target), original[0], original[1], image.size[0], image.size[1],
            len(content) / 1048576.0, os.path.getsize(target) / 1048576.0))

    out = bytearray(data[:HEADER_SIZE])
    for node in nodes:
        write_node(node, out, layout)
    out += layout.null
    out += footer
    target_fbx = os.path.join(args.output, os.path.basename(args.source))
    if os.path.abspath(target_fbx) == os.path.abspath(args.source):
        sys.exit("出力先が元のファイルと同じです。元の FBX は別のフォルダ（AssetSources など）へ置いてください。")
    with open(target_fbx, "wb") as file:
        file.write(out)
    print("FBX %s  %.1f MB -> %.1f MB（埋め込み画像 %d 枚を分離、うち %d 枚を保存）" % (
        os.path.basename(target_fbx), len(data) / 1048576.0, len(out) / 1048576.0, len(videos), saved))


if __name__ == "__main__":
    main()
