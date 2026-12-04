"""Reads a place's list with the town's work grafted into it.

A place's own list (Tools/town_main_street.json) says what stands there and who is always there. A piece of work
(Tools/missions/w1_gate_duty.json) says, for each place it touches, who is there because of it, what the people who
were there already now have to say, and which ways are open. Both the builder (Tools/build_town_level.py) and the voice
tool (Tools/make_town_voices.py) read places through here, so that a mission's lines are built and spoken like any other.

A mission's list:

    "key": "w1"                 its mark: nought is not begun, 100 and over is ended
    "name", "faction", "giver"  for the bag's page
    "steps": [[1, "words"]]     how it stands when its mark has reached each figure
    "places": {"Gate Yard": {
        "people": [...]         people who are there for it: as a place's own, with "when", "ways"
        "lines": {"Sergeant Rook": [...]}    lines added to somebody the place already has ("Warden#2" is the second of that name)
        "doors": [...]          ways added
    }}

Words that can be said, and what they ask and do, are the same everywhere (see ATownGameMode::Holds and ::Apply):
    "opens": true               a talk can begin at this line...
    "when": "w1=1 !wynn"        ...while this holds; an answer or a person with "when" is only there while it holds
    "needs": "water>=30"        an answer that is always shown, and refused with what is lacking
    "does": "st.wardens+10 water+25 w1=100 walk:through"
    "log": "..."                a line in the player's own account of what it has done
    "ask": "The old man at your bar."    on a line: it is not said first, but reached by an answer with these words on
                                the first thing that person says (see asks): for work offered by somebody with a counter
"""

import glob
import hashlib
import json
import math
import os
import re

TOOLS = os.path.dirname(os.path.abspath(__file__))
STORY = os.path.join(TOOLS, "town_story.json")
ENDINGS = os.path.join(TOOLS, "town_endings.json")
BUMPS = os.path.join(TOOLS, "town_bumps.json")


def untagged(listed):
    """Somebody with "no_tag" can be taken (FGutTaking): they are given the mark that says they have been gone for, they
    stand in the place only while it is nought, and they have something to say and the answers to it: take hold of them,
    go for the water they carry (once: "robbed.<who>"), or walk on. And they have what they say when it is they who come
    for the player's water (the line "mug", which the game opens: ATownGameMode::UpdateMugging)."""
    wanted = ["That water. Put it down and walk.", "You are carrying more than you need. Leave it with me.", "Water. All of it. I will not ask again.",
              "I have been watching you count it. Hand it over.", "Give me what you carry and nobody bleeds."]
    said = ["What are you looking at?", "I have nothing you want.", "Keep walking.", "I am waiting for somebody.", "Not tonight. Please."]
    seen = {}

    for person in listed["people"]:
        if not person.get("no_tag"):
            continue

        seen[person["name"]] = seen.get(person["name"], 0) + 1
        # (somebody a mission has given a mark of their own keeps it: the mission's rules read how the fight came out by
        # that name. Given the place's own instead, six people's fights told the story nothing, from build 17 to build
        # 26: found by Tools/check_town_story.py on 4 December)
        made = "took.{}_{}_{}".format(re.sub(r"[^a-z0-9]+", "_", listed["name"].lower()).strip("_"), re.sub(r"[^a-z0-9]+", "_", person["name"].lower()).strip("_"), seen[person["name"]])
        key = person.get("taken") or made

        person["taken"] = key

        if "!" + key not in person.get("when", "").split():
            person["when"] = (person.get("when", "") + " !" + key).strip()

        if not person.get("lines"):
            first = int(hashlib.sha1(key.encode()).hexdigest(), 16) % len(said)
            person["lines"] = [{"id": "sized", "opens": True, "words": said[first],
                                "answers": [{"words": "Take hold. (No tag on that neck. It will be a fight.)", "deed": "take"},
                                            {"words": "Go for the water on them. (It will be a fight.)", "deed": "rob", "when": "!" + key.replace("took.", "robbed.", 1)},
                                            {"words": "Walk on."}]},
                               {"id": "mug", "words": wanted[(first + 2) % len(wanted)],
                                "answers": [{"words": "Stand and fight for it.", "deed": "stand"},
                                            {"words": "Give ground and walk away. (It will be remembered.)"}]}]


