#!/usr/bin/env python3
"""Plays the town's story at random from a new game, many times over, and says what nobody ever came to.

    python3 Tools/walk_town_story.py                 200 games of 6000 things done each
    python3 Tools/walk_town_story.py 500 9000        so many games, of so many things done
    python3 Tools/walk_town_story.py -s 7            from another throw of the dice
    python3 Tools/walk_town_story.py 200 400 -m "burn=4 act3=1" -p "Block Square"
                                                     every game begun with those marks, in that place: for asking
                                                     whether something a new game seldom comes to can be come to at all
                                                     (what is listed then is only what could not be from THERE)

It reads the places and missions as the builder will, and plays them by the game's own rules for a talk (which line
somebody begins with, what is offered, what an answer does), for the story's standing rules (done at once after anything
is done, as ATownGameMode::ApplyAlways does them), for ways and for what coming into a place does. It knows nothing of
where anybody stands: it only does what the marks allow.

Tools/check_town_reach.py says what CANNOT be reached, and errs toward thinking things can. This errs the other way: what
it lists was not reached by chance in so many games, and each is to be looked at by hand. It is how a rule that clears a
mark before anything can read it is found, or two things asked together that can never both be so.

What the game's own code decides is thrown for: how a fight comes out, what is in the bag, what is owed.
"""
import glob
import json
import os
import random
import re
import sys

TOOLS = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, TOOLS)

import town_lists  # noqa: E402

ENDED = 100
SIGNS = (">=", "<=", "!=", "=", ">", "<")
SAID_BY_CODE = {"mug", "lent", "limit", "clean", "empty", "paid", "nopage"}
BEGINS_IN = "Pool Street"


def split(term):
    for sign in SIGNS:
        at = term.find(sign, 1)

        if at > 0:
            return term[:at], sign, term[at + len(sign):]

    return None


