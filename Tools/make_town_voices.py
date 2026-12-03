"""Has ElevenLabs speak what the town's people say.

    Tools/make_town_voices.sh            every line that has no recording yet, or whose words or voice have changed
    Tools/make_town_voices.sh --list     what would be made, and how many characters it comes to: nothing is asked of ElevenLabs
    Tools/make_town_voices.sh --only "Block Square/Margin"     one speaker (several: "Block Square/Margin;Pool Street/Chalk")
    Tools/make_town_voices.sh --force    everything again
    Tools/make_town_voices.sh --only "Main Street/Brass" --redesign     a new voice for one speaker, and their lines again
    Tools/make_town_voices.sh --thin     every speaker's recordings measured (Tools/check_voice_band.py): who is cut off or thin
    Tools/make_town_voices.sh --usage    what the account has used and is allowed, and which voices it holds
    Tools/make_town_voices.sh --tidy     lets go of the voices of ours that nobody speaks with any more
    Tools/make_town_voices.sh --prune    puts aside (ArtSource/voices_gone) the recordings of lines the lists no longer have

Reads the places' lists (Tools/town_*.json) and Tools/town_voices.json, which says who speaks with which voice.
A speaker with a 'design' there has a voice made for them from that description (Vincent's choice of 2026-11-19, of
seven ways tried); which voice it made is kept in Tools/town_voices_designed.json.

HOW A VOICE IS CHOSEN (since 2026-11-30, when Vincent said most of them sounded robotic or like an old radio; measured,
he was right, and it was the voices and not the lines). Nobody here can hear, so it is done with meters:

  1. The voice the speaker has is measured on the lines it has said. If it is good enough it is kept as it is.
  2. If not, new voices are asked for and each is heard saying the speaker's own lines:
       remixed   the voice they have, with only the recording changed (text_to_voice.remix): the same person, when it works
       designed  a new voice from the description, with the cast's 'recording' sentence added to it
     three of each at a time, up to three times.
  3. Every one is measured: its band and body (Tools/check_voice_band.py), how natural it sounds to three trained
     listeners, whether Whisper reads the words back, and how like the old voice it is (Tools/check_town_voices.py).
  4. Of those that pass everything, the one most like the old voice is saved. It then says its lines through the speech
     model itself and is measured again; if it fails there it is let go and the next is tried (three at most).

  The description says who is speaking and nothing about where: "at a night market", "over a crowd", "through a window"
  and even "not through a radio" each brought the sound of that place or that thing into the voice.

A line is whatever somebody says to the player, and each call from the Block. A line with a figure written into it as it
is said ({held}, {owed}, {dealt}) is left as words: it is different every time.

Each recording is ArtSource/voices/<place>/<name>.wav (44.1 kHz, uncompressed), and ArtSource/voices/manifest.json keeps
what was said, by which voice, so that a line is only made again when it has changed. Every line just made is read back by
Whisper, and one that does not come back as written is said again, up to three times. Tools/import_town_voices.sh brings
them into the project.

The key is never in this file: the ElevenLabs client reads ELEVENLABS_API_KEY from the environment, which is filled
from .env.local (git never sees that file) just before the client is made.
"""
import argparse
import base64
import concurrent.futures
import datetime
import glob
import hashlib
import json
import os
import re
import subprocess
import sys
import tempfile
import threading
import time
import wave

import check_town_voices as checker
import check_voice_band as band
import town_lists

PROJECT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CAST = os.path.join(PROJECT, "Tools", "town_voices.json")
DESIGNED = os.path.join(PROJECT, "Tools", "town_voices_designed.json")
LISTS = sorted(path for path in glob.glob(os.path.join(PROJECT, "Tools", "town_*.json")) if path not in (CAST, DESIGNED))
OURS = "Ashmarket: "
OUT = os.path.join(PROJECT, "ArtSource", "voices")
MANIFEST = os.path.join(OUT, "manifest.json")

# the python that can listen (Tools/check_town_voices.py says what it needs). Without it a voice is chosen on its band
# and body alone, and nothing is read back.
LISTENER = os.environ.get("ASHMARKET_CHECK_PYTHON", os.path.expanduser("~/.cache/ashmarket-sim/voicecheck-venv/bin/python"))

# no more of what a speaker says than this is used to hear a new voice: every asking is paid for by the letter
HEARD = 380

# how many voices may be saved for one speaker in one go before the best of them is kept whatever it measures: a save is
# one of the month's add/edit operations
SAVES = 3

