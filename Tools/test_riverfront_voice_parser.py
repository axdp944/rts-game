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


class RiverfrontRadioAndBrainTests(unittest.TestCase):
    def test_format_radio_spoken_digits_and_over_out(self) -> None:
        from riverfront_radio_tts import format_radio_spoken

        s = format_radio_spoken("Actual, Alpha 1, solid copy grid AB 14 19, DShK spotted, over")
        self.assertIn("Alpha one", s)
        self.assertIn("Alpha Bravo, one, four... one, niner", s)
        self.assertIn("heavy machine gun", s)
        self.assertTrue(s.endswith(". Over."))

        s6 = format_radio_spoken("Steel Rain, fire mission 143 128, out.")
        self.assertIn("one, four, three... one, two, eight", s6)
        self.assertTrue(s6.endswith(". Out."))

    def test_streaming_radio_handset_continuity(self) -> None:
        import numpy as np
        from riverfront_radio_tts import PLAYBACK_RATE, StreamingRadioHandset

        hs = (380.0, 3150.0, 1780.0, 1.55, 0.0)  # Zero noise floor for exact seam continuity check
        t = np.arange(PLAYBACK_RATE, dtype=np.float32) / float(PLAYBACK_RATE)
        tone = 0.22 * np.sin(2.0 * np.pi * 620.0 * t) + 0.12 * np.sin(2.0 * np.pi * 1240.0 * t)

        dsp_one = StreamingRadioHandset(hs, seed=101)
        one_shot = dsp_one.process_chunk(tone, PLAYBACK_RATE)

        dsp_chunked = StreamingRadioHandset(hs, seed=101)
        chunks = [dsp_chunked.process_chunk(tone[i : i + 6000], PLAYBACK_RATE) for i in range(0, len(tone), 6000)]
        stitched = np.concatenate(chunks)

        self.assertEqual(stitched.dtype, np.dtype("<i2"))
        self.assertEqual(len(stitched), len(one_shot))
        # Check no seam pop/click at any 6000-sample chunk boundary!
        for seam in (6000, 12000, 18000):
            jump = abs(int(stitched[seam]) - int(stitched[seam - 1]))
            ref_jump = abs(int(one_shot[seam]) - int(one_shot[seam - 1]))
            self.assertLess(abs(jump - ref_jump), 450, f"Audible seam jump at sample {seam}: {jump} vs {ref_jump}")
        self.assertGreater(int(np.max(np.abs(stitched))), 2000)

    def test_sanitize_orders_rejects_out_of_bounds_and_bad_actions(self) -> None:
        from riverfront_tactical_brain import sanitize_orders

        state = {
            "grid_min": [10, 10],
            "grid_max": [19, 18],
            "allies": [{"callsign": "ALPHA 1"}, {"callsign": "BRAVO 1"}],
        }
        raw = [
            {"callsign": "alpha 1", "action": "suppress", "grid": "14 12", "feature": "treeline", "posture": ""},
            {"callsign": "BRAVO 1", "action": "move", "grid": "99 99", "feature": "", "posture": ""},
            {"callsign": "BRAVO 1", "action": "nuke_everything", "grid": "14 12", "feature": "", "posture": ""},
            {"callsign": "BRAVO 1", "action": "smoke", "grid": "152134", "feature": "", "posture": ""},
        ]
        clean = sanitize_orders(raw, state)
        self.assertEqual(len(clean), 2)
        self.assertEqual(clean[0]["callsign"], "ALPHA 1")
        self.assertEqual(clean[0]["grid"], "14 12")
        self.assertEqual(clean[1]["action"], "smoke")
        self.assertEqual(clean[1]["grid"], "152 134")

    def test_deterministic_readback_handles_fallback_and_refusal(self) -> None:
        from riverfront_tactical_brain import deterministic_readback

        unit, msg, _urg = deterministic_readback(
            {"unit": "ALPHA 1", "ok": True, "grid": "AB 14 12", "spot": "NO HOUSE -> OPT: TREELINE", "intent": "MOVE"},
            {"allies": [{"callsign": "ALPHA 1", "pinned": False, "suppressed": False, "wia": 0}]},
        )
        self.assertEqual(unit, "ALPHA 1")
        self.assertIn("negative house", msg.lower())
        self.assertIn("treeline", msg.lower())
        self.assertTrue(msg.endswith("Out."))

        _u2, msg2, _urg2 = deterministic_readback(
            {"unit": "MORTAR 1", "ok": False, "grid": "AB 14 12", "reason": "MORTAR 1 is deployed — undeploy before moving"},
            {},
        )
        self.assertIn("undeploy", msg2.lower())
        self.assertTrue(msg2.endswith("Over."))

    def test_tactical_brain_strict_mode_never_emits_orders_offline(self) -> None:
        from riverfront_tactical_brain import TacticalBrain

        brain = TacticalBrain(enable_llm=False)
        state = {
            "paused": False,
            "autonomy_mode": "strict",
            "allies": [{"callsign": "ALPHA 1", "grid4": "14 12", "pinned": True, "wia": 1}],
            "enemies": [{"callsign": "DSHK 1", "type": "dshk", "grid4": "15 12"}],
        }
        dec = brain.evaluate_tactical_trigger({"unit": "ALPHA 1", "trigger": "pinned"}, state)
        self.assertIsNotNone(dec)
        assert dec is not None
        self.assertEqual(dec.orders, [])
        self.assertTrue(dec.urgent)
        self.assertIn("14 12", dec.radio_reply)

    def test_has_spoken_words_filters_empty_and_noise(self) -> None:
        from riverfront_voice_commander import has_spoken_words

        self.assertFalse(has_spoken_words(""))
        self.assertFalse(has_spoken_words("   ... ! ? "))
        self.assertFalse(has_spoken_words("a"))
        self.assertTrue(has_spoken_words("Alpha 1, move to 14 12."))

    def test_attack_spotted_enemy_callsign_resolves_instantly(self) -> None:
        state = {
            "enemies": [
                {"callsign": "CINDER 2", "grid4": "15 14", "grid6": "154 142"},
                {"callsign": "DSHK 1", "grid4": "15 12", "grid6": "152 124"},
            ]
        }
        a = parse_voice_order("Alpha 1, attack Cinder two!", state=state)
        self.assertEqual(a.action, "assault")
        self.assertEqual(a.callsign, "ALPHA 1")
        self.assertEqual(a.grid, "1514")
        self.assertEqual(a.precision_m, 50)

        sm = parse_voice_order("Bravo 1, pop smoke on DShK 1.", state=state)
        self.assertEqual(sm.action, "smoke")
        self.assertEqual(sm.callsign, "BRAVO 1")
        self.assertEqual(sm.grid, "152124")
        self.assertEqual(sm.precision_m, 5)

        lb = parse_voice_order("Longbow 1, move to high ground at 13 15.")
        self.assertEqual(lb.callsign, "LONGBOW 1")
        self.assertEqual(lb.feature, "high_ground")

        # Phonetic Whisper mishearings ("Center 2", "Sender to", "Dushka 1") must STILL resolve deterministically!
        for misheard in ("Alpha 1, attack Center 2.", "Alpha 1, attack Sender to", "Alpha 1, engage Senter 2"):
            m = parse_voice_order(misheard, state=state)
            self.assertEqual(m.action, "assault", msg=misheard)
            self.assertEqual(m.grid, "1514", msg=misheard)
            self.assertEqual(m.error, "", msg=misheard)

        dshk = parse_voice_order("Bravo 1, suppress Dushka 1.", state=state)
        self.assertEqual(dshk.action, "suppress")
        self.assertEqual(dshk.grid, "152124")

    def test_on_audio_ready_fires_even_when_tts_off(self) -> None:
        from riverfront_radio_tts import RealtimeRadioSpeaker

        sp = RealtimeRadioSpeaker(backend="off")
        fired: list[bool] = []
        sp.speak("ALPHA 1", "Copy.", on_audio_ready=lambda: fired.append(True))
        self.assertEqual(fired, [True])

    def test_has_prebaked_for_order_matches_routine_single_orders(self) -> None:
        from riverfront_radio_tts import RealtimeRadioSpeaker

        sp = RealtimeRadioSpeaker(backend="off")
        sp.backend = "qwen3"
        if not sp._ack_bank:
            self.skipTest("Pre-baked ack bank not generated yet")
        self.assertTrue(sp.has_prebaked_for_order("ALPHA 1", "assault"))
        self.assertTrue(sp.has_prebaked_for_order("BRAVO 1", "move", "treeline"))
        self.assertFalse(sp.has_prebaked_for_order("ROVER 1", "withdraw"))

    def test_pick_ack_bank_intent_routes_routine_vs_dynamic(self) -> None:
        from riverfront_tactical_brain import pick_ack_bank_intent

        u, key, _urg = pick_ack_bank_intent({"unit": "ALPHA 1", "ok": True, "intent": "ASSAULT [AGGRESSIVE]", "spot": "OPT: TREELINE"}, {})
        self.assertEqual((u, key), ("ALPHA 1", "assault"))

        u2, key2, _urg2 = pick_ack_bank_intent({"unit": "ALPHA 1", "ok": True, "intent": "MOVE", "spot": "TREELINE"}, {})
        self.assertEqual((u2, key2), ("ALPHA 1", "move_treeline"))

        # Landmark fallback and deployed-mortar refusal must route to live dynamic speech (intent_key == "")
        _u3, key3, _urg3 = pick_ack_bank_intent({"unit": "ALPHA 1", "ok": True, "intent": "MOVE", "spot": "NO HOUSE -> OPT: TREELINE"}, {})
        self.assertEqual(key3, "")
        _u4, key4, _urg4 = pick_ack_bank_intent({"unit": "MORTAR 1", "ok": False, "reason": "MORTAR 1 is deployed — undeploy first"}, {})
        self.assertEqual(key4, "")

    def test_speak_prebaked_never_crosses_squad_voices(self) -> None:
        from riverfront_radio_tts import RealtimeRadioSpeaker

        sp = RealtimeRadioSpeaker(backend="off")
        sp.backend = "qwen3"  # Exercise queue lookup without starting worker or playing audio
        if not sp._ack_bank:
            self.skipTest("Pre-baked ack bank not generated yet")
        self.assertTrue(sp.speak_prebaked("ALPHA 1", "assault", urgent=True))
        self.assertTrue(sp.speak_prebaked("LONGBOW 1", "move_treeline"))
        self.assertTrue(sp.speak_prebaked("ROVER 1", "move_urgent"))  # falls back within ROVER to move_calm
        self.assertFalse(sp.speak_prebaked("ROVER 1", "withdraw"))   # never speaks Alpha 1's voice for Rover!


if __name__ == "__main__":
    unittest.main()
