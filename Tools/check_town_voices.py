"""Reads back what the town's people were recorded saying, with a speech recogniser, and says where it differs from the words;
and puts a figure on how natural each voice sounds.

    <python> Tools/check_town_voices.py                      every recording read back, the ones that differ listed
    <python> Tools/check_town_voices.py --quality            and each speaker's naturalness figures, worst first
    <python> Tools/check_town_voices.py --only "Block Square/Margin"      (several: "Block Square/Margin;Pool Street/Chalk")
    <python> Tools/check_town_voices.py --json out.json      everything measured, for a page or a table
    <python> Tools/check_town_voices.py --score jobs.json    what Tools/make_town_voices.py asks while it chooses a voice

<python> is one with torch and transformers (Whisper), and for the naturalness figures torchmetrics, librosa, onnxruntime
and torchaudio: ~/.cache/ashmarket-sim/voicecheck-venv/bin/python -B, which is the Kimodo environment
(~/Repos/DigitalHumanStudio/.runtime/kimodo/venv) with those four laid over it and nothing in it changed. With only the
Kimodo python the reading back works and the naturalness figures are left out.

Nobody who works on this from a terminal can hear. This is the next best thing:

  read back     every recording is written down again by Whisper and set beside the line it was made from
                (ArtSource/voices/manifest.json). A line that comes back with words missing or changed is listed.
  naturalness   three listeners that were trained on people's own marks out of five for recordings of speech:
                NISQA (overall, and how coloured and how noisy the recording is: an old radio is coloured), DNSMOS (the
                voice, the background, overall) and UTMOS (how much it sounds like a person and not a machine). And the
                pitch: the note the voice speaks on and how far it moves, in semitones. A voice that does not move is a
                machine reading.
  likeness      how near a voice is to another, by a speaker-recognition model (WavLM): 0.97 and over is the same
                person, 0.85 to 0.95 two people of one sex and manner, about 0.5 a man against a woman.

What is good enough (NATURAL below) was set on 2026-11-30 from Vincent's own library voices, which are real people
recorded in studios, saying our lines through the same speech model: see for-review/voices_2026-11-30/. It cannot say
whether a voice suits who speaks.
"""
import argparse
import difflib
import json
import os
import re
import subprocess
import sys
import warnings

warnings.filterwarnings("ignore")

PROJECT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(PROJECT, "ArtSource", "voices")

# The least a voice may score and be kept, on the middle one of its lines. The yardstick voices (six real people, four
# lines each, 2026-11-30) score: NISQA overall 4.15 to 4.95, coloration 3.98 to 4.62, DNSMOS background 3.18 to 4.26
# (all but one deep voice 3.78 and over), UTMOS 3.60 to 4.54.
NATURAL = {"nisqa": 4.0, "coloration": 3.8, "background": 3.5, "utmos": 3.6}


NUMBERS = {"zero": 0, "one": 1, "two": 2, "three": 3, "four": 4, "five": 5, "six": 6, "seven": 7, "eight": 8, "nine": 9, "ten": 10, "eleven": 11,
           "twelve": 12, "thirteen": 13, "fourteen": 14, "fifteen": 15, "sixteen": 16, "seventeen": 17, "eighteen": 18, "nineteen": 19, "twenty": 20,
           "thirty": 30, "forty": 40, "fifty": 50, "sixty": 60, "seventy": 70, "eighty": 80, "ninety": 90}


