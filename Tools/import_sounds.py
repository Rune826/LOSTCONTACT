# -*- coding: utf-8 -*-
"""落としてきた効果音（mp3）を、ゲームが読む形（44.1kHz・モノラル・16bit の WAV）へ直す。

ゲームの AudioManager は WAV（PCM）だけを読む。元の mp3 は PortfolioGame/AssetSources/Sounds に置き
（リポジトリには入れない）、このスクリプトで PortfolioGame/Assets/Sounds へ書き出す。元の mp3 は読むだけで、書き換えない。

使い方（リポジトリ直下で）:
    python Tools/import_sounds.py [元のフォルダ] [出力フォルダ]

    省くと、PortfolioGame/AssetSources/Sounds から PortfolioGame/Assets/Sounds へ書き出す。

mp3 を読むのに miniaudio を使う（無ければ `python -m pip install miniaudio`）。

音ごとの直し方:
    ShotSubMachineGun   元は 7 連射。最後の 1 発（余韻付き）だけを切り出す。ゲームは 1 発ごとに鳴らすので、連射の数を変えられる。
    RemoveSubMachineGun 弾倉を外す音。前後の無音を切る。
    SetSubMachineGun    弾倉を入れる音。前後の無音を切る。
    SleepGun            拳銃の発射音を、消音器を付けたような音にする（高い音を落とす・余韻を短くする・出だしを丸める・小さくする）。
    Hit                 撃たれた時の音。元の音は無いので、計算で作る（低い音が短く下がる鈍い音）。差し替える時は、同じ名前の WAV を置く。
"""
import os
import sys
import wave

import numpy as np

try:
    import miniaudio
except ImportError:
    sys.exit("miniaudio がありません。`python -m pip install miniaudio` で入れてください。")

SAMPLE_RATE = 44100


def load(path):
    """mp3 を、44.1kHz・モノラルの -1〜1 の波として読む。"""
    with open(path, "rb") as f:
        data = f.read()
    decoded = miniaudio.decode(
        data, output_format=miniaudio.SampleFormat.SIGNED16, nchannels=1, sample_rate=SAMPLE_RATE)
    return np.frombuffer(decoded.samples, dtype=np.int16).astype(np.float64) / 32768.0


def save(path, samples):
    clipped = np.clip(samples, -1.0, 1.0)
    with wave.open(path, "wb") as f:
        f.setnchannels(1)
        f.setsampwidth(2)
        f.setframerate(SAMPLE_RATE)
        f.writeframes((clipped * 32767.0).astype("<i2").tobytes())
    print("%s  %.3f 秒" % (path, len(samples) / SAMPLE_RATE))


def seconds(value):
    return int(round(value * SAMPLE_RATE))


def fade(samples, fade_in, fade_out):
    """出だしと終わりを、なだらかにする（切り口のプチッという音を消す）。"""
    out = samples.copy()
    n_in = min(seconds(fade_in), len(out))
    n_out = min(seconds(fade_out), len(out))
    if n_in > 0:
        out[:n_in] *= np.linspace(0.0, 1.0, n_in)
    if n_out > 0:
        out[-n_out:] *= np.linspace(1.0, 0.0, n_out) ** 2
    return out


def normalize(samples, peak):
    top = np.abs(samples).max()
    return samples * (peak / top) if top > 0.0 else samples


def trim_silence(samples, threshold, tail):
    """threshold より大きい所の前後だけを残す。終わりは tail 秒だけ余韻を残す。"""
    loud = np.where(np.abs(samples) > threshold)[0]
    if len(loud) == 0:
        return samples
    start = max(0, loud[0] - seconds(0.003))
    end = min(len(samples), loud[-1] + seconds(tail))
    return samples[start:end]


def shape_spectrum(samples, gain_of_frequency):
    """周波数ごとの倍率を掛ける（位相は変えない）。"""
    spectrum = np.fft.rfft(samples)
    frequencies = np.fft.rfftfreq(len(samples), 1.0 / SAMPLE_RATE)
    return np.fft.irfft(spectrum * gain_of_frequency(frequencies), len(samples))


