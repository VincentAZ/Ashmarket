#!/usr/bin/env python3
"""Works out what every mark of the town's story can ever come to, from a new game, and says what can never be reached.

    python3 Tools/check_town_reach.py            prints what it finds; ends 1 if anything is found
    python3 Tools/check_town_reach.py -v         and what each mark can come to
    python3 Tools/check_town_reach.py j9 took.kilncart.out      what those marks can come to, and what sets them

Tools/check_town_story.py finds a mark that is read and never set. This finds the next thing the told tests cannot see,
since they begin part-way with marks set by hand: a mark that is set, but never to anything that what reads it asks for.
A line nobody can ever be said, an answer never offered, a way never open, a step of a piece of work never come to, a
card of an ending never told, a place nobody can walk into.

How: every mark begins at nought (or where the story starts it). Everything that can be done (an answer, a line, a way, a
rule of the story) is done if what it asks CAN hold with the marks as far as they are known to go, and what it does is
added to where its marks can go; round and round until nothing more is added. This errs one way only: it thinks more can
happen than can (it does not know that two things cannot both be so). So what it says can never be reached, cannot be;
what it does not say may still be unreachable.

What the game's own code works out or sets is in ANY below: add to it when the code learns another.
"""
import glob
import json
import os
import re
import sys

TOOLS = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, TOOLS)

import town_lists  # noqa: E402

# worked out by the game as they are read (ATownGameMode::GetMark), or set by its code: they may be anything
ANY = {"water", "day", "tow", "owns", "name", "fighter", "done", "bill", "bill.half", "bill.fifth", "price", "sable", "ended", "take.out", "dr4.out",
       "heat.cool", "sable.test", "fighter.test", "days.alone", "card", "champion"}
ANY_BEGINS = ("held.", "bag.", "robbed.", "done.")
ANY_ENDS = (".sold", ".to", ".went")

FOUGHT = ("beat", "take", "rob", "stand")
SIGNS = (">=", "<=", "!=", "=", ">", "<")

# more figures than this for one mark, and it is taken to be able to be anything (a standing that goes up and down)
MANY = 48

# where a new game begins and the cage lets out; and where the game's own code takes the player (a taking, a yard)
BEGINS_IN = ("Pool Street", "The Dead End", "The Yard")

# lines the game's own code goes to by name (a mugging; what a lender says of a loan): ATownGameMode
SAID_BY_CODE = {"mug", "lent", "limit", "clean", "empty", "paid", "nopage"}


def is_any(mark):
    return mark in ANY or mark.startswith(ANY_BEGINS) or mark.endswith(ANY_ENDS)


class Marks:
    def __init__(self, starts):
        self.can = {}
        self.starts = dict(starts)
        self.why = {}

    def of(self, mark):
        """The figures a mark can come to: a set, or None for anything."""
        if is_any(mark):
            return None

        if mark not in self.can:
            self.can[mark] = {self.starts.get(mark, 0)}

        return self.can[mark]

    def add(self, mark, figures, why):
        """True if that is news."""
        if is_any(mark):
            return False

        has = self.of(mark)

        if has is None:
            return False

        if figures is None or len(has | figures) > MANY:
            self.can[mark] = None
            self.why.setdefault(mark, []).append(("anything", why))
            return True

        new = figures - has

        if not new:
            return False

        has |= new

        for figure in sorted(new):
            self.why.setdefault(mark, []).append((figure, why))

        return True


def split(term):
    for sign in SIGNS:
        at = term.find(sign, 1)

        if at > 0:
            return term[:at], sign, term[at + len(sign):]

    return None


def meets(figure, sign, asked):
    return {">=": figure >= asked, "<=": figure <= asked, "!=": figure != asked, "=": figure == asked, ">": figure > asked, "<": figure < asked}[sign]


def can_hold(marks, *whens):
    """Whether everything asked can hold at once, as far as each mark alone can tell: (yes or no, the term that cannot)."""
    alone = {}

    for when in whens:
        for term in (when or "").split():
            either = term.split("|")

            if len(either) == 1:
                alone.setdefault(mark_of(term), []).append(term)
            elif not any(can_one(marks, one) for one in either):
                return False, term

    for mark, terms in alone.items():
        has = marks.of(mark)

        if has is None:
            continue

        if not any(all(one_holds(marks, term, figure) for term in terms) for figure in has):
            return False, " ".join(terms)

    return True, ""


def mark_of(one):
    if one.startswith("!"):
        return one[1:]

    parts = split(one)

    return parts[0] if parts else one


def one_holds(marks, one, figure):
    """Whether a term holds with its mark at that figure."""
    if one.startswith("!"):
        return figure == 0

    parts = split(one)

    if not parts:
        return figure != 0

    _, sign, asked = parts

    if asked.startswith("@"):
        other = marks.of(asked[1:])

        return other is None or any(meets(figure, sign, each) for each in other)

    return meets(figure, sign, int(asked))


