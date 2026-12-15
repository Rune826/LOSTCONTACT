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
    足音は、数歩続けて歩いた 10 秒ほどの音から、前に別の音がかぶっていない 1 歩を何本か切り出し、
    「元の名前_1.wav」「_2.wav」… として書き出す（ゲームは、その中から毎回違う 1 本を選んで鳴らす）。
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


def high_pass(samples, rate, cutoff):
    """cutoff（Hz）より低い音を削る（2 次のバターワース型を 2 回かけ、1 オクターブで 24dB 下げる）。

    耳にもスピーカーにもほとんど届かない低い唸りが大きいと、最大の大きさをそろえた時に、聞こえる所が小さくなるため。
    """
    w = 2.0 * np.pi * cutoff / rate
    alpha = np.sin(w) / (2.0 * np.sqrt(0.5))
    a0 = 1.0 + alpha
    b = np.array([(1.0 + np.cos(w)) / 2.0, -(1.0 + np.cos(w)), (1.0 + np.cos(w)) / 2.0]) / a0
    a1 = -2.0 * np.cos(w) / a0
    a2 = (1.0 - alpha) / a0
    out = samples.astype(np.float64)
    for _ in range(2):
        filtered = np.zeros_like(out)
        x1 = x2 = y1 = y2 = 0.0
        for i, x0 in enumerate(out):
            y0 = b[0] * x0 + b[1] * x1 + b[2] * x2 - a1 * y1 - a2 * y2
            filtered[i] = y0
            x2, x1, y2, y1 = x1, x0, y1, y0
        out = filtered
    return out


def footsteps(onsets, peak, max_length=0.45, cutoff=45.0, spread_db=1.0, decay=None):
    """続けて歩いた音から、1 歩ずつ切り出す直し方。何本かの音（リスト）を返す。

    onsets は、使う 1 歩の始まりの時刻（秒）。前の 0.1 秒に別の音がかぶっていない歩を、聞いて・測って選んだ物。
    各歩は、始まりの少し前から、次の歩の手前（最長 max_length 秒）までを取り、低い唸りを削ってから、
    余韻が一番大きい所の -40dB を下回った所で切る。
    大きさは、出だし 0.15 秒の RMS を全部の歩の真ん中の値へ寄せ（差を spread_db 以内に縮め、歩ごとの強弱を少しだけ残す）、
    一番大きい歩が peak になるよう全体をそろえる。
    decay（秒）を渡すと、一番大きい所から先を decay 秒ごとに 1/e へ小さくし、長く残る低い響きを締める。
    """
    def recipe(samples, rate):
        mono = to_mono(samples)
        pre_roll = int(round(0.05 * rate))
        lead = int(round(0.015 * rate))
        cuts = []
        for k, onset in enumerate(onsets):
            start = int(round(onset * rate))
            limit = len(mono)
            if k + 1 < len(onsets) and onsets[k + 1] > onset:
                limit = min(limit, int(round(onsets[k + 1] * rate)) - int(round(0.03 * rate)))
            limit = min(limit, start + int(round(max_length * rate)))
            # 低い唸りを削る時の立ち上がりが音に入らないよう、少し前から削ってから、前置きを捨てる。
            begin = max(0, start - lead - pre_roll)
            filtered = high_pass(mono[begin:limit], rate, cutoff)[start - lead - begin:]
            window = max(1, int(round(0.005 * rate)))
            envelope = np.sqrt(np.convolve(filtered * filtered, np.ones(window) / window, mode="same"))
            top = int(np.argmax(envelope))
            if decay is not None:
                filtered = filtered.copy()
                filtered[top:] *= np.exp(-np.arange(len(filtered) - top) / (decay * rate))
                envelope = np.sqrt(np.convolve(filtered * filtered, np.ones(window) / window, mode="same"))
            quiet = np.where(envelope[top:] < envelope[top] * 10.0 ** (-40.0 / 20.0))[0]
            end = len(filtered) if len(quiet) == 0 else min(len(filtered), top + int(quiet[0]) + int(round(0.03 * rate)))
            step = fade(filtered[:end], rate, 0.003, min(0.06, end / rate * 0.4))
            rms = np.sqrt(np.mean(step[:int(round(0.15 * rate))] ** 2))
            cuts.append((step, rms))
        middle = np.median([20.0 * np.log10(rms) for _, rms in cuts])
        leveled = []
        for step, rms in cuts:
            difference = 20.0 * np.log10(rms) - middle
            kept = np.clip(difference, -spread_db, spread_db)
            leveled.append(step * 10.0 ** ((kept - difference) / 20.0))
        top = max(np.abs(step).max() for step in leveled)
        for step, (_, rms) in zip(leveled, cuts):
            print("  1 歩 %.3f 秒・出だしの RMS %.1f dB" % (len(step) / rate, 20.0 * np.log10(rms)))
        return [step * (peak / top) for step in leveled]
    return recipe


# (元のファイル名, 書き出すファイル名, 直し方)。最大の大きさは、前の音に合わせた値（足音は 0.8・銃声は 0.9 など）。
# ゲームの中での大きさは、鳴らす所の音量（調整値）でも変えられる。
RECIPES = [
    ("Footstep_Walk_1", "Footstep_Walk", one_shot(0.8, 0.08)),
    ("Footstep_Run_1", "Footstep_Run", one_shot(0.8, 0.08)),
    # 足音（10 秒ほど続けて歩いた音から、1 歩ずつ切り出す）。主人公は裸足、警備兵は革靴で、どちらも厚い金属の床。
    # 主人公の歩きは録った音が小さく、大半が 40Hz より低い唸りなので、削ってからそろえる。
    # 低い響きが 0.4 秒を超えて残る歩があるので、0.1 秒ごとに 1/e へ小さくして、柔らかく短い足音にする。
    ("Footstep_Player_Walk_1", "Footstep_Player_Walk", footsteps([1.03, 2.66, 4.30, 5.84, 7.34], 0.8, decay=0.1)),
    ("Footstep_Player_Run_1", "Footstep_Player_Run", footsteps([0.51, 2.34, 6.54, 8.32], 0.8)),
    ("Footstep_Enemy_Walk_1", "Footstep_Enemy_Walk", footsteps([0.99, 3.97, 6.44, 7.59, 8.76], 0.8)),
    ("Footstep_Enemy_Run_1", "Footstep_Enemy_Run", footsteps([1.45, 3.43, 4.68, 6.67, 7.32], 0.8)),
    ("ShotSubMachineGun", "ShotSubMachineGun", one_shot(0.9, 0.3)),
    # 麻酔銃は、空気の「プシュッ」の後に金属の音が続き、0.4 秒ほどかけて消える音（2026-12-15 に作り直した）。
    # なだらかに消える所を残すため、余韻は 0.25 秒。前の元の音は SleepGun_Old.wav として残してある。
    ("SleepGun", "SleepGun", one_shot(0.9, 0.25)),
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
        result = recipe(samples, rate)
        if isinstance(result, list):
            # 何本かに分けた音は、「書き出す名前_1.wav」から順に書き出す。
            for number, part in enumerate(result, start=1):
                save(os.path.join(output_folder, "%s_%d.wav" % (output_name, number)), part, rate)
        else:
            save(os.path.join(output_folder, output_name + ".wav"), result, rate)


if __name__ == "__main__":
    main()
