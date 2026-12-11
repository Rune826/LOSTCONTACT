# -*- coding: utf-8 -*-
"""元の効果音（WAV）を、ゲームが読む形（16bit の PCM の WAV）へ直す。

元の音は ElevenLabs で作った WAV（48kHz・ステレオ・16bit）で、PortfolioGame/AssetSources/Sounds に置く
（リポジトリには入れない）。このスクリプトで PortfolioGame/Assets/Sounds へ書き出す。元の音は読むだけで、書き換えない。

使い方（リポジトリ直下で）:
    python Tools/import_sounds.py [元のフォルダ] [出力フォルダ]

    省くと、PortfolioGame/AssetSources/Sounds から PortfolioGame/Assets/Sounds へ書き出す。

numpy だけを使う。

直し方:
    サンプリングレートは元のまま（48kHz）にする。変換で音を崩さないため。ゲームの AudioManager（XAudio2）は
    音ごとに形式を持てるので、形式の違う音が混ざっても鳴る。
    1 回だけ鳴らす音は、モノラルへまとめ、前後を切り（出だしは小さい前置きも切る）、切り口をなだらかにし、最大の大きさを表の値へそろえる。
    繰り返す音（環境音）は、ElevenLabs のループで作った継ぎ目を壊さないよう、切らず・なだらかにせず、ステレオのまま
    最大の大きさだけをそろえる。
"""
import os
import sys
import wave

import numpy as np


def load(path):
    """16bit の PCM の WAV を、(サンプル数, チャンネル数) の -1〜1 の波と、サンプリングレートとして読む。"""
    with wave.open(path, "rb") as f:
        if f.getsampwidth() != 2:
            raise ValueError("16bit の WAV ではありません: " + path)
        channels = f.getnchannels()
        rate = f.getframerate()
        frames = f.readframes(f.getnframes())
    samples = np.frombuffer(frames, dtype="<i2").astype(np.float64) / 32768.0
    return samples.reshape(-1, channels), rate


def save(path, samples, rate):
    clipped = np.clip(samples, -1.0, 1.0)
    if clipped.ndim == 1:
        clipped = clipped.reshape(-1, 1)
    with wave.open(path, "wb") as f:
        f.setnchannels(clipped.shape[1])
        f.setsampwidth(2)
        f.setframerate(rate)
        f.writeframes((clipped * 32767.0).astype("<i2").tobytes())
    print("%s  %d Hz・%d ch・%.3f 秒" % (path, rate, clipped.shape[1], len(clipped) / rate))


def to_mono(samples):
    return samples.mean(axis=1)


def fade(samples, rate, fade_in, fade_out):
    """出だしと終わりを、なだらかにする（切り口のプチッという音を消す）。"""
    out = samples.copy()
    n_in = min(int(round(fade_in * rate)), len(out))
    n_out = min(int(round(fade_out * rate)), len(out))
    if n_in > 0:
        out[:n_in] *= np.linspace(0.0, 1.0, n_in)
    if n_out > 0:
        out[-n_out:] *= np.linspace(1.0, 0.0, n_out) ** 2
    return out


def normalize(samples, peak):
    top = np.abs(samples).max()
    return samples * (peak / top) if top > 0.0 else samples


def trim_silence(samples, rate, tail, attack=0.3):
    """前後を切る。

    出だし: 5ms ごとの大きさ（RMS）が、その音の一番大きい所の attack（既定 30%）に初めて届いた所の 2ms 前から残す。
            小さい前置き（衣擦れ・息・かすかな雑音）を切り、鳴らした瞬間から音の本体が聞こえるようにする。
    終わり: 一番大きい所の 5% より大きい最後の所から、tail 秒だけ余韻を残す。
    """
    level = np.abs(samples)
    loud = np.where(level > level.max() * 0.05)[0]
    if len(loud) == 0:
        return samples
    window = max(1, int(round(0.005 * rate)))
    envelope = np.sqrt(np.convolve(samples * samples, np.ones(window) / window, mode="same"))
    start = max(0, int(np.argmax(envelope >= envelope.max() * attack)) - int(round(0.002 * rate)))
    end = min(len(samples), loud[-1] + int(round(tail * rate)))
    print("  頭を %.1f ms 切った（前の切り方より %.1f ms 多く）" % (start * 1000.0 / rate,
          (start - max(0, loud[0] - int(round(0.003 * rate)))) * 1000.0 / rate))
    return samples[start:end]


