"""Unit tests for Tools/riverfront_voice_parser.py covering Phase 2 & Phase 3 voice orders."""

from __future__ import annotations

import sys
import unittest
from pathlib import Path

TOOLS_DIR = Path(__file__).resolve().parent
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

from riverfront_voice_parser import parse_voice_order


class RiverfrontVoiceParserTests(unittest.TestCase):
    def test_4_digit_move_numeric(self) -> None:
        o = parse_voice_order("Alpha 1, move to grid 14 12.")
        self.assertEqual(o.action, "move")
        self.assertEqual(o.callsign, "ALPHA 1")
        self.assertEqual(o.grid, "1412")
        self.assertEqual(o.precision_m, 50)
        self.assertEqual(o.feature, "")
        self.assertEqual(o.error, "")

    def test_6_digit_move_spoken_words_with_niner(self) -> None:
        o = parse_voice_order("Bravo one, advance to grid one four three one two niner, over.")
        self.assertEqual(o.action, "move")
        self.assertEqual(o.callsign, "BRAVO 1")
        self.assertEqual(o.grid, "143129")
        self.assertEqual(o.precision_m, 5)

    def test_landmark_treeline_and_house_at_4_digit_grid(self) -> None:
        t = parse_voice_order("Alpha 1, move to the treeline at 14 12.")
        self.assertEqual(t.action, "move")
        self.assertEqual(t.callsign, "ALPHA 1")
        self.assertEqual(t.grid, "1412")
        self.assertEqual(t.feature, "treeline")
        self.assertEqual(t.precision_m, 50)

        h = parse_voice_order("Bravo 1, move to the house at 1513.")
        self.assertEqual(h.action, "move")
        self.assertEqual(h.callsign, "BRAVO 1")
        self.assertEqual(h.grid, "1513")
        self.assertEqual(h.feature, "house")

        w = parse_voice_order("Alpha 1, take and hold the stone wall at 16 14.")
        self.assertEqual(w.action, "take_and_hold")
        self.assertEqual(w.grid, "1614")
        self.assertEqual(w.feature, "wall")

        hg = parse_voice_order("Sniper 1, move to high ground in 13 15.")
        self.assertEqual(hg.action, "move")
        self.assertEqual(hg.callsign, "SNIPER 1")
        self.assertEqual(hg.grid, "1315")
        self.assertEqual(hg.feature, "high_ground")

    def test_take_and_hold_with_alpha_bravo_prefix(self) -> None:
        o = parse_voice_order("Alpha 1, take and hold grid reference alpha bravo 18 52.")
        self.assertEqual(o.action, "take_and_hold")
        self.assertEqual(o.callsign, "ALPHA 1")
        self.assertEqual(o.grid, "1852")
        self.assertEqual(o.precision_m, 50)
        self.assertEqual(o.posture, "tactical")

    def test_assault_and_hold_uses_aggressive_advance(self) -> None:
        o = parse_voice_order("Bravo 1, seize and hold grid alpha bravo 147 128.")
        self.assertEqual(o.action, "take_and_hold")
        self.assertEqual(o.callsign, "BRAVO 1")
        self.assertEqual(o.grid, "147128")
        self.assertEqual(o.precision_m, 5)
        self.assertEqual(o.posture, "aggressive")

    def test_odd_digit_grid_fails_loudly(self) -> None:
        o = parse_voice_order("Take and hold grid reference alpha bravo 123.")
        self.assertEqual(o.action, "unknown")
        self.assertIn("3 digits", o.error)

    def test_selected_unit_when_callsign_omitted(self) -> None:
        o = parse_voice_order("Move to grid twenty four thirty one.")
        self.assertEqual(o.action, "move")
        self.assertEqual(o.callsign, "")
        self.assertEqual(o.grid, "2431")

    def test_all_squads_bound_and_flank(self) -> None:
        o = parse_voice_order("All squads, bound to grid 28 34.")
        self.assertEqual(o.action, "bound")
        self.assertEqual(o.callsign, "ALL")
        self.assertEqual(o.grid, "2834")

    def test_sniper_stealth_recon(self) -> None:
        o = parse_voice_order("Sniper 1, stealth recon grid 195 420.")
        self.assertEqual(o.action, "stealth_move")
        self.assertEqual(o.callsign, "SNIPER 1")
        self.assertEqual(o.grid, "195420")
        self.assertEqual(o.posture, "stealth")

    def test_withdraw_and_suppress(self) -> None:
        w = parse_voice_order("Charlie 1, fall back to grid 14 22.")
        self.assertEqual(w.action, "withdraw")
        self.assertEqual(w.callsign, "CHARLIE 1")
        self.assertEqual(w.grid, "1422")

        s = parse_voice_order("Alpha 1, suppress grid 32 45.")
        self.assertEqual(s.action, "suppress")
        self.assertEqual(s.callsign, "ALPHA 1")
        self.assertEqual(s.grid, "3245")

    def test_mortar_fire_mission_and_deploy_undeploy(self) -> None:
        f = parse_voice_order("Steel Rain, fire mission grid 284 342, over.")
        self.assertEqual(f.action, "mortar_area")
        self.assertEqual(f.grid, "284342")

        t = parse_voice_order("Mortar 1, targeted fire grid 28 34.")
        self.assertEqual(t.action, "mortar_targeted")
        self.assertEqual(t.grid, "2834")

        u = parse_voice_order("Mortar 1, pack up and undeploy.")
        self.assertEqual(u.action, "mortar_undeploy")

        d = parse_voice_order("Mortar 1, deploy tubes.")
        self.assertEqual(d.action, "mortar_deploy")

    def test_halt_hold_and_postures(self) -> None:
        self.assertEqual(parse_voice_order("Alpha 1, halt!").action, "halt")
        h = parse_voice_order("Bravo 1, hold position.")
        self.assertEqual(h.action, "hold_position")
        self.assertEqual(h.posture, "defensive")
        p = parse_voice_order("Alpha 1, switch to aggressive posture.")
        self.assertEqual(p.action, "posture")
        self.assertEqual(p.posture, "aggressive")

    def test_unrecognized_returns_error(self) -> None:
        o = parse_voice_order("hello testing microphone check")
        self.assertEqual(o.action, "unknown")
        self.assertTrue(len(o.error) > 0)


if __name__ == "__main__":
    unittest.main()