def bumped(listed):
    """What each person says when walked into, and whose they are: see Tools/town_bumps.json."""
    told = json.load(open(BUMPS)) if os.path.exists(BUMPS) else {}

    for person in listed["people"]:
        name = person["name"]

        if person.get("lot"):
            continue

        if "of" not in person and name in told.get("of", {}):
            person["of"] = told["of"][name]

        if "bumped" not in person:
            mouth = told.get("mouths", {}).get(told.get("who", {}).get(name, "plain"), [])
            # the same three for the same name, wherever they stand: and not the same three as the next of that mouth
            first = int(hashlib.sha1(name.encode()).hexdigest(), 16) % max(1, len(mouth))
            step = next((step for step in (3, 2, 5, 7) if math.gcd(step, len(mouth)) == 1), 1) if mouth else 1
            person["bumped"] = [mouth[(first + (index * step)) % len(mouth)] for index in range(min(3, len(mouth)))]


def missions():
    return [json.load(open(path)) for path in sorted(glob.glob(os.path.join(TOOLS, "missions", "*.json")))]


def talks(listed):
    """Several pieces of work may each give one person something to begin a talk with. Two things are seen to here so
    that none of them is shut out by another (ATownGameMode::FindOpening):

    "work": every line a piece of work gave somebody to say carries that work's mark (place() writes it as it grafts).
    A talk begins at a line of work that is in hand before one of work that is not.

    "Something else.": every line a talk can begin at that has answers is given one more, which goes on to whatever else
    they would have begun with (and is there only while there is something else worth going on to)."""
    for person in listed["people"]:
        lines = person.get("lines") or []

        for line in lines:
            if not line.get("opens"):
                continue

            answers = line.get("answers") or []

            # (a line whose answers have no words only sends the talk one way or another)
            if len(lines) > 1 and any(answer.get("words") for answer in answers) and not any(answer.get("other") for answer in answers):
                # before the leave-taking, where the last thing that can be said is one
                last = answers[-1]
                leaving = not (last.get("next") or last.get("does") or last.get("deed") or last.get("needs"))

                line["answers"] = answers[:-1] + [{"words": "Something else.", "other": True}, last] if leaving else answers + [{"words": "Something else.", "other": True}]


WARDENS = ("Warden", "Gate Warden", "Lane Warden", "A Warden corporal", "Sergeant Rook", "The day-book Warden")


def heat(listed):
    """What every Warden says to somebody the Wardens hold something against (Tools/missions/heat.json): a fine at Heat 1
    and at 2, doubled in the drought, and the Captain's price at 3 and over. The lines' work is "heat", so that while
    there is any they are said before whatever else a Warden has to say; they are last in each list, to come before a
    piece of work that is also in hand."""
    def fine(key, when, said, litres):
        return {"id": key, "opens": True, "work": "heat", "when": when, "words": said,
                "answers": [{"words": "{} litres.".format(litres.capitalize()), "needs": "water>={}".format({"five": 5, "ten": 10, "twenty": 20, "forty": 40}[litres]),
                             "does": "water-{} heat=0".format({"five": 5, "ten": 10, "twenty": 20, "forty": 40}[litres]), "log": "Paid a Warden a fine of {} litres.".format(litres)},
                            {"words": "You have the wrong face.", "does": "heat+1", "log": "Would not pay a Warden's fine."}]}

    for person in listed["people"]:
        if person["name"] not in WARDENS or person.get("unseen"):
            continue

        person["lines"] = (person.get("lines") or []) + [
            fine("heat_1", "heat=1 !badge !drought", "Hold it. I've a description from this morning, and you're standing in it. Five litres, here, and I lose the paper.", "five"),
            fine("heat_1d", "heat=1 !badge drought", "Hold it. I've a description from this morning, and you're standing in it. Ten litres, here, and I lose the paper. It was five. Everything's double.", "ten"),
            fine("heat_2", "heat=2 !badge !drought", "Stand where you are. That's an arrest. Unless it's twenty litres. It's usually twenty litres.", "twenty"),
            fine("heat_2d", "heat=2 !badge drought", "Stand where you are. That's an arrest. Unless it's forty litres. It was twenty, before the well went quiet.", "forty"),
            {"id": "heat_3", "opens": True, "work": "heat", "when": "heat>=3",
             "words": "You're on the board. I'm not paid enough to bring you in on my own, and you know it. The Captain has a price for taking a name off. Go and ask her what it is, before somebody who is paid enough sees you."},
        ]