lock = threading.Lock()


def slug(text):
    return re.sub(r"[^a-z0-9]+", "_", text.lower()).strip("_")


def lines_of(listed):
    """Everything said aloud in a place: (speaker as the cast names them, the recording's name, the words)."""
    place = listed["name"]
    seen = {}
    found = []

    for person in listed.get("people", []):
        if not person.get("lines"):
            continue

        # two people of one name in a place: the second is Name#2
        seen[person["name"]] = seen.get(person["name"], 0) + 1
        nth = seen[person["name"]]
        speaker = "{}/{}{}".format(place, person["name"], "" if nth == 1 else "#{}".format(nth))

        for index, line in enumerate(person["lines"]):
            # (a line with no words only sends the talk on to another)
            if not line["words"].strip() or "{" in line["words"]:
                continue

            name = "{}{}_{}".format(slug(person["name"]), "" if nth == 1 else str(nth), slug(str(line.get("id", index))))
            found.append((speaker, name, line["words"]))

        # and what they say when they are walked into (Tools/town_bumps.json)
        for index, words in enumerate(person.get("bumped", [])):
            found.append((speaker, "{}{}_bump_{}".format(slug(person["name"]), "" if nth == 1 else str(nth), index + 1), words))

    for index, call in enumerate(listed.get("calls", [])):
        if call.get("words") and call.get("speaker") and "{" not in call["words"]:
            found.append(("{}/{}".format(place, call["speaker"]), "call_{:02d}".format(index), call["words"]))

    # what a caller says while a lot is bid for, in the pieces it is said in: each a recording of its own
    bidding = listed.get("bidding") or {}

    for key, words in (bidding.get("clips") or {}).items():
        found.append(("{}/{}".format(place, bidding["speaker"]), "bid_" + key, words))

    # and what somebody throws in from where they stand, said by the game when it happens: each a recording of its own,
    # <speaker>_aside_<key>
    for aside in listed.get("asides") or []:
        for key, words in (aside.get("clips") or {}).items():
            found.append(("{}/{}".format(place, aside["speaker"]), "{}_aside_{}".format(slug(aside["speaker"]), key), words))

    return place, found


def listen(files, quality=True):
    """What the listeners make of some recordings: [{"path", "words", "like": [paths]}] comes back with "found" in each
    (Tools/check_town_voices.py --score), and "band" from Tools/check_voice_band.py. With no listener, the band alone."""
    if files and os.path.exists(LISTENER):
        os.makedirs(os.path.join(OUT, "designed"), exist_ok=True)

        with tempfile.NamedTemporaryFile("w", suffix=".json", dir=os.path.join(OUT, "designed"), delete=False) as asked:
            json.dump({"files": files, "quality": quality}, asked)

        try:
            # (asked twice if need be: several of these at once can find the graphics card full for a moment)
            for go in range(2):
                heard = subprocess.run([LISTENER, "-B", os.path.join(PROJECT, "Tools", "check_town_voices.py"), "--score", asked.name], capture_output=True, text=True)

                if heard.returncode == 0:
                    files = json.loads(heard.stdout)["files"]
                    break

                print("  (the listeners could not be asked{}: {})".format("" if go else ", and are asked again", heard.stderr.strip()[-300:]))
        finally:
            os.remove(asked.name)

    for file in files:
        file.setdefault("found", {})
        file["band"] = band.measure(file["path"])

    return files


def wrong_with(file, thin_is_right=False, read_back=0.85):
    """Everything a recording of a voice fails on: a list of words, empty if it is good enough to keep."""
    found = file.get("found") or {}
    said = band.wrong(file.get("band"), thin_is_right=thin_is_right)
    said += checker.unnatural(checker.of_speaker([found]))

    if found.get("alike") is not None and found["alike"] < read_back:
        said.append("not read back ({:.0%})".format(found["alike"]))

    return said