def one_shot(peak, tail, attack=0.3, decay=None):
    """1 回だけ鳴らす音の直し方。peak は最大の大きさ、tail は残す余韻（秒）。

    attack は、出だしをどこから残すか（一番大きい所に対する割合）。前置きの音の後に本体が来る音は、大きくして本体の手前から残す。
    decay（秒）を渡すと、出だしから decay 秒ごとに 1/e へ小さくしていく。後から膨らむ所を抑え、音の重みを出だしへ寄せる。
    """
    def recipe(samples, rate):
        mono = trim_silence(to_mono(samples), rate, tail, attack)
        if decay is not None:
            mono = mono * np.exp(-np.arange(len(mono)) / (decay * rate))
        return normalize(fade(mono, rate, 0.002, min(tail, 0.1)), peak)
    return recipe


def loop(peak):
    """繰り返す音の直し方。切らず、大きさだけそろえる。"""
    def recipe(samples, rate):
        return normalize(samples, peak)
    return recipe


# (元のファイル名, 書き出すファイル名, 直し方)。最大の大きさは、前の音に合わせた値（足音は 0.8・銃声は 0.9 など）。
# ゲームの中での大きさは、鳴らす所の音量（調整値）でも変えられる。
RECIPES = [
    ("Footstep_Walk_1", "Footstep_Walk", one_shot(0.8, 0.08)),
    ("Footstep_Run_1", "Footstep_Run", one_shot(0.8, 0.08)),
    ("ShotSubMachineGun", "ShotSubMachineGun", one_shot(0.9, 0.3)),
    ("SleepGun", "SleepGun", one_shot(0.55, 0.1)),
    ("RemoveSubMachineGun", "RemoveSubMachineGun", one_shot(0.7, 0.1)),
    ("SetSubMachineGun", "SetSubMachineGun", one_shot(0.7, 0.1)),
    ("Hit", "Hit", one_shot(0.85, 0.1)),
    ("EnemyCollapse", "EnemyCollapse", one_shot(0.7, 0.2)),
    # 選択音と決定音は、作った物を入れ替えて使う（低い 140 Hz の音を選択音に、240 Hz の音を決定音に）。
    # 選択音は、出だしの 40ms ほどの小さい音の後に本体が来るので、本体（一番大きい所の 80%）の手前から残す。
    # 後から膨らむ所があって出始めが遅く聞こえるので、0.06 秒ごとに 1/e へ小さくし、重みを出だしへ寄せる。
    ("UI_Confirm", "UI_Move", one_shot(0.5, 0.1, 0.8, 0.06)),
    ("UI_Move", "UI_Confirm", one_shot(0.5, 0.1)),
    # 設定の値を切り替える音。最初に作った選択音（高いクリック）を使う。
    ("UI_Change", "UI_Change", one_shot(0.5, 0.05)),
    ("Ambience_Facility", "Ambience_Facility", loop(0.35)),
]


def main():
    source_folder = sys.argv[1] if len(sys.argv) > 1 else "PortfolioGame/AssetSources/Sounds"
    output_folder = sys.argv[2] if len(sys.argv) > 2 else "PortfolioGame/Assets/Sounds"
    os.makedirs(output_folder, exist_ok=True)
    for source_name, output_name, recipe in RECIPES:
        source = os.path.join(source_folder, source_name + ".wav")
        if not os.path.exists(source):
            print("無いので飛ばします: " + source)
            continue
        samples, rate = load(source)
        save(os.path.join(output_folder, output_name + ".wav"), recipe(samples, rate), rate)


if __name__ == "__main__":
    main()