class Game:
    def __init__(self, places, by_level, missions, rules, lots, starts, dice):
        self.places, self.by_level, self.missions, self.rules, self.lots, self.starts, self.dice = places, by_level, missions, rules, lots, starts, dice
        self.marks = {}
        self.water = 40
        self.day = 1
        self.held = set()
        self.place = BEGINS_IN
        self.owed = dice.choice((0, 0, 40))
        self.sable = dice.choice((1, 2))
        self.luck = {}
        self.ended = None
        self.in_rules = False

        # (an ending is there to be taken from early on: a game takes none until it is late, or nothing else would be seen)
        self.late = False

    # --- the marks, as ATownGameMode::GetMark ---

    def get(self, mark):
        if mark == "water":
            return max(int(self.water), 0)

        if mark == "day":
            return self.day

        if mark in ("tow", "owns"):
            return len(self.held)

        if mark.startswith("held."):
            return 1 if mark[5:] in self.held else 0

        if mark == "bill":
            return self.owed

        if mark == "bill.half":
            return (self.owed + 1) // 2

        if mark == "bill.fifth":
            return (self.owed + 4) // 5

        if mark == "sable":
            return self.marks.get("sable.test") or self.sable

        if mark == "price":
            return 200 if self.marks.get("drought") else 100

        if mark in ("fighter", "name"):
            return 1

        # a card the town's story has posted in the Gut and that has not been fought (UGutGameInstance::GetStoryCard)
        if mark == "card":
            return 1 if (self.marks.get("dr4.card", 0) > 0 and not self.get("dr4.out")) or (self.marks.get("take.card", 0) > 0 and not self.get("take.out")) else 0

        if mark == "done" or mark.startswith("done."):
            power = mark[5:]

            return sum(1 for mission in self.missions if mission.get("faction") and (not power or mission["faction"] == power) and self.marks.get(mission["key"], 0) >= ENDED)

        if mark in self.marks:
            return self.marks[mark]

        # what only the game's code sets, and this does not play: thrown for, and kept for the day
        if mark.startswith(("bag.", "robbed.")) or mark.endswith((".sold", ".to", ".went")) or mark in ("take.out", "dr4.out", "heat.cool", "ended"):
            key = (mark, self.day)

            if key not in self.luck:
                self.luck[key] = self.dice.choice((0, 0, 1, 2, 3))

            return self.luck[key]

        return self.starts.get(mark, 0)

    def holds(self, when):
        for term in (when or "").split():
            any_holds = False

            for one in term.split("|"):
                if one.startswith("!"):
                    any_holds = self.get(one[1:]) == 0
                else:
                    parts = split(one)

                    if parts:
                        stands = self.get(parts[0])
                        asked = self.get(parts[2][1:]) if parts[2].startswith("@") else int(parts[2])
                        any_holds = {">=": stands >= asked, "<=": stands <= asked, "!=": stands != asked, "=": stands == asked, ">": stands > asked, "<": stands < asked}[parts[1]]
                    else:
                        any_holds = self.get(one) != 0

                if any_holds:
                    break

            if not any_holds:
                return False

        return True

    def apply(self, does):
        for whole in (does or "").split():
            term = whole
            guarded = re.match(r"^\(([^)]*)\)(.*)$", whole)

            if guarded:
                if not self.holds(guarded.group(1)):
                    continue

                term = guarded.group(2)

            verb = re.match(r"^(walk|lead|hand|end|dark|mend|sound):(.*)$", term)

            if verb:
                if verb.group(1) == "lead":
                    self.held.add(verb.group(2))
                    self.marks[verb.group(2)] = 1
                elif verb.group(1) == "hand":
                    if verb.group(2) == "*":
                        if self.held:
                            self.held.discard(sorted(self.held)[0])
                    else:
                        self.held.discard(verb.group(2))
                elif verb.group(1) == "end":
                    self.ended = verb.group(2)

                continue

            found = re.match(r"^([A-Za-z_][A-Za-z0-9_.]*)(=|\+|-)(.*)$", term)

            if not found:
                continue

            mark, sign, figure = found.groups()

            if figure.startswith("?"):
                by = self.dice.randint(1, max(1, int(figure[1:])))
            elif figure.startswith("@"):
                other = re.match(r"^@([A-Za-z_][A-Za-z0-9_.]*?)(?:([+-])(\d+))?$", figure)
                by = self.get(other.group(1)) + (int(other.group(3)) * (1 if other.group(2) == "+" else -1) if other.group(2) else 0)
            else:
                by = int(figure)

            if mark == "water":
                self.water = by if sign == "=" else max(self.water + (by if sign == "+" else -by), 0)
            else:
                self.marks[mark] = by if sign == "=" else self.get(mark) + (by if sign == "+" else -by)

        self.always()

    def always(self):
        if self.in_rules:
            return

        self.in_rules = True

        for _ in range(6):
            any_done = False

            for index, rule in enumerate(self.rules):
                if rule.get("does") and self.holds(rule.get("when", "")):
                    self.seen(("rule", index))
                    self.apply(rule["does"])
                    any_done = True

            if not any_done:
                break

        self.in_rules = False

    # --- a talk, as ATownGameMode::FindOpening and what follows an answer ---

    def find_opening(self, lines, passed):
        def in_hand(line):
            stands = self.get(line["work"]) if line.get("work") else 0

            return 0 < stands < ENDED

        def answerable(line):
            return any(not answer.get("other") and answer.get("words") and self.holds(answer.get("when", "")) for answer in line.get("answers", []))

        for first in (True, False):
            for index in range(len(lines) - 1, -1, -1):
                line = lines[index]

                if not line.get("opens") or in_hand(line) != first or index in passed or not self.holds(line.get("when", "")):
                    continue

                if not first and passed and not answerable(line):
                    continue

                return index

        if not lines or 0 in passed or lines[0].get("opens") or not answerable(lines[0]):
            return None

        return 0

    def talk(self, name, person):
        lines = person.get("lines", [])

        if not lines:
            return

        by_id = {line.get("id"): index for index, line in enumerate(lines)}
        at = self.find_opening(lines, [])

        # Somebody with nothing to begin with says their first line (ATownGameMode::GetOpeningLine). If that line is one
        # that asks something, it is said out of its time: Caller Strand offered work that was done, and paid for it
        # again. Kept, and listed at the end.
        if at is None and lines[0].get("opens") and lines[0].get("when") and not self.holds(lines[0]["when"]):
            self.seen(("out of its time", name, person["name"], lines[0].get("id", 0), lines[0]["when"]))

        at = 0 if at is None else at
        passed = []

        for _ in range(14):
            line = lines[at]
            self.seen(("line", name, person["name"], line.get("id", at)))
            self.apply(line.get("does", ""))

            if self.ended:
                return

            shown = [answer for answer in line.get("answers", []) if self.holds(answer.get("when", ""))]

            # (a line with nothing to answer may go on to another by itself)
            if not shown and by_id.get(line.get("next")) is not None:
                at = by_id[line["next"]]
                continue

            if not shown:
                # somebody who began with something that wants no answer may have something else to begin with
                if not line.get("opens"):
                    return

                passed.append(at)
                after = self.find_opening(lines, passed)

                if after is None:
                    return

                at = after
                continue

            for answer in shown:
                self.seen(("offered", name, person["name"], line.get("id", at), answer.get("words", "")))

            answer = self.dice.choice(shown)

            if not self.holds(answer.get("needs", "")) or ("end:" in answer.get("does", "") and not self.late):
                continue

            self.seen(("answer", name, person["name"], line.get("id", at), answer.get("words", "")))
            self.apply(answer.get("does", ""))

            if self.ended:
                return

            deed = answer.get("deed")

            if deed in ("beat", "take", "rob", "stand") and person.get("taken"):
                came = self.dice.choice((1, 1, 2, 3))
                mark = person["taken"]

                if deed == "beat":
                    self.marks[mark + ".out"] = came

                    if came == 2:
                        self.marks[mark] = 1
                elif deed == "take":
                    self.marks[mark] = 1
                    self.marks[mark + ".out"] = came

                    if came == 1:
                        self.held.add(mark)
                elif came == 2:
                    self.marks[mark] = 1
                    self.marks[mark + ".out"] = 2

                self.always()
                return

            if deed:
                return

            after = by_id.get(answer.get("next"))

            if answer.get("other"):
                passed.append(at)
                after = self.find_opening(lines, passed)

            if after is None:
                return

            at = after

    # --- one thing done ---

    def step(self):
        place = self.places[self.place]
        throw = self.dice.random()

        if throw < 0.62:
            there = [person for person in place["people"] if self.holds(person.get("when", ""))]

            if there:
                person = self.dice.choice(there)
                self.seen(("person", self.place, person["name"], person.get("when", "")))
                self.talk(self.place, person)
        elif throw < 0.90:
            doors = [door for door in place["doors"] if self.holds(door.get("when", ""))]

            if doors:
                door = self.dice.choice(doors)

                if not self.holds(door.get("needs", "")) or ("end:" in door.get("does", "") and not self.late):
                    return

                self.seen(("door", self.place, door.get("prompt", "?")))
                self.apply(door.get("does", ""))

                if door.get("deed") == "rest":
                    self.day += 1
                    self.always()
                elif door.get("deed") == "go" and self.by_level.get(door.get("to")) in self.places:
                    self.place = self.by_level[door["to"]]
                    self.apply(place_does(self.places[self.place]))
        elif throw < 0.94:
            self.day += 1
            self.always()
        elif throw < 0.98:
            self.water += self.dice.choice((10, 30, 60, 150, 400))

            # (and now and then the ladder is won: whoever kills the Champion holds a tenth of the Gut from that day)
            if not self.marks.get("champion") and self.dice.random() < 0.02:
                self.marks["champion"] = 1
                self.marks["champion.paid"] = self.day
                self.always()
        else:
            # somebody put up at the Block is bought
            up = [lot for lot in self.lots if self.holds(lot.get("when", "")) and lot["mark"] not in self.held and not self.marks.get(lot["mark"] + ".sold")]

            if up:
                lot = self.dice.choice(up)
                self.seen(("lot", lot["mark"]))

                if self.dice.random() < 0.6:
                    self.held.add(lot["mark"])
                    self.marks[lot["mark"]] = 1
                    self.marks[lot["mark"] + ".to"] = 1
                else:
                    self.marks[lot["mark"] + ".to"] = 2

                self.marks[lot["mark"] + ".sold"] = 1
                self.marks[lot["mark"] + ".went"] = self.dice.choice((30, 50, 70))
                self.always()

        for thing in place.get("things", []):
            if thing.get("gone") and self.holds(thing["gone"]):
                self.seen(("gone", self.place, thing.get("model", "?"), thing["gone"]))

        for mission in self.missions:
            stands = self.marks.get(mission["key"], 0)

            if stands:
                self.seen(("mission", mission["key"], stands))

    def seen(self, what):
        SEEN[what] = SEEN.get(what, 0) + 1


