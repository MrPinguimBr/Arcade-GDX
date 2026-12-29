#!/usr/bin/env python3
"""Grand Prix and conquest progress through the local server: python3 tests/test_progress.py"""
import json, os, sys, tempfile, unittest

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from agdx import server  # noqa: E402

ACCESS = "0" * 19 + "1"
PLAYER = [ACCESS, 100001, 0, "1", 1, "TEST"] + [0] * 24 + ["JPN"]


def save(race, result):
    return [100001, "1", 0, "18.16", list(PLAYER), [[], [], [], 0, 0, 0, 0], race, result, [[]], 0, "", [0] * 4, ""]


# the four races of issue #54, as the game sent them
ISSUE_54 = [save([0, 0, 0, 0, 0, 0], [1, 0, 0, 0, 0, 1, 0]),
            save([0, 0, 0, 0, 1, 0], [1, 0, 0, 0, 0, 2, 0]),
            save([0, 0, 0, 1, 0, 0], [1, 0, 0, 0, 1, 1, 0]),
            save([0, 0, 0, 1, 1, 0], [1, 0, 0, 0, 1, 2, 0])]


class Progress(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        old = server.CARDS, server.LOG, server.STATE["card"]
        self.addCleanup(lambda: (setattr(server, "CARDS", old[0]), setattr(server, "LOG", old[1]),
                                 server.STATE.update(card=old[2])))
        server.CARDS, server.LOG = tmp.name, os.path.join(tmp.name, "server.log")
        server.STATE["card"] = ACCESS
        self.write()

    def write(self, **more):
        with open(os.path.join(server.CARDS, "card.json"), "w", encoding="utf-8") as f:
            json.dump({"access_code": ACCESS, "amid": 100001, "registered": True, **more}, f)

    def play(self, *saves):
        for s in saves:
            server.HANDLERS["/player/saveData"]("", s)

    def loaded(self):
        """{(class, cup, round): (place, help)} as the game gets it back."""
        rounds = server.HANDLERS["/player/getData"]("", [])[4]
        self.assertTrue(all(len(r) == 8 for r in rounds))
        self.assertEqual(len({tuple(r[1:4]) for r in rounds}), len(rounds))
        return {tuple(r[1:4]): (r[5], r[6]) for r in rounds}

    def test_issue_54(self):
        self.play(*ISSUE_54)
        self.assertEqual(self.loaded(), {(0, 0, 0): (1, 0), (0, 0, 1): (1, 0), (0, 0, 2): (6, 0),
                                         (0, 1, 0): (1, 0), (0, 1, 1): (1, 0), (0, 1, 2): (6, 0)})

    def test_lost_race_opens_nothing_and_keeps_the_help(self):
        self.play(save([0, 0, 0, 0, 0, 0], [5, 2, 0, 0, 0, 0, 0]))
        self.assertEqual(self.loaded(), {(0, 0, 0): (5, 2)})
        self.play(save([0, 0, 0, 0, 0, 0], [2, 0, 0, 0, 0, 1, 0]))
        self.assertEqual(self.loaded(), {(0, 0, 0): (2, 0), (0, 0, 1): (6, 0)})

    def test_last_round_and_replay(self):
        self.play(save([0, 0, 2, 21, 3, 0], [1, 0, 0, 0, 0, 0, 0]), save([0, 0, 2, 21, 3, 0], [4, 1, 0, 0, 0, 0, 0]))
        self.assertEqual(self.loaded(), {(2, 21, 3): (1, 1)})

    def test_other_modes_are_not_grand_prix(self):
        self.play(save([1, 0, 0, 0, 0, 0], [1, 0, 0, 0, 0, 0, 0]))
        self.assertEqual(self.loaded(), {})

    def test_card_of_an_older_version(self):
        # 1.0.24 took the help counter for the class: this entry would open 150cc
        self.write(grand_prix={"2,0,0": [0, 2, 0, 0, 0, 1, 0, 0]}, data={"player_save": ISSUE_54[3]})
        want = {(0, 1, 1): (1, 0), (0, 1, 2): (6, 0)}
        self.assertEqual(self.loaded(), want)
        self.assertEqual(self.loaded(), want)

    def test_conquest_places(self):
        get = lambda: server.HANDLERS["/judgement/getData"]("", [])[1][4]
        put = lambda name, places: server.HANDLERS[name]("", [100001, "1", 0, "", [0, 0, 0, 0, 0, [], [], places]])
        self.assertEqual(get(), "0")                        # a new player: the game fills in place 6
        put("/judgement/saveData", "1" + "6" * 49)
        self.assertEqual(get(), "1" + "6" * 49)
        put("/judgement/saveData", "0" * 50)                # left over from 1.0.24 or older
        self.assertEqual(get(), "1" + "6" * 49)
        server.STATE["card"] = None                         # sent again at the next start, no card read yet
        put("/judgement/saveDataDl", "12" + "6" * 48)
        server.STATE["card"] = ACCESS
        self.assertEqual(get(), "12" + "6" * 48)

    def test_counts_for_titles(self):
        get = lambda: server.HANDLERS["/judgement/getData"]("", [])[1][:4]
        put = lambda *d: server.HANDLERS["/judgement/saveData"]("", [100001, "1", 0, "", [*d, "6" * 50]])
        self.assertEqual(get(), [[], [], [], []])
        put(0, 1, 9, 4, 3, [[7, 2], [-1, 5]], [[1, 0, 99, 4]])      # -1: an empty item slot
        put(0, 1, 10, 5, 1, [[7, 3], [8, 1]], [[1, 0, 101, 4], [2, 0, 1, 0]])
        self.assertEqual(get(), [[[0, 1, 10]], [[4, 3], [5, 1]], [[7, 3], [8, 1]], [[1, 0, 101, 4], [2, 0, 1, 0]]])
        put(20, 0, 1, 30, 1, [[134, 1]], [[20, 0, 1, 1]])           # past the end of the game's tables
        self.assertEqual(get()[0], [[0, 1, 10]])
        self.assertEqual([len(x) for x in get()], [1, 2, 2, 2])

    def test_guest_does_not_write_to_a_new_card(self):
        with open(os.path.join(server.CARDS, "card.json"), "w", encoding="utf-8") as f:
            json.dump({"access_code": ACCESS}, f)           # made in the window, no player yet
        server.HANDLERS["/judgement/saveData"]("", [-1, "1", 0, "", [0, 0, 0, 0, 0, [], [], "1" * 50]])
        self.assertEqual(server.load_cards()[0].keys() & {"area_places", "counts"}, set())


if __name__ == "__main__":
    unittest.main()