def can_one(marks, one):
    has = marks.of(mark_of(one))

    return has is None or any(one_holds(marks, one, figure) for figure in has)


def do(marks, does, why, held=()):
    """Adds what something done can bring the marks to. True if any of it is news. 'held' is what was asked before it."""
    news = False

    for whole in (does or "").split():
        term = whole
        guarded = re.match(r"^\(([^)]*)\)(.*)$", whole)

        if guarded:
            if not can_hold(marks, guarded.group(1))[0]:
                continue

            term = guarded.group(2)

        verb = re.match(r"^(walk|lead|hand|end|dark|mend|sound):(.*)$", term)

        if verb:
            if verb.group(1) == "lead" and verb.group(2) != "*":
                news |= marks.add(verb.group(2), {1}, why)
            elif verb.group(1) == "end":
                news |= marks.add("ending." + verb.group(2), {1}, why)

            continue

        if term == "compose":
            continue

        found = re.match(r"^([A-Za-z_][A-Za-z0-9_.]*)(=|\+|-)(.*)$", term)

        if not found:
            continue

        mark, sign, figure = found.groups()
        has = marks.of(mark)

        if figure.startswith("?"):
            given = set(range(1, max(1, int(figure[1:])) + 1))
        elif figure.startswith("@"):
            other = re.match(r"^@([A-Za-z_][A-Za-z0-9_.]*?)(?:([+-])(\d+))?$", figure)
            source = marks.of(other.group(1)) if other else None
            more = (int(other.group(3)) * (1 if other.group(2) == "+" else -1)) if other and other.group(2) else 0
            given = None if source is None else {each + more for each in source}
        else:
            given = {int(figure)}

        if sign == "=":
            news |= marks.add(mark, given, why)
        elif has is None or given is None:
            news |= marks.add(mark, None, why)
        else:
            # (so much more or fewer than wherever it can be now, where what was asked of it lets it be)
            asked = [one for when in held for one in (when or "").split() if "|" not in one and mark_of(one) == mark]
            fro = {figure for figure in has if all(one_holds(marks, one, figure) for one in asked)} or has
            news |= marks.add(mark, {each + (more if sign == "+" else -more) for each in fro for more in given}, why)

    return news