def plain(text):
    """The words alone, as either the writer or the recogniser would put them: figures as digits ("a hundred and seven"
    is 107), litres however spelt, and no mark of whose anything is (the Scrappers' guild, the Scrapper's Guild)."""
    text = text.lower().replace("’", "'").replace("'", "").replace("-", " ")

    for one, other in (("alright", "all right"), ("seatbelt", "seat belt"), ("around", "round"), ("okay", "ok"), ("mr.", "mister")):
        text = text.replace(one, other)

    words = re.sub(r"[^a-z0-9 ]+", " ", text).split()
    out = []

    for at, word in enumerate(words):
        word = {"liters": "litres", "liter": "litre", "mr": "mister", "armour": "armor"}.get(word, word)
        hundreds = bool(out) and out[-1].isdigit() and int(out[-1]) >= 100 and int(out[-1]) % 100 == 0

        if word in NUMBERS or word.isdigit():
            value = NUMBERS[word] if word in NUMBERS else int(word)

            # "forty two" is one number, and so is "a hundred and seven"
            if out and out[-1].isdigit() and int(out[-1]) % 10 == 0 and 20 <= int(out[-1]) % 100 < 100 and value < 10:
                out[-1] = str(int(out[-1]) + value)
            elif hundreds and value < 100:
                out[-1] = str(int(out[-1]) + value)
            else:
                out.append(str(value))
        elif word == "hundred":
            if out and out[-1].isdigit() and int(out[-1]) < 10:
                out[-1] = str(int(out[-1]) * 100)
            elif out and out[-1] == "a":
                out[-1] = "100"
            else:
                out.append("100")
        elif word == "and" and hundreds and at + 1 < len(words) and (words[at + 1] in NUMBERS or words[at + 1].isdigit()):
            continue
        else:
            out.append(word)

    return out


def alike(written, heard):
    return difflib.SequenceMatcher(None, plain(written), plain(heard)).ratio()


def sound_of(path, rate=16000):
    import numpy as np

    raw = subprocess.run(["ffmpeg", "-v", "error", "-nostdin", "-i", path, "-f", "f32le", "-ac", "1", "-ar", str(rate), "-"], capture_output=True, check=True).stdout

    return np.frombuffer(raw, dtype=np.float32).copy()