def place_does(place):
    return place.get("arrive_does", "")


SEEN = {}


def main():
    given = sys.argv[1:]
    asked = {}

    # (-s, -m and -p each take what follows them)
    for flag in ("-s", "-m", "-p"):
        if flag in given:
            at = given.index(flag)
            asked[flag] = given[at + 1]
            del given[at:at + 2]

    words = [word for word in given if not word.startswith("-")]
    games = int(words[0]) if words else 200
    things = int(words[1]) if len(words) > 1 else 6000
    seed = int(asked.get("-s", 1))

    with open(os.path.join(TOOLS, "town_story.json")) as given:
        story = json.load(given)

    with open(os.path.join(TOOLS, "town_endings.json")) as given:
        endings = json.load(given)["endings"]

    places, missions = {}, []

    for path in sorted(glob.glob(os.path.join(TOOLS, "town_*.json"))):
        with open(path) as given:
            listed = json.load(given)

        if "level" in listed and "people" in listed:
            place = town_lists.place(path)
            places[place["name"]] = place

    for path in sorted(glob.glob(os.path.join(TOOLS, "missions", "*.json"))):
        with open(path) as given:
            missions.append(json.load(given))

    by_level = {place["level"]: name for name, place in places.items()}
    rules = list(story.get("always", [])) + [rule for mission in missions for rule in mission.get("always", [])]
    lots = [lot for mission in missions for lot in mission.get("lots", [])]
    dice = random.Random(seed)
    ended = {}
    cards = {}

    for _ in range(games):
        game = Game(places, by_level, missions, rules, lots, story.get("starts", {}), dice)

        if "-p" in asked:
            game.place = asked["-p"]

        for term in asked.get("-m", "").split():
            mark, _, figure = term.partition("=")

            if mark == "water":
                game.water = int(figure)
            elif mark == "day":
                game.day = int(figure)
            else:
                game.marks[mark] = int(figure or 1)

        game.always()

        for done in range(things):
            game.late = done > things * 0.75
            game.step()

            if game.ended:
                ended[game.ended] = ended.get(game.ended, 0) + 1

                for ending in endings:
                    if ending["key"] == game.ended:
                        for index, card in enumerate(ending.get("cards", [])):
                            if game.holds(card.get("when", "")):
                                cards[(ending["key"], index)] = cards.get((ending["key"], index), 0) + 1

                break

    # --- what nobody came to ---

    missed = []

    for name, place in sorted(places.items()):
        for person in place["people"]:
            if ("person", name, person["name"], person.get("when", "")) not in SEEN:
                missed.append("{}: {} was never there to be talked to ({})".format(name, person["name"], person.get("when", "")))
                continue

            for index, line in enumerate(person.get("lines", [])):
                key = line.get("id", index)

                if ("line", name, person["name"], key) not in SEEN:
                    if key not in SAID_BY_CODE:
                        missed.append("{}: {} never said '{}' ({})".format(name, person["name"], key, line.get("when", "") if line.get("opens") else "led to"))

                    continue

                for answer in line.get("answers", []):
                    if ("offered", name, person["name"], key, answer.get("words", "")) not in SEEN:
                        missed.append("{}: {}, '{}': never offered \"{}\" ({})".format(name, person["name"], key, answer.get("words", "")[:50], answer.get("when", "")))
                    elif ("answer", name, person["name"], key, answer.get("words", "")) not in SEEN:
                        missed.append("{}: {}, '{}': offered and never given \"{}\" (needs {})".format(name, person["name"], key, answer.get("words", "")[:50], answer.get("needs", "")))

        for door in place["doors"]:
            if ("door", name, door.get("prompt", "?")) not in SEEN:
                missed.append("{}: the way '{}' was never taken ({} {})".format(name, door.get("prompt", "?"), door.get("when", ""), door.get("needs", "")))

        for thing in place.get("things", []):
            if thing.get("gone") and ("gone", name, thing.get("model", "?"), thing["gone"]) not in SEEN:
                missed.append("{}: the thing '{}' was never gone ({})".format(name, thing.get("model", "?"), thing["gone"]))

    for what, count in sorted(SEEN.items(), key=lambda one: str(one[0])):
        if what[0] == "out of its time":
            missed.append("{}: {} said '{}' {} times when it was not its time ({}): somebody with nothing else to say says their first line, whatever it asks".format(what[1], what[2], what[3], count, what[4]))

    for index, rule in enumerate(rules):
        if rule.get("does") and not rule.get("old") and ("rule", index) not in SEEN:
            missed.append("a rule never came about: {}".format(rule.get("when", "")))

    for lot in lots:
        if ("lot", lot["mark"]) not in SEEN:
            missed.append("the lot '{}' was never put up ({})".format(lot["mark"], lot.get("when", "")))

    for mission in missions:
        steps = sorted(step[0] for step in mission.get("steps", []))
        came = sorted(what[2] for what in SEEN if what[0] == "mission" and what[1] == mission["key"])

        for index, step in enumerate(steps):
            until = steps[index + 1] if index + 1 < len(steps) else 10 ** 9

            if not any(step <= figure < until for figure in came):
                missed.append("mission {} ({}): its step {} was never come to (it came to {})".format(mission["key"], mission.get("name", ""), step, came))

    for ending in endings:
        if ending["key"] not in ended:
            missed.append("the ending '{}' was never come to".format(ending["key"]))
            continue

        for index, card in enumerate(ending.get("cards", [])):
            if (ending["key"], index) not in cards:
                missed.append("the ending '{}': a card was never told ({}): \"{}\"".format(ending["key"], card.get("when", ""), card.get("words", "")[:50]))

    for line in missed:
        print("[walk_town_story] " + line)

    print("[walk_town_story] {} games of {} things done: {} endings come to ({}); {} things nobody came to".format(
        games, things, sum(ended.values()), ", ".join("{} {}".format(key, count) for key, count in sorted(ended.items())), len(missed)))

    return 0


if __name__ == "__main__":
    sys.exit(main())
