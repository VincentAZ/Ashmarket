#!/usr/bin/env python3
"""Reads every place and mission as the builder will, and says what cannot work however well it is tested.

    python3 Tools/check_town_story.py          prints what it finds; ends 1 if anything is found

The told tests set marks by hand, so they pass over three kinds of fault that this looks for:

  * a mark that is read (a "when", a "needs", a rule) and that nothing ever sets: what waits on it never happens;
  * somebody who can be fought, taken or robbed by an answer and has no "taken" mark: the game will not begin it
    (Sergeant Rook in "The badge", from build 16 to build 26: found by this on 4 December);
  * a way that arrives in a place by a name that place does not have;
  * somebody led away ("lead:") under a mark that is nobody's there, or handed over ("hand:") under one that is nobody's
    anywhere.

Marks the game's own code sets or works out are listed below: add to them when the code learns another.
"""
import glob
import json
import os
import re
import sys

TOOLS = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, TOOLS)

import town_lists  # noqa: E402

# worked out by the game as they are read (TownStory.cpp), or set by its code and not by a list
WORKED_OUT = {"water", "day", "tow", "owns", "name", "fighter", "done", "bill", "bill.half", "bill.fifth", "price", "sable", "card"}
SET_BY_CODE = {"ended", "take.out", "dr4.out", "heat.cool", "champion", "champion.paid"}
SET_BY_CODE_ENDS = (".sold", ".to", ".went")           # the auction, for whoever is knocked down
SET_BY_CODE_BEGINS = ("held.", "bag.", "robbed.")

FOUGHT = ("beat", "take", "rob", "stand")
VERBS = ("lead", "hand", "end", "dark", "walk")


