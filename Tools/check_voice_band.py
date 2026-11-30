"""Measures how much of the range of a real voice each recording of the town's people has, and names the speakers that sound
like a telephone or an old radio.

    python3 Tools/check_voice_band.py                       every speaker's present recordings, worst first, and who fails
    python3 Tools/check_voice_band.py --lines               and every line that fails by itself
    python3 Tools/check_voice_band.py --root ArtSource/voices_before_2026-11-30     another set of the same recordings
    python3 Tools/check_voice_band.py --json out.json       the figures, for a page or a table
    python3 Tools/check_voice_band.py a.wav b.mp3           just these files

Vincent, 2026-11-30: "The vast majority of voices you created sound robotic and/or coming from an old time radio." Measured,
that was true and it was the voices themselves: a voice made from a description comes with the recording it was imagined
in, and many came as an old one, with nothing above three to five kHz. Every line spoken with such a voice has the same
ceiling whatever it is recorded as. A person recorded close has sound right up to ten kHz and beyond: the hiss of an s,
the breath, the edge of a t.

What is measured, over the parts of a recording where somebody is speaking (needs ffmpeg and numpy, nothing else):

    roll-off   the frequency below which 99% of the sound lies
    above 8k   the share of the sound above 8 kHz
    air        the sound between 6 and 12 kHz against the sound between 300 Hz and 3 kHz, in decibels: the same thing
               as 'above 8k' but not thrown by a voice that is simply deep
    below 300  the share between 60 and 300 Hz
    body       the same, but for somebody who speaks high (a woman calling at 320 Hz has nothing under 300 Hz however
               she was recorded) taken up to a little above the note they speak on. A voice with no body sounds like a
               small loudspeaker (25 and 26 November: the "speaker voice")

The yardstick is Vincent's own library voices (real people, recorded in studios) saying our lines through the same speech
model, measured on 2026-11-30: see GATE below and for-review/voices_2026-11-30/. A SPEAKER passes or fails on all their
lines taken together, since one short line ("Steady.") may have no s in it at all.

make_town_voices.py uses measure() and passes() to choose a voice before it is kept.
"""
import argparse
import glob
import json
import os
import subprocess
import sys

import numpy as np

PROJECT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(PROJECT, "ArtSource", "voices")

RATE = 44100
FRAME = 4096

# What a voice has to have to be kept, set on 2026-11-30 from the yardstick: six of Vincent's library voices (real people,
# studio recordings: Honey, Maria Moody, Vane, Magnus, Sarah, Brian) saying two of our lines through eleven_v4 and
# eleven_v3. Their air runs from -26 to -11 dB (all but the deepest man -20 and over) and their body from 27% to 85%.
# Their roll-off runs from 2.3 to 10 kHz and their share above 8 kHz from 0.03% to 1.8%: a deep, close voice has so much
# sound low down that what it has high up is a small share of the whole, so those two figures are shown and are NOT what
# a voice is failed on. The air is: a voice is cut off when its air is under AIR, and thin when its body is under THIN.
GATE = {"air": -24.0, "thin": 0.15}


def read(path):
    """A recording as numbers, one channel, 44.1 kHz."""
    raw = subprocess.run(["ffmpeg", "-v", "error", "-nostdin", "-i", path, "-ac", "1", "-ar", str(RATE), "-f", "f32le", "-"], capture_output=True).stdout

    return np.frombuffer(raw, dtype=np.float32)