class Listeners:
    """The recogniser and the listeners, each fetched the first time it is wanted. One that this python has not got the
    parts for is left out, and says so once."""

    def __init__(self):
        self.made = {}
        self.missing = set()

    def lack(self, what, error):
        if what not in self.missing:
            self.missing.add(what)
            print("({} is left out: {})".format(what, str(error)[-120:]), file=sys.stderr)

    def heard(self, sound):
        """What Whisper writes down."""
        if "whisper" not in self.made:
            from transformers import pipeline

            self.made["whisper"] = pipeline("automatic-speech-recognition", model="openai/whisper-large-v3-turbo", device=0)

        # (over half a minute it has to be asked for the times as well, or it will not write anything down)
        return self.made["whisper"]({"raw": sound, "sampling_rate": 16000}, generate_kwargs={"language": "en"}, return_timestamps=len(sound) > 16000 * 28)["text"].strip()

    def nisqa(self, sound):
        """{overall, noisiness, discontinuity, coloration, loudness}, each out of five, or None."""
        try:
            import torch
            from torchmetrics.functional.audio.nisqa import non_intrusive_speech_quality_assessment

            found = [float(value) for value in non_intrusive_speech_quality_assessment(torch.from_numpy(sound), 16000)]

            return dict(zip(("overall", "noisiness", "discontinuity", "coloration", "loudness"), found))
        except Exception as error:
            self.lack("NISQA", error)

    def dnsmos(self, sound):
        """{p808, voice, background, overall}, each out of five, or None."""
        try:
            import torch
            from torchmetrics.functional.audio.dnsmos import deep_noise_suppression_mean_opinion_score

            found = [float(value) for value in deep_noise_suppression_mean_opinion_score(torch.from_numpy(sound), 16000, False)]

            return dict(zip(("p808", "voice", "background", "overall"), found))
        except Exception as error:
            self.lack("DNSMOS", error)

    def utmos(self, sound):
        try:
            import torch

            if "utmos" not in self.made:
                self.made["utmos"] = torch.hub.load("tarepan/SpeechMOS:v1.2.0", "utmos22_strong", trust_repo=True, verbose=False).cuda().eval()

            with torch.no_grad():
                return float(self.made["utmos"](torch.from_numpy(sound).cuda().unsqueeze(0), 16000)[0])
        except Exception as error:
            self.lack("UTMOS", error)

    def pitch(self, sound):
        """{note: Hz, moves: how far the pitch strays from it in semitones (standard deviation), range: 5th to 95th}."""
        try:
            import librosa
            import numpy as np

            note, voiced, _ = librosa.pyin(sound, fmin=55, fmax=500, sr=16000, frame_length=1024, hop_length=160)
            note = note[voiced & ~np.isnan(note)]

            if len(note) < 10:
                return None

            off = 12.0 * np.log2(note / np.median(note))

            return {"note": float(np.median(note)), "moves": float(np.std(off)), "range": float(np.percentile(off, 95) - np.percentile(off, 5))}
        except Exception as error:
            self.lack("pitch", error)

    def print_of(self, sound):
        """A voice's print: a direction in space that is the same for the same speaker whatever is said."""
        try:
            import torch

            if "print" not in self.made:
                from transformers import AutoFeatureExtractor, WavLMForXVector

                self.made["print"] = (AutoFeatureExtractor.from_pretrained("microsoft/wavlm-base-plus-sv"),
                                      WavLMForXVector.from_pretrained("microsoft/wavlm-base-plus-sv").cuda().eval())

            take, model = self.made["print"]
            given = take([sound[:16000 * 20]], sampling_rate=16000, return_tensors="pt", padding=True)

            with torch.no_grad():
                found = model(**{key: value.cuda() for key, value in given.items()}).embeddings

            return torch.nn.functional.normalize(found, dim=-1)[0].cpu().numpy()
        except Exception as error:
            self.lack("likeness", error)

    def like(self, sound, others):
        """How near a recording's voice is to that of some other recordings (paths): 1 is the same."""
        import numpy as np

        mine = self.print_of(sound)
        key = tuple(others)

        if key not in self.made:
            prints = [self.print_of(sound_of(path)) for path in others]
            prints = [one for one in prints if one is not None]
            self.made[key] = np.mean(prints, axis=0) if prints else None

        theirs = self.made[key]

        if mine is None or theirs is None:
            return None

        return float(np.dot(mine, theirs) / (np.linalg.norm(theirs) + 1e-9))

    def all(self, path, words=None, like=None, quality=True):
        """Everything that can be said of one recording."""
        sound = sound_of(path)
        found = {"seconds": len(sound) / 16000.0}

        if words is not None:
            found["heard"] = self.heard(sound)
            found["alike"] = alike(words, found["heard"])

        # the listeners want something to listen to: a word of half a second tells them nothing
        if quality and len(sound) >= 16000 * 0.8:
            found["nisqa"] = self.nisqa(sound)
            found["dnsmos"] = self.dnsmos(sound)
            found["utmos"] = self.utmos(sound)
            found["pitch"] = self.pitch(sound)

        if like:
            found["like"] = self.like(sound, like)

        return found