def main():
    read, written = {}, {}

    def note(where, mark, place):
        where.setdefault(mark, set()).add(place)

    def in_when(words, place):
        for term in words.split():
            term = re.sub(r"^\([^)]*\)", "", term)

            for one in term.split("|"):
                found = re.match(r"([A-Za-z_][A-Za-z0-9_.]*)", one.lstrip("!"))

                if found:
                    note(read, found.group(1), place)

                for other in re.findall(r"@([A-Za-z_][A-Za-z0-9_.]*)", one):
                    note(read, other, place)

    def in_does(words, place):
        for term in words.split():
            guarded = re.match(r"^\(([^)]*)\)(.*)$", term)

            if guarded:
                in_when(guarded.group(1), place)
                term = guarded.group(2)

            verb = re.match(r"^({}):(.*)$".format("|".join(VERBS)), term)

            if verb:
                if verb.group(1) in ("lead", "hand") and verb.group(2) != "*":
                    note(written, verb.group(2), place)

                continue

            found = re.match(r"([A-Za-z_][A-Za-z0-9_.]*)\s*(=\?|[=+\-])(.*)$", term)

            # (put back to nought is not set: a rule that clears how a fight came out made a mark that nothing ever
            # wrote look written)
            if found and not (found.group(2) == "=" and found.group(3) == "0"):
                note(written, found.group(1), place)

            for other in re.findall(r"@([A-Za-z_][A-Za-z0-9_.]*)", term):
                note(read, other, place)

    def walk(thing, place, kind=""):
        if isinstance(thing, dict):
            for key, value in thing.items():
                if isinstance(value, str):
                    # (a door's "shut" is what is read on it; a person's is when they will not serve)
                    if key in ("when", "needs", "partner", "gone") or (key == "shut" and kind == "people"):
                        in_when(value, place)
                    elif key == "count":
                        note(read, value, place)
                    elif key in ("does", "arrive_does"):
                        in_does(value, place)
                    elif key == "taken":
                        note(written, value, place)
                        note(written, value + ".out", place)
                else:
                    walk(value, place, key if key in ("people", "doors") else kind)
        elif isinstance(thing, list):
            for one in thing:
                walk(one, place, kind)

    places = {}

    for path in sorted(glob.glob(os.path.join(TOOLS, "town_*.json"))):
        with open(path) as given:
            listed = json.load(given)

        if "level" in listed and "people" in listed:
            places[listed["level"]] = town_lists.place(path)
            walk(places[listed["level"]], listed["name"])

    for name in ("town_story.json", "town_endings.json"):
        with open(os.path.join(TOOLS, name)) as given:
            walk(json.load(given), name)

    for path in sorted(glob.glob(os.path.join(TOOLS, "missions", "*.json"))):
        with open(path) as given:
            mission = json.load(given)

        # (its rules and steps: what it puts in a place is read above, as the builder will have it, since what a mission
        # writes for somebody is not always what they end with: a mark of their own was once written over by the place's)
        walk({key: value for key, value in mission.items() if key != "places"}, "mission " + mission.get("key", "?"))
        note(written, mission.get("key", "?"), "its steps")

    found = []

    for mark in sorted(read):
        if mark in written or mark in WORKED_OUT or mark in SET_BY_CODE or mark.startswith(SET_BY_CODE_BEGINS) or mark.endswith(SET_BY_CODE_ENDS):
            continue

        found.append("the mark '{}' is read and nothing sets it ({})".format(mark, ", ".join(sorted(read[mark])[:3])))

    for listed in places.values():
        arrivals = {level: {one["name"] for one in other.get("arrivals", [])} for level, other in places.items()}

        for person in listed["people"]:
            deeds = [answer.get("deed") for line in person.get("lines", []) for answer in line.get("answers", [])]

            if any(deed in FOUGHT for deed in deeds) and not person.get("taken"):
                found.append("{} in {} can be gone for by an answer and has no 'taken' mark: nothing will happen".format(person["name"], listed["name"]))

            if "beat" in deeds and person.get("taken") and not person.get("fights"):
                found.append("{} in {} can be fought and has no 'fights' figures".format(person["name"], listed["name"]))

        for door in listed["doors"]:
            if door.get("deed") == "go" and door.get("arrive") and door.get("to") in arrivals and door["arrive"] not in arrivals[door["to"]]:
                found.append("the way '{}' in {} arrives by '{}', which {} does not have".format(door["prompt"], listed["name"], door["arrive"], places[door["to"]]["name"]))

    # whoever is led or handed over is somebody: a person's own mark, or a lot's at the Block
    theirs = {level: {person["taken"] for person in listed["people"] if person.get("taken")} for level, listed in places.items()}
    anybody = set().union(*theirs.values()) if theirs else set()

    def lots(thing):
        if isinstance(thing, dict):
            for key, value in thing.items():
                if key == "mark" and isinstance(value, str):
                    anybody.add(value)
                else:
                    lots(value)
        elif isinstance(thing, list):
            for one in thing:
                lots(one)

    def led(thing):
        if isinstance(thing, dict):
            for key, value in thing.items():
                if key in ("does", "arrive_does") and isinstance(value, str):
                    for term in value.split():
                        verb = re.match(r"^(lead|hand):(.*)$", re.sub(r"^\([^)]*\)", "", term))

                        if verb and verb.group(2) != "*":
                            yield verb.group(1), verb.group(2)
                else:
                    yield from led(value)
        elif isinstance(thing, list):
            for one in thing:
                yield from led(one)

    for listed in places.values():
        lots(listed)

    for path in sorted(glob.glob(os.path.join(TOOLS, "missions", "*.json"))):
        with open(path) as given:
            lots(json.load(given))

    for level, listed in places.items():
        for verb, mark in led(listed):
            if verb == "lead" and mark not in theirs[level]:
                found.append("in {} somebody is led under '{}', and nobody there has that mark".format(listed["name"], mark))
            elif verb == "hand" and mark not in anybody:
                found.append("in {} somebody is handed over under '{}', and nobody anywhere has that mark".format(listed["name"], mark))

    for line in found:
        print("[check_town_story] " + line)

    print("[check_town_story] {} places, {} marks read, {} set: {}".format(len(places), len(read), len(written), "nothing found" if not found else "{} found".format(len(found))))

    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main())