def asks(listed):
    """A line with "ask" is not said first. It is reached by an answer with those words, while the line's own time
    holds: from the first thing that person says (their counter, their slate, their bar), and from anything else they
    may begin with that can be answered. So somebody who keeps a shop can be given work to offer without the offer
    standing between the player and the counter at every visit."""
    for person in listed["people"]:
        lines = person.get("lines") or []
        added = [{"words": line["ask"], "when": line.get("when", ""), "next": line["id"]} for line in lines[1:] if line.get("ask")]

        if not added:
            continue

        if lines[0].get("opens") or lines[0].get("ask"):
            raise RuntimeError("{} in {}: the first line cannot be asked from, since it is not what they always say".format(person["name"], listed["name"]))

        for line in lines[1:]:
            if line.get("ask"):
                line["opens"] = False

        for line in [lines[0]] + [line for line in lines[1:] if line.get("opens") and any(answer.get("words") for answer in line.get("answers") or [])]:
            answers = line.get("answers") or []
            last = answers[-1] if answers else None
            leaving = last is not None and not (last.get("next") or last.get("does") or last.get("deed") or last.get("needs"))
            mine = [dict(answer) for answer in added if answer["next"] != line.get("id")]
            line["answers"] = answers[:-1] + mine + [last] if leaving else answers + mine


def story():
    """The town's powers, where its marks begin, and every piece of work there is."""
    told = json.load(open(STORY)) if os.path.exists(STORY) else {}
    told["missions"] = missions()

    # and the ways it ends
    if os.path.exists(ENDINGS):
        told["endings"] = json.load(open(ENDINGS)).get("endings", [])

    return told


def place(path):
    """A place's list, with whatever each mission has in that place added to it."""
    listed = json.load(open(path))

    if "people" not in listed or "name" not in listed:
        return listed

    for mission in missions():
        graft = mission.get("places", {}).get(listed["name"])

        if not graft:
            continue

        for person in graft.get("people", []):
            # (what somebody says who is there for a piece of work is that work's)
            listed["people"].append(dict(person, mission=mission["key"], lines=[dict(line, work=line.get("work", mission["key"])) for line in person.get("lines") or []]) if person.get("lines") else dict(person, mission=mission["key"]))

        for speaker, lines in graft.get("lines", {}).items():
            name, _, nth = speaker.partition("#")
            same = [person for person in listed["people"] if person["name"] == name and person.get("lines") is not None]
            which = int(nth or 1) - 1

            if which >= len(same):
                raise RuntimeError("{}: nobody called {} in {} to say its lines".format(mission["key"], speaker, listed["name"]))

            taken = {line.get("id") for line in same[which]["lines"]}

            for line in lines:
                if line.get("id") in taken:
                    raise RuntimeError("{}: {} in {} already has a line called {}".format(mission["key"], speaker, listed["name"], line.get("id")))

            same[which]["lines"] = same[which]["lines"] + [dict(line, work=line.get("work", mission["key"])) for line in lines]

        listed.setdefault("doors", []).extend(graft.get("doors", []))

    untagged(listed)
    bumped(listed)
    asks(listed)
    talks(listed)
    heat(listed)

    return listed
