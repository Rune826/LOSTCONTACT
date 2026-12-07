# タイトル画面の絵を、層ごとの PNG として書き出す。
#
# title_art.html は、タイトル画面の見本（Canvas で描いた動く絵）に、層を書き出す処理を足した物。
# Edge を画面なしで開き、ページが作った画像（data URL）を DOM から取り出して、
# PortfolioGame/Assets/Texture/Title/ へ保存する。字体は Google Fonts から読むので、ネットにつないで実行する。
#
#   python Tools/TitleArt/export_layers.py                 # 全部の層
#   python Tools/TitleArt/export_layers.py tab_audio ...   # 名前を並べた層だけ（ほかの PNG は書き換えない）
#
# 本物の絵に差し替える時は、同じ名前・同じ大きさ（1920x1080。メニューの字と粒の画像は除く）の PNG を置けばよい。
# ゲーム側の重ね方は docs/spec/09_ゲーム実装.md の「タイトル画面」を見る。

import base64
import os
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
PAGE = os.path.join(HERE, 'title_art.html')
OUT = os.path.normpath(os.path.join(HERE, '..', '..', 'PortfolioGame', 'Assets', 'Texture', 'Title'))
EDGE_CANDIDATES = [
    r'C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe',
    r'C:\Program Files\Microsoft\Edge\Application\msedge.exe',
]


def main():
    edge = next((path for path in EDGE_CANDIDATES if os.path.exists(path)), None)
    if not edge:
        sys.exit('Edge が見つかりません。')
    with tempfile.TemporaryDirectory() as profile:
        dom = subprocess.run(
            [edge, '--headless=new', '--disable-gpu', '--virtual-time-budget=15000',
             '--user-data-dir=' + profile, '--dump-dom', 'file:///' + PAGE.replace('\\', '/')],
            capture_output=True, text=True, encoding='utf-8', errors='replace').stdout
    if 'BAKED' not in dom:
        sys.exit('書き出しが終わりませんでした（字体を読めなかった・時間が足りなかった）。')
    layers = re.findall(r'<pre id="bake-([a-z_]+)">data:image/png;base64,([A-Za-z0-9+/=]+)</pre>', dom)
    only = set(sys.argv[1:])
    if only:
        missing = only - {name for name, _ in layers}
        if missing:
            sys.exit('ページに無い層です: ' + ', '.join(sorted(missing)))
        layers = [(name, data) for name, data in layers if name in only]
    os.makedirs(OUT, exist_ok=True)
    for name, data in layers:
        path = os.path.join(OUT, name + '.png')
        with open(path, 'wb') as file:
            file.write(base64.b64decode(data))
        print(name, os.path.getsize(path))
    print(len(layers), '枚を書き出しました:', OUT)


if __name__ == '__main__':
    main()