def middle(values):
    values = sorted(value for value in values if value is not None)

    return values[len(values) // 2] if values else None


def of_speaker(lines):
    """A speaker's naturalness, from what was found of each of their lines: the middle line's figure for each."""
    return {"nisqa": middle((line.get("nisqa") or {}).get("overall") for line in lines),
            "coloration": middle((line.get("nisqa") or {}).get("coloration") for line in lines),
            "noisiness": middle((line.get("nisqa") or {}).get("noisiness") for line in lines),
            "background": middle((line.get("dnsmos") or {}).get("background") for line in lines),
            "utmos": middle(line.get("utmos") for line in lines),
            "note": middle((line.get("pitch") or {}).get("note") for line in lines),
            "moves": middle((line.get("pitch") or {}).get("moves") for line in lines)}


def unnatural(found, gate=NATURAL):
    """What a listener would mark a voice down for, by its figures (of_speaker): a list of words, empty if nothing."""
    said = []

    for key, word in (("nisqa", "poor recording"), ("coloration", "coloured"), ("background", "noise behind"), ("utmos", "machine-like")):
        if found.get(key) is not None and found[key] < gate[key]:
            said.append("{} ({} {:.2f})".format(word, key, found[key]))

    return said


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--only", default="")
    parser.add_argument("--quality", action="store_true")
    parser.add_argument("--json", default="")
    parser.add_argument("--root", default=OUT, help="another set of the same recordings, with its own manifest.json")
    parser.add_argument("--score", default="", help='a file of {"files": [{"path", "words", "like": [paths]}], "quality": true}: the same comes back on stdout with what was found of each')
    options = parser.parse_args()

    hear = Listeners()

    if options.score:
        jobs = json.load(open(options.score))

        for job in jobs["files"]:
            job["found"] = hear.all(job["path"], job.get("words"), job.get("like"), quality=jobs.get("quality", True))

        json.dump(jobs, sys.stdout)
        return

    import numpy as np

    manifest = json.load(open(os.path.join(options.root, "manifest.json")))
    cast = json.load(open(os.path.join(PROJECT, "Tools", "town_voices.json")))["speakers"]

    only = {name.strip() for name in options.only.split(";") if name.strip()}
    worst = []
    total = 0.0
    speakers = {}
    out = {"lines": {}, "speakers": {}}

    for file, entry in sorted(manifest.items()):
        path = os.path.join(options.root, file)
        speaker = cast.get(entry["speaker"], {}).get("same_as", entry["speaker"])

        if only and speaker not in only and entry["speaker"] not in only:
            continue

        # a line recorded uncompressed is the one that is used, and one that is gone is not checked
        if not os.path.exists(path) or (file.endswith(".mp3") and file[:-4] + ".wav" in manifest):
            continue

        found = hear.all(path, entry["words"], quality=options.quality)
        sound = sound_of(path)
        level = 20.0 * np.log10(np.abs(sound).max() + 1e-9)
        total += found["seconds"]

        worst.append((found["alike"], file, found["seconds"], level, entry["words"], found["heard"]))
        speakers.setdefault(speaker, []).append(found)
        out["lines"][file] = dict(found, speaker=speaker, words=entry["words"])

    worst.sort()

    print("{} recordings, {:.0f} s in all".format(len(worst), total))

    for same, file, seconds, level, words, heard in worst:
        if same < 0.9:
            print("\n{:.2f}  {}  ({:.1f} s, peak {:.0f} dB)\n   written: {}\n   heard:   {}".format(same, file, seconds, level, words, heard))

    print("\n{} of {} came back as written (nine words in ten or better)".format(sum(1 for item in worst if item[0] >= 0.9), len(worst)))

    if worst:
        print("longest {:.1f} s, shortest {:.1f} s, quietest peak {:.0f} dB".format(max(item[2] for item in worst), min(item[2] for item in worst), min(item[3] for item in worst)))

    if options.quality:
        rows = []

        for speaker, lines in speakers.items():
            found = of_speaker(lines)
            found["wrong"] = unnatural(found)
            out["speakers"][speaker] = found
            rows.append((found["utmos"] or 0.0, speaker, found, len(lines)))

        print("\n{:46s} {:>5s} {:>6s} {:>6s} {:>6s} {:>6s} {:>6s} {:>6s}".format("speaker", "lines", "NISQA", "colour", "behind", "UTMOS", "note", "moves"))

        for _, speaker, found, count in sorted(rows):
            print("{:46s} {:5d} {} {}".format(speaker, count, " ".join("{:6.2f}".format(found[key]) if found[key] is not None else "     ?" for key in ("nisqa", "coloration", "background", "utmos")),
                                             "{:6.0f} {:6.1f}   {}".format(found["note"] or 0.0, found["moves"] or 0.0, "; ".join(found["wrong"]).upper())))

        failed = [speaker for _, speaker, found, _ in rows if found["wrong"]]

        print("\n{} of {} speakers sound natural by these figures{}".format(len(rows) - len(failed), len(rows), ": not " + "; ".join(sorted(failed)) if failed else ""))

    if options.json:
        with open(options.json, "w") as file:
            json.dump(out, file, indent=1, sort_keys=True)


if __name__ == "__main__":
    main()