def figures(file):
    """A recording's figures in one line, and the same as something to keep."""
    found = file.get("found") or {}
    measured = file.get("band") or {}
    kept = {"air": measured.get("air"), "body": measured.get("body"), "roll": measured.get("roll"), "above": measured.get("above"), "low": measured.get("low"),
            "nisqa": (found.get("nisqa") or {}).get("overall"), "coloration": (found.get("nisqa") or {}).get("coloration"),
            "background": (found.get("dnsmos") or {}).get("background"), "utmos": found.get("utmos"), "note": (found.get("pitch") or {}).get("note"),
            "read_back": found.get("alike"), "like": found.get("like")}
    kept = {key: (round(value, 3) if isinstance(value, float) else value) for key, value in kept.items() if value is not None}

    def shown(key, form):
        return form.format(kept[key]) if key in kept else "?"

    return kept, "air {} dB, body {}, NISQA {}, UTMOS {}, like the old voice {}".format(shown("air", "{:.0f}"), shown("body", "{:.0%}"), shown("nisqa", "{:.2f}"),
                                                                                    shown("utmos", "{:.2f}"), shown("like", "{:.2f}"))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--list", action="store_true")
    parser.add_argument("--force", action="store_true")
    parser.add_argument("--redesign", action="store_true")
    parser.add_argument("--only", default="")
    parser.add_argument("--usage", action="store_true", help="what the account has used and is allowed, and nothing else")
    parser.add_argument("--thin", action="store_true", help="measure every recording and name the speakers whose voices are cut off or thin; with --redesign, give those new voices")
    parser.add_argument("--tidy", action="store_true", help="let go of the voices of ours that no speaker has, nor had before the one they have")
    parser.add_argument("--prune", action="store_true", help="put aside the recordings of lines that the lists no longer have, and any MP3 there is a WAV of")
    parser.add_argument("--voices", action="store_true", help="choose and save the voices and say nothing with them yet")
    parser.add_argument("--jobs", type=int, default=6, help="how many things are asked of ElevenLabs at once")
    parser.add_argument("--takes", type=int, default=3, help="how many times a line may be said before the best of them is kept")
    options = parser.parse_args()

    # (so that a log of a long run can be read while it runs)
    sys.stdout.reconfigure(line_buffering=True)

    if options.redesign and not options.only and not options.thin:
        sys.exit("--redesign gives a speaker a new voice: name the speaker with --only, or give every thin voice a new one with --thin")

    only = {name.strip() for name in options.only.split(";") if name.strip()}

    cast = json.load(open(CAST))
    speakers = cast["speakers"]
    manifest = json.load(open(MANIFEST)) if os.path.exists(MANIFEST) else {}
    designed = json.load(open(DESIGNED)) if os.path.exists(DESIGNED) else {}
    pcm = cast["format"].startswith("pcm_")

    def voice_of(speaker):
        """Whose voice a speaker has (Margin at the table is Margin), and what the cast says of it."""
        entry = speakers.get(speaker)

        if entry and entry.get("same_as"):
            speaker = entry["same_as"]
            entry = speakers.get(speaker)

        return speaker, entry

    def description(entry):
        """What is asked for when a voice is designed: who is speaking, and then how it is to be recorded."""
        return (entry["design"].strip() + " " + cast.get("recording", "")).strip()

    def how(file, entry):
        """How a line is said: the cast's settings, or the speaker's own; and for a part of the caller's bidding (bid_*)
        whatever the cast says of those, which Tools/import_town_voices.sh has to agree with."""
        said = {"model": entry.get("model", cast["model"]), "settings": dict(entry.get("settings", cast["settings"]))}

        # a direction for the speech model, in square brackets, which it acts on and does not say
        if entry.get("direct"):
            said["direct"] = entry["direct"]

        if os.path.basename(file).startswith("bid_") and cast.get("bid"):
            said["model"] = cast["bid"].get("model", said["model"])
            said["settings"].update(cast["bid"].get("settings", {}))

            for key in ("previous_text", "next_text"):
                if cast["bid"].get(key):
                    said[key] = cast["bid"][key]

        return said

    def mark_of(words, voice, said):
        """What a recording was made from: when any of it changes, the line is said again."""
        return hashlib.sha1(json.dumps([words, voice, said, cast["format"]], sort_keys=True).encode()).hexdigest()

    def settled(speaker, entry):
        """The voice a speaker has, if one was made from what the cast now says of them: its id. Else None."""
        if not entry.get("design"):
            return entry["voice"]

        made = designed.get(speaker) or {}

        return made.get("voice_id") if made.get("description") == entry["design"] else None

    silent = []
    said = {}
    every = []

    # whoever is to have a new voice: the speaker named, or (--thin --redesign) everybody whose voice measures thin
    again = set()

    for path in LISTS:
        # with whatever each piece of work has its people say there (Tools/town_lists.py)
        listed = town_lists.place(path)

        if "people" not in listed or "name" not in listed:
            continue

        place, found = lines_of(listed)

        for speaker, name, words in found:
            whose, entry = voice_of(speaker)

            if not entry:
                silent.append(speaker)
                continue

            said.setdefault(whose, []).append(words)

            if only and whose not in only and speaker not in only:
                continue

            file = os.path.join(slug(place), name + (".wav" if pcm else ".mp3"))
            every.append((file, speaker, whose, entry, words))

    if options.thin:
        # each speaker's recordings measured as one
        heard = {}

        for file, speaker, whose, entry, _ in every:
            if os.path.exists(os.path.join(OUT, file)) and entry.get("design"):
                heard.setdefault(whose, []).append(os.path.join(OUT, file))

        rows = sorted(((band.together(paths), whose) for whose, paths in heard.items()), key=lambda row: row[0]["air"] if row[0] else 0.0)

        print("{:46s} {:>5s} {:>8s} {:>9s} {:>8s} {:>6s}".format("speaker", "lines", "roll-off", "above 8k", "air", "body"))

        for found, whose in rows:
            if not found:
                continue

            wrong = band.wrong(found, thin_is_right=bool(speakers[whose].get("thin_is_right")))

            print("{:46s} {:5d} {:6.1f} k {:9.3%} {:5.1f} dB {:6.1%}  {}".format(whose, found["lines"], found["roll"] / 1000.0, found["above"], found["air"], found["body"],
                                                                           ", ".join(wrong).upper()))

            if wrong:
                again.add(whose)

        print("{} speakers are cut off or thin".format(len(again)))

        if not options.redesign:
            return
    elif options.redesign:
        again = {voice_of(name)[0] for name in only}

    if options.prune:
        # Nothing is deleted: what nobody says any more is moved out of the way of the import and of the checks, which
        # would otherwise go on counting a line said by a voice the speaker no longer has.
        if options.only:
            sys.exit("--prune looks at every place at once: not with --only")

        asked = {file for file, _, _, _, _ in every}
        aside = os.path.join(PROJECT, "ArtSource", "voices_gone", datetime.date.today().isoformat())
        gone = 0

        for path in sorted(glob.glob(os.path.join(OUT, "*", "*.mp3")) + glob.glob(os.path.join(OUT, "*", "*.wav"))):
            file = os.path.relpath(path, OUT)

            if os.path.dirname(file) in ("wav", "designed") or file in asked:
                continue

            os.makedirs(os.path.join(aside, os.path.dirname(file)), exist_ok=True)
            os.replace(path, os.path.join(aside, file))
            manifest.pop(file, None)
            gone += 1

        for file in [file for file in manifest if file not in asked]:
            del manifest[file]

        with open(MANIFEST, "w") as out:
            json.dump(manifest, out, indent=1, sort_keys=True)

        print("{} recordings that no list asks for are put aside in {}".format(gone, aside))
        return

    wanted = []

    for file, speaker, whose, entry, words in every:
        voice = settled(whose, entry)
        mark = mark_of(words, voice, how(file, entry)) if voice else None

        if options.force or whose in again or mark is None or manifest.get(file, {}).get("mark") != mark or not os.path.exists(os.path.join(OUT, file)):
            wanted.append((file, speaker, whose, entry, words))

    for speaker in sorted(set(silent)):
        print("no voice is given for {}: their lines stay words (Tools/town_voices.json)".format(speaker))

    wanted.sort(key=lambda item: (item[2], item[0]))

    print("{} lines to make, {} characters".format(len(wanted), sum(len(item[4]) for item in wanted)))

    if (options.list or not wanted) and not options.usage and not options.tidy:
        for file, speaker, whose, entry, words in wanted:
            print("  {:44s} {:34s} {:9s} {}".format(file, speaker, ("designed" if settled(whose, entry) else "NEW VOICE") if entry.get("design") else entry["voice"], words[:60]))

        return

    # only now is anything asked of ElevenLabs. The key comes out of .env.local into the environment, and from there
    # the client takes it.
    from dotenv import load_dotenv

    # before the SDK is so much as imported: it looks for the key once, as it is read in
    load_dotenv(os.path.join(PROJECT, ".env.local"))

    from elevenlabs import ElevenLabs, VoiceSettings

    if not os.environ.get("ELEVENLABS_API_KEY"):
        sys.exit("there is no ELEVENLABS_API_KEY in .env.local: run npx -y @elevenlabs/cli@latest onboard init")

    client = ElevenLabs(api_key=os.environ["ELEVENLABS_API_KEY"])

    def saved():
        return {voice.voice_id: voice.name for voice in client.voices.get_all().voices}

    def finals():
        """The voices of ours that are somebody's now, and the ones those were made from: what is not to be let go."""
        held = set()

        for made in designed.values():
            held.add(made.get("voice_id"))
            held.add(made.get("inspired_by"))

        return held - {None}

    if options.usage:
        # what the plan allows and how much of it is gone: asked for when a limit is met, to say when it comes back
        plan = client.user.subscription.get()

        for name in ("tier", "status", "character_count", "character_limit", "voice_slots_used", "voice_limit", "voice_add_edit_counter",
                     "max_voice_add_edits", "professional_voice_slots_used", "professional_voice_limit", "next_character_count_reset_unix", "billing_period"):
            value = getattr(plan, name, None)

            if value is not None:
                print("{}: {}".format(name, value))

        reset = getattr(plan, "next_character_count_reset_unix", None)

        if reset:
            print("resets: {}".format(datetime.datetime.fromtimestamp(reset).strftime("%Y-%m-%d %H:%M")))

        print("saved now: {}".format(", ".join(sorted(saved().values()))))
        return

    if options.tidy:
        # only ever ours ("Ashmarket: ..."): never one of the account's own, or one Vincent chose from the library
        held = finals()

        for voice, name in sorted(saved().items(), key=lambda item: item[1]):
            if name.startswith(OURS) and voice not in held:
                client.voices.delete(voice_id=voice)
                print("let go of {} ({})".format(name, voice))

        return

    def retried(ask, what, tries=4):
        """Asks ElevenLabs for something, and again a little later if it was too busy to answer."""
        for go in range(tries):
            try:
                return ask()
            except Exception as error:
                words = re.sub(r"\s+", " ", str(error))
                code = re.search(r"status_code: (\d+)", words)

                # asked wrongly, or refused: asking again changes nothing
                if go == tries - 1 or (code and code.group(1) in ("400", "401", "403", "404", "422")):
                    raise

                print("  ({}: asked again after {})".format(what, words[-140:]))
                time.sleep(4.0 * (go + 1))

    def speak(path, voice, words, said, seed=None):
        """One line said by a voice, written where it is to go."""
        more = {key: said[key] for key in ("previous_text", "next_text") if key in said}

        if seed is not None:
            more["seed"] = seed

        if said.get("direct"):
            words = said["direct"] + " " + words

        audio = retried(lambda: b"".join(client.text_to_speech.convert(text=words, voice_id=voice, model_id=said["model"], output_format=cast["format"],
                                                                      voice_settings=VoiceSettings(**said["settings"]), **more)), os.path.basename(path))

        if path.endswith(".wav"):
            with wave.open(path, "wb") as out:
                out.setnchannels(1)
                out.setsampwidth(2)
                out.setframerate(int(cast["format"].split("_")[1]))
                out.writeframes(audio)
        else:
            with open(path, "wb") as out:
                out.write(audio)

    def lines_by(voice):
        """The recordings there are of a voice, longest first: here, or in a set that was put aside
        (ArtSource/voices_before_*), which keeps the manifest it had."""
        for root in [OUT] + sorted(glob.glob(os.path.join(PROJECT, "ArtSource", "voices_before_*")), reverse=True):
            listed = os.path.join(root, "manifest.json")

            if not os.path.exists(listed):
                continue

            known = json.load(open(listed))
            found = [os.path.join(root, file) for file, entry in known.items() if entry.get("voice_id") == voice and os.path.exists(os.path.join(root, file))
                     and not (file.endswith(".mp3") and file[:-4] + ".wav" in known)]

            if found:
                return sorted(found, key=lambda path: -os.path.getsize(path))

        return []

    def keep(speaker, made):
        with lock:
            designed[speaker] = made

            with open(DESIGNED, "w") as out:
                json.dump(designed, out, indent=1, sort_keys=True)
                out.write("\n")

    def design(speaker, entry, anew=False):
        """A voice for somebody (see the top of this file): the one they have if it is good enough, else the best of
        those remixed from it and designed from what the cast says of them. Returns the id of the voice saved."""
        text = entry.get("design_text") or " ".join(said[speaker])

        if len(text) < 100:
            sys.exit("{} says under a hundred characters: give them a 'design_text' of a hundred or more in Tools/town_voices.json".format(speaker))

        # no more than is needed to hear them, and whole sentences
        while len(text) > HEARD and ". " in text.rstrip(".?! "):
            text = text[:text.rstrip(".?! ").rfind(". ") + 1]

        os.makedirs(os.path.join(OUT, "designed"), exist_ok=True)

        thin_is_right = bool(entry.get("thin_is_right"))
        held = saved()
        before = designed.get(speaker) or {}
        old = before.get("voice_id") or before.get("generated_voice_id")
        old_lines = lines_by(old) if old else []
        like = old_lines[:5]
        today = datetime.date.today().isoformat()

        # 1. the voice they have, on the lines it has said
        if old and old in held and old_lines and not anew:
            # (on all of them, or sixteen spread from the longest to the shortest: a voice can be well enough on its long
            # lines and poor on its short ones)
            heard = listen([{"path": path} for path in old_lines[::max(1, len(old_lines) // 16)][:16]])
            whole = {"band": band.together(old_lines), "found": {}}
            natural = checker.of_speaker([file["found"] for file in heard])
            wrong = band.wrong(whole["band"], thin_is_right=thin_is_right) + checker.unnatural(natural)

            if not wrong:
                print("{}: the voice they have is good enough and is kept (air {:.0f} dB, body {:.0%}, NISQA {}, UTMOS {})".format(
                    speaker, whole["band"]["air"], whole["band"]["body"], natural["nisqa"] and round(natural["nisqa"], 2), natural["utmos"] and round(natural["utmos"], 2)))

                keep(speaker, dict(before, description=entry["design"], voice_id=old, generated_voice_id=old, route="kept as it was", chosen=today,
                                   measured={"air": round(whole["band"]["air"], 1), "body": round(whole["band"]["body"], 3),
                                             **{key: round(value, 3) for key, value in natural.items() if value is not None}}))
                return old

            print("{}: the voice they have is {}".format(speaker, "; ".join(wrong)))

        # 2. and 3. new ones, heard and measured, until at least one passes
        offered = []

        def ask(route, **more):
            try:
                if route.startswith("remixed"):
                    made = retried(lambda: client.text_to_voice.remix(old, voice_description=cast["remix"], text=text, output_format="mp3_44100_192", **more), speaker)
                else:
                    made = retried(lambda: client.text_to_voice.design(voice_description=description(entry), model_id=cast["design_model"], text=text,
                                                                       output_format="mp3_44100_192", **more), speaker)
            except Exception as error:
                print("  {}: {} could not be asked for ({})".format(speaker, route, re.sub(r"\s+", " ", str(error))[-200:]))
                return

            for preview in made.previews:
                path = os.path.join(OUT, "designed", "{}_try{}.mp3".format(slug(speaker), len(offered)))

                with open(path, "wb") as out:
                    out.write(base64.b64decode(preview.audio_base_64))

                offered.append({"path": path, "words": text, "like": like, "route": route, "id": preview.generated_voice_id})

        # ('no_remix' on a speaker: the voice they had cannot be mended, so only new ones are asked for)
        can_remix = bool(old and old in held) and not entry.get("no_remix")
        rounds = [[("remixed, 0.85", {"prompt_strength": 0.85}), ("designed", {})],
                  [("remixed, 0.7", {"prompt_strength": 0.7}), ("designed, guidance 2", {"guidance_scale": 2.0, "seed": 4242})],
                  [("designed", {"seed": 1020}), ("designed, guidance 2", {"guidance_scale": 2.0, "seed": 2029})]]

        def rank(file):
            found = file.get("found") or {}
            near = found.get("like")
            natural = (found.get("utmos") or 3.5) - 4.0

            # the nearest to who they were; and of two as near as each other, the one that sounds more like a person.
            # (Somebody new has nobody to be like.)
            return (len(file["wrong"]) == 0, -len(file["wrong"]), (near if near is not None else 0.9) + 0.04 * natural)

        for asked in rounds:
            first = len(offered)

            for route, more in asked:
                if route.startswith("remixed") and not can_remix:
                    continue

                ask(route, **more)

            offered[first:] = listen(offered[first:])

            for file in offered[first:]:
                file["wrong"] = wrong_with(file, thin_is_right)
                file["kept"], shown = figures(file)

                print("  {} {:22s} {}{}".format(speaker, file["route"], shown, "  NO: " + "; ".join(file["wrong"]) if file["wrong"] else "  passes"))

            if any(not file["wrong"] for file in offered):
                break

        if not offered:
            sys.exit("{}: no voice could be asked for".format(speaker))

        # 4. the best of them saved, and heard through the speech model itself
        order = sorted(offered, key=rank, reverse=True)
        tried = []
        test = os.path.join(OUT, "designed", slug(speaker) + ".wav")

        for number, file in enumerate(order[:SAVES]):
            room()

            try:
                voice = retried(lambda: client.text_to_voice.create(voice_name=OURS + speaker, voice_description=description(entry)[:1000],
                                                                    generated_voice_id=file["id"]), speaker).voice_id
            except Exception as error:
                print("  {}: a voice that was offered could not be saved ({})".format(speaker, re.sub(r"\s+", " ", str(error))[-200:]))
                continue

            speak(test, voice, text, how("test", entry))

            spoken = listen([{"path": test, "words": text, "like": like}])[0]
            spoken["wrong"] = wrong_with(spoken, thin_is_right)
            spoken["kept"], shown = figures(spoken)
            tried.append((file, voice, spoken))

            print("  {} saved ({}) and heard through {}: {}{}".format(speaker, file["route"], cast["model"], shown, "  NO: " + "; ".join(spoken["wrong"]) if spoken["wrong"] else "  passes"))

            if not spoken["wrong"]:
                break

        if not tried:
            sys.exit("{}: none of the voices offered could be saved".format(speaker))

        # the first that passed; or, if none did, the one that failed on least
        file, voice, spoken = next((one for one in tried if not one[2]["wrong"]), min(tried, key=lambda one: len(one[2]["wrong"])))

        for other, other_voice, _ in tried:
            if other_voice != voice:
                retried(lambda: client.voices.delete(voice_id=other_voice), speaker)

        if voice != tried[-1][1]:
            speak(test, voice, text, how("test", entry))

        os.replace(file["path"], os.path.join(OUT, "designed", slug(speaker) + ".mp3"))

        for left in glob.glob(os.path.join(OUT, "designed", slug(speaker) + "_try*.mp3")):
            os.remove(left)

        if spoken["wrong"]:
            print("{}: NONE OF THE VOICES PASSED. The best is kept, and is to be looked at: {}".format(speaker, "; ".join(spoken["wrong"])))

        keep(speaker, {"description": entry["design"], "voice_id": voice, "generated_voice_id": file["id"], "first_said": text, "route": file["route"], "chosen": today,
                       "inspired_by": old, "preview": file["kept"], "measured": spoken["kept"], "to_be_looked_at": spoken["wrong"], "offered": len(offered)})

        print("{}: a voice {} ({})".format(speaker, file["route"], voice))

        return voice

    def room():
        """Sees that the account can hold one more voice, letting an earlier one of ours go if it is full: first one
        that nobody has."""
        with lock:
            plan = client.user.subscription.get()

            if plan.voice_slots_used < plan.voice_limit:
                return

            held = saved()
            needed = finals()
            ours = sorted((voice for voice, name in held.items() if name.startswith(OURS)), key=lambda voice: voice in needed)

            if not ours or ours[0] in {made.get("voice_id") for made in designed.values()}:
                sys.exit("the account's {} voices are all in use: the plan needs more voices than the {} speakers here".format(
                    plan.voice_limit, len({voice_of(name)[0] for name in speakers})))

            client.voices.delete(voice_id=ours[0])
            print("let go of {} to make room".format(held[ours[0]]))

    def voice_for(speaker, entry):
        if not entry.get("design"):
            # the account's own voices by the first part of their names: "Laura - Enthusiast, Quirky Attitude" is Laura
            named = {name.split(" - ")[0].strip(): voice for voice, name in saved().items()}

            if entry["voice"] not in named:
                sys.exit("the account has no voice called {}: it has {}".format(entry["voice"], ", ".join(sorted(named))))

            return named[entry["voice"]]

        if speaker in again:
            return design(speaker, entry, anew=True)

        voice = settled(speaker, entry)

        if voice and voice in saved():
            return voice

        if voice:
            # theirs, but let go since: saved again from what it was made of, if ElevenLabs still has that
            try:
                room()

                return client.text_to_voice.create(voice_name=OURS + speaker, voice_description=description(entry)[:1000],
                                                   generated_voice_id=designed[speaker]["generated_voice_id"]).voice_id
            except Exception as error:
                print("the voice made for {} cannot be saved any more ({}): choosing again".format(speaker, str(error)[-200:]))

        return design(speaker, entry)

    # the voices first, several at once: each is some minutes of asking and listening
    voices = {}
    whom = {}

    for file, speaker, whose, entry, words in wanted:
        whom.setdefault(whose, entry)

    with concurrent.futures.ThreadPoolExecutor(max(1, min(options.jobs, 4))) as pool:
        for whose, voice in zip(whom, pool.map(lambda item: voice_for(*item), whom.items())):
            voices[whose] = voice

    if options.voices:
        plan = client.user.subscription.get()

        print("{} voices are ready. The account has used {} of {} characters and {} of {} voice operations".format(
            len(voices), plan.character_count, plan.character_limit, plan.voice_add_edit_counter, plan.max_voice_add_edits))
        return

    # then the lines
    counted = [0]

    def record(item, seed=None):
        file, speaker, whose, entry, words = item
        said_how = how(file, entry)

        os.makedirs(os.path.dirname(os.path.join(OUT, file)), exist_ok=True)
        speak(os.path.join(OUT, file), voices[whose], words, said_how, seed)

        with lock:
            manifest[file] = {"speaker": speaker, "voice": "designed for {}".format(whose) if entry.get("design") else entry["voice"], "voice_id": voices[whose],
                              "model": said_how["model"], "settings": said_how["settings"], "format": cast["format"], "words": words,
                              "mark": mark_of(words, voices[whose] if entry.get("design") else entry["voice"], said_how), "made_with": "ElevenLabs text to speech",
                              "made": datetime.datetime.now().strftime("%Y-%m-%d %H:%M")}

            for key in ("previous_text", "next_text", "direct"):
                if key in said_how:
                    manifest[file][key] = said_how[key]

            # an MP3 there was of the same line is no longer the recording of it
            if file.endswith(".wav"):
                manifest.pop(file[:-4] + ".mp3", None)

            # written after every line, so that a run that stops half way has lost nothing it paid for
            with open(MANIFEST, "w") as out:
                json.dump(manifest, out, indent=1, sort_keys=True)

            if seed is None:
                counted[0] += 1
                print("[{}/{}] {}  ({}, {} characters)".format(counted[0], len(wanted), file, whose, len(words)), flush=True)

    with concurrent.futures.ThreadPoolExecutor(max(1, options.jobs)) as pool:
        list(pool.map(record, wanted))

    # every line read back, and one that does not come back as written said again
    if os.path.exists(LISTENER) and options.takes > 1:
        doubted = list(wanted)
        best = {}

        for take in range(1, options.takes + 1):
            heard = listen([{"path": os.path.join(OUT, item[0]), "words": item[4]} for item in doubted], quality=False)
            again_ = []

            for item, file in zip(doubted, heard):
                alike = (file.get("found") or {}).get("alike")

                if alike is None:
                    continue

                # the best saying of a line so far is put by, in case a later one is worse
                if alike > best.get(item[0], (-1.0, None))[0]:
                    best[item[0]] = (alike, open(os.path.join(OUT, item[0]), "rb").read())

                if alike < 0.9:
                    again_.append(item)
                    manifest[item[0]]["heard"] = file["found"]["heard"]
                else:
                    manifest[item[0]].pop("heard", None)

                manifest[item[0]]["read_back"] = round(alike, 3)

            if not again_ or take == options.takes:
                doubted = again_
                break

            print("{} lines did not come back as written and are said again (take {})".format(len(again_), take + 1))

            with concurrent.futures.ThreadPoolExecutor(max(1, options.jobs)) as pool:
                list(pool.map(lambda item: record(item, seed=7919 * take + 13), again_))

            doubted = again_

        for item in doubted:
            alike, sound = best[item[0]]

            with open(os.path.join(OUT, item[0]), "wb") as out:
                out.write(sound)

            manifest[item[0]]["read_back"] = round(alike, 3)

            print("  NOT READ BACK AS WRITTEN after {} takes ({:.0%}): {}\n     written: {}\n     heard:   {}".format(options.takes, alike, item[0], item[4], manifest[item[0]].get("heard", "?")))

        with open(MANIFEST, "w") as out:
            json.dump(manifest, out, indent=1, sort_keys=True)

    plan = client.user.subscription.get()

    print("made {} recordings in {}".format(counted[0], OUT))
    print("the account has used {} of {} characters and {} of {} voice operations".format(plan.character_count, plan.character_limit,
                                                                                         plan.voice_add_edit_counter, plan.max_voice_add_edits))


if __name__ == "__main__":
    main()