def main():
    wanted = [word for word in sys.argv[1:] if not word.startswith("-")]
    loud = "-v" in sys.argv[1:]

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
    marks = Marks(story.get("starts", {}))
    rules = [(rule, "the story") for rule in story.get("always", [])] + [(rule, "mission " + mission.get("key", "?")) for mission in missions for rule in mission.get("always", [])]
    lots = [(lot, "mission " + mission.get("key", "?")) for mission in missions for lot in mission.get("lots", [])]

    reached = {name for name in BEGINS_IN if name in places}

    def lines_reached(person, place):
        """Which of somebody's lines can be said: (line, what was asked on the way to it)."""
        lines = person.get("lines", [])
        by_id = {line.get("id"): index for index, line in enumerate(lines)}
        got = {}

        for index, line in enumerate(lines):
            if (index == 0 and not line.get("opens")) or line.get("id") in SAID_BY_CODE:
                got[index] = (person.get("when", ""),)
            elif line.get("opens") and can_hold(marks, person.get("when", ""), line.get("when", ""))[0]:
                got[index] = (person.get("when", ""), line.get("when", ""))

        more = True

        while more:
            more = False

            for index in list(got):
                # (a line may go on to another by itself)
                onward = by_id.get(lines[index].get("next"))

                if onward is not None and onward not in got:
                    got[onward] = ()
                    more = True

                for answer in lines[index].get("answers", []):
                    after = by_id.get(answer.get("next"))

                    if after is not None and after not in got and can_hold(marks, *got[index], answer.get("when", ""), answer.get("needs", ""))[0]:
                        got[after] = ()
                        more = True

        return got

    news = True

    while news:
        news = False

        for rule, where in rules:
            if can_hold(marks, rule.get("when", ""))[0]:
                news |= do(marks, rule.get("does", ""), "a rule of " + where + ": " + rule.get("when", ""), (rule.get("when", ""),))

        for lot, where in lots:
            # (somebody put up at the Block under a mark: bought, they are held under it)
            if can_hold(marks, lot.get("when", ""))[0]:
                news |= marks.add(lot["mark"], {0, 1}, "a lot of " + where)

        for name in sorted(reached):
            place = places[name]

            # (what coming into the place does, every time: its guards are asked again as the marks grow)
            news |= do(marks, place.get("arrive_does", ""), "coming into " + name)

            for door in place["doors"]:
                if not can_hold(marks, door.get("when", ""), door.get("needs", ""))[0]:
                    continue

                why = "the way '{}' in {}".format(door.get("prompt", "?"), name)
                news |= do(marks, door.get("does", ""), why, (door.get("when", ""), door.get("needs", "")))

                if door.get("deed") == "go" and by_level.get(door.get("to"), door.get("to")) in places and by_level.get(door.get("to"), door.get("to")) not in reached:
                    reached.add(by_level.get(door.get("to"), door.get("to")))
                    news = True

            for person in place["people"]:
                if not can_hold(marks, person.get("when", ""))[0]:
                    continue

                lines = person.get("lines", [])

                for index, asked in lines_reached(person, name).items():
                    line = lines[index]
                    why = "{} in {}, '{}'".format(person["name"], name, line.get("id", index))
                    news |= do(marks, line.get("does", ""), why, asked)

                    for answer in line.get("answers", []):
                        if not can_hold(marks, *asked, answer.get("when", ""), answer.get("needs", ""))[0]:
                            continue

                        news |= do(marks, answer.get("does", ""), why + ", \"" + answer.get("words", "")[:40] + "\"", asked + (answer.get("when", ""), answer.get("needs", "")))

                        # (the game writes how it came out under whoever was gone for: ATownGameMode::SettleTaking.
                        # Fought, or taken: 1 down or taken, 2 dead, 3 the player was put down. Robbed or stood up to:
                        # only that they are dead, if they are.)
                        if answer.get("deed") in FOUGHT and person.get("taken"):
                            news |= marks.add(person["taken"], {1}, why + ", gone for")
                            news |= marks.add(person["taken"] + ".out", {1, 2, 3} if answer["deed"] in ("beat", "take") else {2}, why + ", gone for")

    # --- what can never be ---

    found = []

    for name in sorted(places):
        if name not in reached:
            found.append("{}: nobody can ever walk into it (no way to it can be open)".format(name))

    for name in sorted(reached):
        place = places[name]

        for door in place["doors"]:
            can, lacking = can_hold(marks, door.get("when", ""), door.get("needs", ""))

            if not can:
                found.append("{}: the way '{}' can never be open ({})".format(name, door.get("prompt", "?"), lacking))

        for thing in place.get("things", []):
            if thing.get("gone") and not can_hold(marks, thing["gone"])[0]:
                found.append("{}: the thing '{}' can never be gone ({})".format(name, thing.get("model", "?"), thing["gone"]))

        for person in place["people"]:
            can, lacking = can_hold(marks, person.get("when", ""))

            if not can:
                found.append("{}: {} can never be there ({})".format(name, person["name"], lacking))
                continue

            lines = person.get("lines", [])
            got = lines_reached(person, name)

            for index, line in enumerate(lines):
                if index not in got:
                    can, lacking = can_hold(marks, person.get("when", ""), line.get("when", "")) if line.get("opens") else (False, "nothing leads to it")
                    found.append("{}: {} can never say '{}' ({})".format(name, person["name"], line.get("id", index), lacking))
                    continue

                for answer in line.get("answers", []):
                    # (asked with whoever says it being there, and not with the line's own "when": what can be asked of
                    # somebody at any time is written into every line of theirs, and is rightly not offered in some)
                    can, lacking = can_hold(marks, person.get("when", ""), answer.get("when", ""), answer.get("needs", ""))

                    if not can:
                        found.append("{}: {}, '{}': the answer \"{}\" can never be given ({})".format(name, person["name"], line.get("id", index), answer.get("words", "")[:50], lacking))

    for rule, where in rules:
        can, lacking = can_hold(marks, rule.get("when", ""))

        # (a rule marked "old" is for a game kept by an earlier build, where a mark stood at what nothing sets any more)
        if not can and not rule.get("old"):
            found.append("a rule of {} can never come about: {} ({})".format(where, rule.get("when", ""), lacking))

    for lot, where in lots:
        can, lacking = can_hold(marks, lot.get("when", ""))

        if not can:
            found.append("the lot '{}' of {} can never be put up ({})".format(lot.get("mark", "?"), where, lacking))

    # everything else that asks something: what is called from the Block, an aside, a bidder, a line of a tally, a
    # partner's price, when somebody will not serve
    def asked(thing, where):
        if isinstance(thing, dict):
            for key, value in thing.items():
                if key in ("when", "partner") and isinstance(value, str):
                    can, lacking = can_hold(marks, value)

                    if not can:
                        yield "{}: something asks what can never hold: {} ({}): {}".format(where, value, lacking, json.dumps(thing, ensure_ascii=False)[:90])
                elif isinstance(value, (dict, list)):
                    yield from asked(value, where)
        elif isinstance(thing, list):
            for one in thing:
                yield from asked(one, where)

    for name in sorted(reached):
        found.extend(asked({key: value for key, value in places[name].items() if key not in ("people", "doors", "things")}, name))

        for person in places[name]["people"]:
            for key in ("partner", "shut"):
                if person.get(key) and can_hold(marks, person.get("when", ""))[0] and not can_hold(marks, person[key])[0]:
                    found.append("{}: {}: '{}' can never hold: {}".format(name, person["name"], key, person[key]))

    for mission in missions:
        found.extend(asked({key: value for key, value in mission.items() if key in ("tally", "lots")}, "mission " + mission.get("key", "?")))

    for mission in missions:
        key = mission.get("key", "?")
        has = marks.of(key)
        steps = sorted(step[0] for step in mission.get("steps", []))

        if has is None:
            continue

        for index, step in enumerate(steps):
            until = steps[index + 1] if index + 1 < len(steps) else 10 ** 9

            if not any(step <= figure < until for figure in has):
                found.append("mission {} ({}): its step {} is never come to (the mark can be {})".format(key, mission.get("name", ""), step, sorted(has)))

    for ending in endings:
        begun = marks.of("ending." + ending["key"])

        if begun is None or 1 not in begun:
            found.append("the ending '{}' is never begun (nothing that can be done says end:{})".format(ending["key"], ending["key"]))
            continue

        for card in ending.get("cards", []):
            can, lacking = can_hold(marks, card.get("when", ""))

            if not can:
                found.append("the ending '{}': a card can never be told ({}): \"{}\"".format(ending["key"], lacking, card.get("words", "")[:60]))

    # --- what a rule of the story undoes at once ---
    #
    # The rules are done straight after anything is done (ATownGameMode::ApplyAlways). So if everything a rule asks is
    # also asked by a line, and what the rule does makes that line's asking false, the line's time comes and is gone in
    # the same breath: nobody hears it. (Stoat, beaten down in "The vote", had a line for it that could never be said:
    # the rule that heard he was down also took him from where he stood. Found 4 December.)

    def set_plainly(does):
        for term in (does or "").split():
            plain = re.match(r"^([A-Za-z_][A-Za-z0-9_.]*)=(-?\d+)$", term)

            if plain:
                yield plain.group(1), int(plain.group(2))

    def undone(asked, where):
        terms = set(asked.split())

        for rule, whose in rules:
            needs = set(rule.get("when", "").split())

            if not needs or not needs <= terms:
                continue

            for mark, figure in set_plainly(rule.get("does", "")):
                for term in terms:
                    if "|" not in term and mark_of(term) == mark and not (split(term) and split(term)[2].startswith("@")) and not one_holds(marks, term, figure):
                        yield "{}: asks '{}', and a rule of {} undoes it at once ({} => {})".format(where, asked, whose, rule.get("when", ""), rule.get("does", "")[:70])

    for name in sorted(reached):
        place = places[name]

        for person in place["people"]:
            there = person.get("when", "")
            found.extend(undone(there, "{}: {} being there".format(name, person["name"])))

            for line in person.get("lines", []):
                if line.get("opens"):
                    found.extend(undone((there + " " + line.get("when", "")).strip(), "{}: {}, '{}'".format(name, person["name"], line.get("id", "?"))))

                for answer in line.get("answers", []):
                    if answer.get("when"):
                        found.extend(undone(" ".join(part for part in (there, line.get("when", "") if line.get("opens") else "", answer["when"]) if part),
                            "{}: {}, '{}', the answer \"{}\"".format(name, person["name"], line.get("id", "?"), answer.get("words", "")[:40])))

        for door in place["doors"]:
            found.extend(undone(door.get("when", ""), "{}: the way '{}'".format(name, door.get("prompt", "?"))))

        for thing in place.get("things", []):
            found.extend(undone(thing.get("gone", ""), "{}: the thing '{}' being gone".format(name, thing.get("model", "?"))))

    for ending in endings:
        for card in ending.get("cards", []):
            found.extend(undone(card.get("when", ""), "the ending '{}', a card".format(ending["key"])))

    found = sorted(set(found), key=found.index)

    if wanted:
        for mark in wanted:
            has = marks.of(mark)
            print("{} can be {}".format(mark, "anything" if has is None else sorted(has)))

            for figure, why in marks.why.get(mark, [])[:40]:
                print("    {} by {}".format(figure, why))

        return 0

    if loud:
        for mark in sorted(marks.can):
            has = marks.can[mark]
            print("{} = {}".format(mark, "anything" if has is None else sorted(has)))

    for line in found:
        print("[check_town_reach] " + line)

    print("[check_town_reach] {} places, {} of them reached, {} marks: {}".format(len(places), len(reached), len(marks.can), "nothing found" if not found else "{} found".format(len(found))))

    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main())