def low_pass(samples, cutoff, order=2):
    return shape_spectrum(samples, lambda f: 1.0 / np.sqrt(1.0 + (f / cutoff) ** (2 * order)))


def high_pass(samples, cutoff, order=2):
    return shape_spectrum(samples, lambda f: 1.0 / np.sqrt(1.0 + (cutoff / np.maximum(f, 1.0)) ** (2 * order)))


def single_shot(samples):
    """連射の最後の 1 発（0.509 秒から）を、余韻ごと切り出す。"""
    shot = samples[seconds(0.509):seconds(1.9)]
    return normalize(fade(shot, 0.002, 0.5), 0.9)


def magazine(samples):
    return normalize(fade(trim_silence(samples, 0.02, 0.15), 0.002, 0.1), 0.7)


def suppressed(samples):
    """消音器を付けたような音にする。

    消音器は、銃口から出るガスをゆっくり逃がすので、
      ・鋭い破裂の高い音が無くなり、こもった低い「ボスッ」になる
      ・代わりに、ガスが抜ける「シュッ」という細い音が少し乗る
      ・響きが短くなり、音も小さくなる
    """
    shot = trim_silence(samples, 0.02, 0.4)
    time = np.arange(len(shot)) / SAMPLE_RATE
    # こもった胴の音：高い音を落とし、余韻を短く切る。
    body = low_pass(shot, 900.0, 2) * np.exp(-time / 0.045)
    # ガスが抜ける音：高い所だけを少し残し、胴より少し長く引く。
    hiss = high_pass(low_pass(shot, 7000.0, 2), 2500.0, 2) * np.exp(-time / 0.07) * 0.22
    mixed = body + hiss
    # 鳴り終わった所で切る。
    mixed = mixed[:seconds(0.32)]
    # 出だしの鋭い立ち上がりを丸める。
    return normalize(fade(mixed, 0.004, 0.12), 0.55)


def synthesize_hit():
    """撃たれた時の音を作る（元の音は無い。足音と同じく、計算で作る）。

    体に当たる鈍い「ドッ」：低い音が短く下がりながら消える胴の音に、ごく短い雑音（当たった瞬間）を重ねる。
    乱数は決まった種で作るので、何度実行しても同じ音になる。
    """
    length = seconds(0.22)
    time = np.arange(length) / SAMPLE_RATE
    # 胴の音：150Hz から 55Hz へ下がる。
    frequency = 55.0 + 95.0 * np.exp(-time / 0.035)
    phase = 2.0 * np.pi * np.cumsum(frequency) / SAMPLE_RATE
    body = np.sin(phase) * np.exp(-time / 0.05)
    # 当たった瞬間の雑音：こもらせて、すぐ消す。
    noise = np.random.default_rng(20261120).standard_normal(length)
    impact = low_pass(noise, 1800.0, 2) * np.exp(-time / 0.012) * 0.5
    return normalize(fade(body + impact, 0.002, 0.08), 0.85)


RECIPES = [
    ("ShotSubMachineGun", single_shot),
    ("RemoveSubMachineGun", magazine),
    ("SetSubMachineGun", magazine),
    ("SleepGun", suppressed),
]


def main():
    source_folder = sys.argv[1] if len(sys.argv) > 1 else "PortfolioGame/AssetSources/Sounds"
    output_folder = sys.argv[2] if len(sys.argv) > 2 else "PortfolioGame/Assets/Sounds"
    os.makedirs(output_folder, exist_ok=True)
    for name, recipe in RECIPES:
        source = os.path.join(source_folder, name + ".mp3")
        if not os.path.exists(source):
            print("無いので飛ばします: " + source)
            continue
        save(os.path.join(output_folder, name + ".wav"), recipe(load(source)))
    # 元の音が無い物は、計算で作る。
    save(os.path.join(output_folder, "Hit.wav"), synthesize_hit())


if __name__ == "__main__":
    main()