def spectrum(sound):
    """The power at each frequency of a recording, over the frames in which somebody speaks. None if it is too short."""
    if len(sound) < FRAME:
        return None

    frames = np.lib.stride_tricks.sliding_window_view(sound, FRAME)[::FRAME // 2] * np.hanning(FRAME)
    power = np.abs(np.fft.rfft(frames, axis=1)) ** 2
    loud = power.sum(axis=1)
    spoken = power[loud > loud.max() * 0.01]

    return spoken.mean(axis=0)


def pitch(sound):
    """The note a voice speaks on, in Hz: the middle one of the frames in which it can be told. None if it cannot."""
    size = 2048

    if len(sound) < size * 4:
        return None

    frames = np.lib.stride_tricks.sliding_window_view(sound, size)[::size // 2]
    loud = (frames ** 2).sum(axis=1)
    frames = frames[loud > loud.max() * 0.03]
    window = np.hanning(size)
    frames = (frames - frames.mean(axis=1, keepdims=True)) * window

    # each frame set against itself moved along: where it fits itself best is one turn of the voice. (Divided by the same
    # thing for the window alone, or the long turns of a deep voice are lost to the window's own falling away and a man
    # is taken to be speaking an octave up.)
    def against_itself(these):
        return np.fft.irfft(np.abs(np.fft.rfft(these, size * 2, axis=-1)) ** 2, axis=-1)[..., :size // 2]

    across = against_itself(frames)
    across = across / (across[:, :1] + 1e-20) / (against_itself(window) / (window ** 2).sum())
    low, high = RATE // 450, RATE // 60
    part = across[:, low:high]

    # the shortest turn that fits nearly as well as the best: twice the true turn fits as well as once
    best = (part >= part.max(axis=1, keepdims=True) * 0.9).argmax(axis=1) + low
    sure = across[np.arange(len(best)), best] > 0.5

    if sure.sum() < 3:
        return None

    return float(np.median(RATE / best[sure]))


def figures(power, note=None):
    """The figures of a spectrum (see the top of this file). The body of a voice is what lies under 300 Hz, or for
    somebody who speaks high, under a little above the note they speak on (no higher than 500 Hz): a woman calling at
    320 Hz has nothing under 300 Hz however she was recorded."""
    at = np.fft.rfftfreq(FRAME, 1.0 / RATE)
    power = np.where(at < 60.0, 0.0, power)
    whole = power.sum() + 1e-20
    run = np.cumsum(power) / whole
    mid = power[(at >= 300.0) & (at < 3000.0)].sum() + 1e-20
    top = power[(at >= 6000.0) & (at < 12000.0)].sum() + 1e-20
    under = min(500.0, max(300.0, 1.6 * (note or 0.0)))

    return {"roll": float(at[min(len(at) - 1, np.searchsorted(run, 0.99))]), "above": float(power[at > 8000.0].sum() / whole),
            "air": float(10.0 * np.log10(top / mid)), "low": float(power[at < 300.0].sum() / whole),
            "body": float(power[at < under].sum() / whole), "note": note}


def measure(path):
    """A recording's figures, or None if it is too short to tell."""
    sound = read(path)
    power = spectrum(sound)

    if power is None:
        return None

    found = figures(power, pitch(sound))
    found["seconds"] = len(sound) / RATE

    return found


def together(paths):
    """The figures of several recordings of one voice taken as one: each line counts the same however loud it was said."""
    total = None
    counted = 0
    notes = []

    for path in paths:
        sound = read(path)
        power = spectrum(sound)

        if power is None:
            continue

        note = pitch(sound)

        if note:
            notes.append(note)

        power = power / (power.sum() + 1e-20)
        total = power if total is None else total + power
        counted += 1

    if total is None:
        return None

    found = figures(total / counted, float(np.median(notes)) if notes else None)
    found["lines"] = counted

    return found


def wrong(found, gate=GATE, thin_is_right=False):
    """What is wrong with a voice by its figures: a list of words, empty if nothing is."""
    said = []

    if found is None:
        return ["cannot be measured"]

    if found["air"] < gate["air"]:
        said.append("cut off (air {:.0f} dB, 99% of it under {:.1f} kHz)".format(found["air"], found["roll"] / 1000.0))

    if found["body"] < gate["thin"] and not thin_is_right:
        said.append("thin (body {:.0%})".format(found["body"]))

    return said


def passes(found, gate=GATE, thin_is_right=False):
    return not wrong(found, gate, thin_is_right)


def recordings(root):
    """Every line recorded under a root, by the name the manifest knows it by: the uncompressed one where there are two."""
    found = {}

    for path in sorted(glob.glob(os.path.join(root, "*", "*.mp3")) + glob.glob(os.path.join(root, "*", "*.wav"))):
        place = os.path.basename(os.path.dirname(path))

        if place in ("wav", "designed"):
            continue

        found[os.path.join(place, os.path.splitext(os.path.basename(path))[0])] = path

    return found


def by_speaker(root, manifest=None, cast=None):
    """{who really speaks: [paths]} for a set of recordings: Margin at the table is Margin."""
    manifest = manifest or json.load(open(os.path.join(OUT, "manifest.json")))
    cast = cast or json.load(open(os.path.join(PROJECT, "Tools", "town_voices.json")))["speakers"]
    known = {os.path.splitext(file)[0]: entry for file, entry in manifest.items()}

    # a set put aside before a change keeps the manifest it had
    aside = os.path.join(root, "manifest.json")

    if os.path.abspath(root) != os.path.abspath(OUT) and os.path.exists(aside):
        for file, entry in json.load(open(aside)).items():
            known.setdefault(os.path.splitext(file)[0], entry)

    found = {}

    for name, path in recordings(root).items():
        if name not in known:
            continue

        speaker = known[name]["speaker"]
        speaker = cast.get(speaker, {}).get("same_as", speaker)
        found.setdefault(speaker, []).append(path)

    return found


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("files", nargs="*")
    parser.add_argument("--root", default=OUT)
    parser.add_argument("--lines", action="store_true", help="name every line that fails by itself as well")
    parser.add_argument("--json", default="")
    options = parser.parse_args()

    if options.files:
        for path in options.files:
            found = measure(path)

            if found is None:
                print("{:60s} too short to measure".format(path[-60:]))
            else:
                print("{:60s} roll-off {:5.1f} kHz  above 8k {:6.3%}  air {:6.1f} dB  below 300 {:5.1%}  body {:5.1%}  {}".format(
                    path[-60:], found["roll"] / 1000.0, found["above"], found["air"], found["low"], found["body"], ", ".join(wrong(found)) or "passes"))

        return

    cast = json.load(open(os.path.join(PROJECT, "Tools", "town_voices.json")))["speakers"]
    rows = []
    out = {}

    for speaker, paths in by_speaker(options.root, cast=cast).items():
        found = together(paths)

        if found is None:
            continue

        found["wrong"] = wrong(found, thin_is_right=bool(cast.get(speaker, {}).get("thin_is_right")))
        out[speaker] = found
        rows.append((found["air"], speaker, found, paths))

    rows.sort()

    print("{:46s} {:>5s} {:>9s} {:>9s} {:>8s} {:>10s} {:>6s}".format("speaker", "lines", "roll-off", "above 8k", "air", "below 300", "body"))

    for _, speaker, found, paths in rows:
        print("{:46s} {:5d} {:7.1f} k {:9.3%} {:6.1f} dB {:9.1%} {:6.1%}   {}".format(speaker, found["lines"], found["roll"] / 1000.0, found["above"], found["air"],
                                                                                found["low"], found["body"], ", ".join(found["wrong"]).upper()))

        if options.lines:
            for path in paths:
                line = measure(path)

                if line is not None and line["seconds"] > 1.5 and wrong(line, thin_is_right=True):
                    print("      {:50s} {:5.1f} k {:9.3%} {:6.1f} dB".format(os.path.relpath(path, options.root), line["roll"] / 1000.0, line["above"], line["air"]))

    failed = [speaker for _, speaker, found, _ in rows if found["wrong"]]

    print("\n{} of {} speakers pass ({} recordings){}".format(len(rows) - len(failed), len(rows), sum(found["lines"] for _, _, found, _ in rows),
                                                             ": " + "; ".join(failed) if failed else ""))

    if options.json:
        with open(options.json, "w") as file:
            json.dump(out, file, indent=1, sort_keys=True)

    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
