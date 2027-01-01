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

    def test_redleg_mortar_and_steel_rain_artillery(self) -> None:
        # Fast streamlined artillery fire mission: "[Callsign], fire mission. Grid [grid]." (default HE)
        sr = parse_voice_order("Steel Rain, fire mission. Grid 284 342.")
        self.assertEqual(sr.action, "artillery_fire")
        self.assertEqual(sr.callsign, "STEEL RAIN")
        self.assertEqual(sr.grid, "284342")
        self.assertEqual(sr.ammo, "HE")

        sr_he = parse_voice_order("Steel Rain, fire mission, HE, grid 16 14.")
        self.assertEqual(sr_he.action, "artillery_fire")
        self.assertEqual(sr_he.grid, "1614")
        self.assertEqual(sr_he.ammo, "HE")

        # Proceed after 2 spotting rounds with NO adjustment: "[Callsign] Fire for effect"
        sr_ffe = parse_voice_order("Steel Rain, fire for effect.")
        self.assertEqual(sr_ffe.action, "artillery_ffe")
        self.assertEqual(sr_ffe.callsign, "STEEL RAIN")

        rl_ffe = parse_voice_order("Redleg, fire for effect.")
        self.assertEqual(rl_ffe.action, "mortar_ffe")
        self.assertEqual(rl_ffe.callsign, "REDLEG")

        # OT-line adjustments in increments of 100 (Left/Right & Add/Drop relative to Observer OT line!)
        ot1 = parse_voice_order("Steel Rain, right 100, add 200.")
        self.assertEqual(ot1.action, "artillery_adjust")
        self.assertEqual(ot1.callsign, "STEEL RAIN")
        self.assertEqual(ot1.shift_right, 100)
        self.assertEqual(ot1.shift_add, 200)

        ot2 = parse_voice_order("Redleg, left two hundred, drop one hundred.")
        self.assertEqual(ot2.action, "mortar_adjust")
        self.assertEqual(ot2.callsign, "REDLEG")
        self.assertEqual(ot2.shift_right, -200)
        self.assertEqual(ot2.shift_add, -100)

        waiting_rl = {"redleg_arty": {"active": True, "awaiting_adjustment": True}, "offmap_arty": {"active": False, "awaiting_adjustment": False}}
        ot_ctx = parse_voice_order("Left a hundred, add 300.", state=waiting_rl)
        self.assertEqual(ot_ctx.action, "mortar_adjust")
        self.assertEqual(ot_ctx.shift_right, -100)
        self.assertEqual(ot_ctx.shift_add, 300)
        bare_ffe = parse_voice_order("Fire for effect.", state=waiting_rl)
        self.assertEqual(bare_ffe.action, "mortar_ffe")

        sr_adj = parse_voice_order("Steel Rain, shift fire to grid 17 15.")
        self.assertEqual(sr_adj.action, "artillery_adjust")
        self.assertEqual(sr_adj.callsign, "STEEL RAIN")
        self.assertEqual(sr_adj.grid, "1715")

        active_state = {
            "offmap_arty": {"ready": False, "active": True, "can_correct": True, "target_grid": "16 14"},
            "enemies": [{"callsign": "CINDER 3", "grid4": "18 15", "grid6": "184 152"}],
        }
        sr_enemy_adj = parse_voice_order("Steel Rain, correct next barrage onto Cinder 3.", state=active_state)
        self.assertEqual(sr_enemy_adj.action, "artillery_adjust")
        self.assertEqual(sr_enemy_adj.grid, "184152")

        gen_adj = parse_voice_order("Correct the next barrage to grid 18 15.", state=active_state)
        self.assertEqual(gen_adj.action, "artillery_adjust")
        self.assertEqual(gen_adj.callsign, "STEEL RAIN")
        self.assertEqual(gen_adj.grid, "1815")

        sr_cancel = parse_voice_order("Steel Rain, check fire!")
        self.assertEqual(sr_cancel.action, "artillery_cancel")
        self.assertEqual(sr_cancel.callsign, "STEEL RAIN")

        # Organic Light Mortar ("Redleg" / "Mortar 1")
        rl = parse_voice_order("Redleg, fire mission grid 284 342.")
        self.assertEqual(rl.action, "mortar_area")
        self.assertEqual(rl.callsign, "REDLEG")
        self.assertEqual(rl.grid, "284342")
        self.assertEqual(rl.ammo, "HE")

        rl_dep = parse_voice_order("Redleg 1, deploy tubes.")
        self.assertEqual(rl_dep.action, "mortar_deploy")
        self.assertEqual(rl_dep.callsign, "REDLEG 1")

        # Task Force Commander HQ callsign extraction
        hq_tf = parse_voice_order("Combine HQ 1, Alpha 1, and Redleg 1 as Delta 4.")
        self.assertEqual(hq_tf.action, "form_task_force")
        self.assertIn("HQ 1", hq_tf.members)
        self.assertIn("ALPHA 1", hq_tf.members)
        self.assertIn("REDLEG 1", hq_tf.members)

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

    def test_task_force_voice_management_and_addressing(self) -> None:
        from riverfront_voice_parser import build_dynamic_whisper_prompt, find_addressed_task_force

        f1 = parse_voice_order("Combine Alpha 1 and Mortar 1 as Delta 4.")
        self.assertEqual(f1.action, "form_task_force")
        self.assertEqual(f1.callsign, "DELTA 4")
        self.assertEqual(f1.members, ["ALPHA 1", "MORTAR 1"])

        f2 = parse_voice_order("Rename group 1 to Echo two.")
        self.assertEqual(f2.action, "form_task_force")
        self.assertEqual(f2.callsign, "ECHO 2")
        self.assertEqual(f2.slot, 1)

        d1 = parse_voice_order("Disband Delta 4.")
        self.assertEqual(d1.action, "disband_task_force")
        self.assertEqual(d1.callsign, "DELTA 4")

        state = {
            "task_forces": [
                {"slot": 1, "callsign": "DELTA 4", "lead_unit": "ALPHA 1", "members": []},
            ]
        }

        # Phonetic Whisper variant "Delta for" resolves to active Task Force DELTA 4
        hit = find_addressed_task_force("Delta for, take and hold grid 15 14.", state)
        self.assertIsNotNone(hit)
        self.assertEqual(hit["callsign"], "DELTA 4")

        prompt = build_dynamic_whisper_prompt(state)
        self.assertIn("DELTA 4", prompt)

    def test_task_force_cortex_always_active_and_ack_routing(self) -> None:
        from riverfront_tactical_brain import TacticalBrain, compact_state_for_prompt, pick_task_force_ack_intent

        state = {
            "autonomy_mode": "strict",
            "suspected_enemy_front": {"axis_dir": "east", "rear_dir": "west", "front_grid": "16 14", "intel_basis": "spotted"},
            "task_forces": [
                {"slot": 1, "callsign": "DELTA 4", "lead_unit": "ALPHA 1", "members": []},
            ],
            "allies": [{"callsign": "ALPHA 1", "grid4": "14 14"}],
            "enemies": [{"callsign": "CINDER 2", "grid4": "15 14"}],
        }
        compact = compact_state_for_prompt(state)
        self.assertEqual(compact["suspected_enemy_front"]["rear_dir"], "west")
        self.assertEqual(len(compact["task_forces"]), 1)

        # Offline Task Force support-threatened trigger still fires as DELTA 4 even when global autonomy_mode=strict
        brain = TacticalBrain(enable_llm=False)
        dec = brain.evaluate_tactical_trigger(
            {"unit": "ALPHA 1", "task_force": "DELTA 4", "force_initiative": True, "trigger": "tf_support_threatened"},
            state,
        )
        self.assertIsNotNone(dec)
        self.assertEqual(dec.reply_unit, "DELTA 4")
        self.assertEqual(dec.task_force, "DELTA 4")
        self.assertTrue(dec.urgent)

        self.assertEqual(pick_task_force_ack_intent([{"action": "take_and_hold"}, {"action": "mortar_area"}]), "tf_assault")
        self.assertEqual(pick_task_force_ack_intent([{"action": "take_and_hold"}, {"action": "move"}]), "tf_take_and_hold")
        self.assertEqual(pick_task_force_ack_intent([{"action": "move"}, {"action": "mortar_undeploy"}]), "tf_move")
        self.assertEqual(pick_task_force_ack_intent([{"action": "withdraw"}]), "tf_withdraw")

        # Click-order offline fallback must move frontline forward, Humvee to clear high_ground, packed mortar 1 grid rear,
        # and undeploy a deployed mortar that is >180m behind the new objective!
        tf_state = {
            "grid_min": [10, 10], "grid_max": [19, 18],
            "suspected_enemy_front": {"axis_dir": "east", "rear_dir": "west", "front_grid": "17 14"},
            "allies": [
                {"callsign": "ALPHA 1", "type": "infantry", "grid4": "12 14"},
                {"callsign": "JACKAL 1", "type": "humvee", "grid4": "12 13"},
                {"callsign": "MORTAR 1", "type": "mortar", "grid4": "10 14", "mortar_state": "deployed"},
            ],
            "task_forces": [{
                "slot": 1, "callsign": "DELTA 1", "lead_unit": "ALPHA 1",
                "members": [
                    {"callsign": "ALPHA 1", "role": "frontline", "grid4": "12 14", "mortar_state": ""},
                    {"callsign": "JACKAL 1", "role": "mobile_escort", "grid4": "12 13", "mortar_state": ""},
                    {"callsign": "MORTAR 1", "role": "fire_support", "grid4": "10 14", "mortar_state": "deployed", "dist_to_obj_m": 240},
                ],
            }],
        }
        fb_dec = brain.interpret_task_force_click_order(
            {"task_force": "DELTA 1", "intent": "move", "grid": "15 14"},
            tf_state,
        )
        self.assertEqual(len(fb_dec.orders), 3)
        self.assertEqual(fb_dec.orders[0]["callsign"], "ALPHA 1")
        self.assertEqual(fb_dec.orders[0]["grid"], "15 14")
        self.assertEqual(fb_dec.orders[1]["callsign"], "JACKAL 1")
        self.assertEqual(fb_dec.orders[1]["feature"], "high_ground")  # Clear LOS standoff, never behind a wall!
        self.assertEqual(fb_dec.orders[2]["callsign"], "MORTAR 1")
        self.assertEqual(fb_dec.orders[2]["action"], "mortar_undeploy")  # Displace far-behind deployed mortar!

        # Mortar state-machine trust boundary: never spam deploy when already deployed, never flip mid-undeploy,
        # never stop a walking packed mortar, and never abort an active barrage unless threatened!
        from riverfront_tactical_brain import sanitize_orders
        lock_state = {
            "grid_min": [10, 10], "grid_max": [19, 18],
            "allies": [
                {"callsign": "MORTAR 1", "type": "mortar", "grid4": "14 14", "mortar_state": "deployed", "moving": False},
                {"callsign": "MORTAR 2", "type": "mortar", "grid4": "14 15", "mortar_state": "undeploying", "moving": False},
                {"callsign": "MORTAR 3", "type": "mortar", "grid4": "14 16", "mortar_state": "packed", "moving": True},
            ],
        }
        res_locks = sanitize_orders([
            {"callsign": "MORTAR 1", "action": "mortar_deploy", "grid": "", "feature": "", "posture": ""},
            {"callsign": "MORTAR 2", "action": "mortar_deploy", "grid": "", "feature": "", "posture": ""},
            {"callsign": "MORTAR 3", "action": "mortar_deploy", "grid": "", "feature": "", "posture": ""},
            {"callsign": "MORTAR 1", "action": "mortar_undeploy", "grid": "", "feature": "", "posture": ""},
        ], lock_state, mortar_firing=True)
        self.assertEqual(res_locks, [])  # All 4 illegal/redundant mortar state transitions dropped cleanly!

        # Post-LLM freshness gate: cancel stale mortar/suppress on cleared grid (19 17) & stale battle eval if enemies died!
        from riverfront_tactical_brain import pick_cortex_ack_intent, validate_orders_against_live_state
        live_after_1917_clear = {
            "grid_min": [10, 10], "grid_max": [20, 20],
            "allies": [
                {"callsign": "ALPHA 1", "type": "infantry", "grid4": "16 16"},
                {"callsign": "LONGBOW 4", "type": "sniper", "grid4": "15 17"},
                {"callsign": "MORTAR 6", "type": "mortar", "grid4": "15 14", "mortar_state": "deployed"},
            ],
            "enemies": [{"callsign": "CINDER 9", "type": "infantry", "grid4": "18 12"}],
        }
        stale_orders = [
            {"callsign": "MORTAR 6", "action": "mortar_area", "grid": "19 17", "feature": "", "posture": ""},
            {"callsign": "ALPHA 1", "action": "suppress", "grid": "18 12", "feature": "", "posture": ""},
        ]
        fresh = validate_orders_against_live_state(stale_orders, live_after_1917_clear, had_hostiles_at_start=True, is_battle_eval=True)
        self.assertEqual(len(fresh), 1)
        self.assertEqual(fresh[0]["callsign"], "ALPHA 1")  # 19 17 mortar dropped, live 18 12 suppress kept!

        # If ALL enemies died while LLM was thinking, drop the entire stale firefight eval!
        live_empty = dict(live_after_1917_clear, enemies=[])
        self.assertEqual(
            validate_orders_against_live_state(stale_orders, live_empty, had_hostiles_at_start=True, is_battle_eval=True),
            [],
        )
        self.assertEqual(pick_cortex_ack_intent("tf_mortar_packed", [{"action": "move"}]), "tf_mortar_move")
        self.assertEqual(pick_cortex_ack_intent("tf_battle_eval", [{"action": "bound"}, {"action": "suppress"}]), "tf_flank")
        self.assertEqual(pick_cortex_ack_intent("tf_battle_eval", [{"action": "withdraw"}]), "tf_breaking_contact")

        # Positional tuple JSON expansion ([callsign, action, grid, feature, posture])
        from riverfront_tactical_brain import _expand_compact_orders
        expanded = _expand_compact_orders([
            ["ALPHA 1", "move", "16 15", "treeline", "tactical"],
            ["MORTAR 6", "mortar_undeploy", "", "", ""],
        ])
        self.assertEqual(expanded[0], {"callsign": "ALPHA 1", "action": "move", "grid": "16 15", "feature": "treeline", "posture": "tactical"})

        # Off-map Steel Rain state-machine & friendly-fire safety boundaries + Redleg vs Steel Rain ack routing
        from riverfront_tactical_brain import pick_ack_bank_intent
        arty_ready_state = {
            "grid_min": [10, 10], "grid_max": [20, 20],
            "allies": [{"callsign": "ALPHA 1", "type": "infantry", "grid4": "14 14"}],
            "enemies": [{"callsign": "CINDER 1", "type": "infantry", "grid4": "17 15"}],
            "offmap_arty": {"ready": True, "active": False, "can_correct": False, "target_grid": ""},
        }
        arty_safe = sanitize_orders([
            {"callsign": "STEEL RAIN", "action": "artillery_fire", "grid": "14 14", "feature": "", "posture": ""},  # Friendly grid -> BLOCKED!
            {"callsign": "STEEL RAIN", "action": "artillery_fire", "grid": "17 15", "feature": "", "posture": ""},  # Hostile grid -> ALLOWED!
            {"callsign": "STEEL RAIN", "action": "artillery_adjust", "grid": "17 15", "feature": "", "posture": ""},  # Not active -> BLOCKED!
        ], arty_ready_state)
        self.assertEqual(len(arty_safe), 1)
        self.assertEqual(arty_safe[0]["action"], "artillery_fire")
        self.assertEqual(arty_safe[0]["grid"], "17 15")

        arty_active_state = dict(arty_ready_state, offmap_arty={
            "ready": False, "active": True, "can_correct": True, "target_grid": "16 14",
        })
        arty_shift = sanitize_orders([
            {"callsign": "STEEL RAIN", "action": "artillery_adjust", "grid": "16 14", "feature": "", "posture": ""},  # Same grid -> NO-OP dropped!
            {"callsign": "STEEL RAIN", "action": "artillery_adjust", "grid": "17 15", "feature": "", "posture": ""},  # New hostile grid -> ALLOWED!
        ], arty_active_state)
        self.assertEqual(len(arty_shift), 1)
        self.assertEqual(arty_shift[0]["action"], "artillery_adjust")
        self.assertEqual(arty_shift[0]["grid"], "17 15")

        self.assertEqual(pick_cortex_ack_intent("tf_arty_adjust_window", [{"action": "artillery_adjust"}]), "tf_arty_shift")
        self.assertEqual(pick_cortex_ack_intent("tf_battle_eval", [{"action": "artillery_fire"}]), "tf_arty_call")
        self.assertEqual(pick_ack_bank_intent({"unit": "REDLEG 1", "ok": True, "intent": "MORTAR DEPLOYING"}, {})[:2], ("REDLEG", "mortar_deploy"))
        self.assertEqual(pick_ack_bank_intent({"unit": "STEEL RAIN", "ok": True, "intent": "ARTILLERY ADJUST"}, {})[:2], ("STEEL RAIN", "artillery_adjust"))

        # Fix-and-bombard deconfliction: if infantry assaults the same hostile grid Steel Rain is shelling,
        # infantry automatically converts to standoff suppress while Steel Rain's 155mm call is preserved!
        deconf = sanitize_orders([
            {"callsign": "ALPHA 1", "action": "assault", "grid": "17 15", "feature": "treeline", "posture": "aggressive"},
            {"callsign": "STEEL RAIN", "action": "artillery_fire", "grid": "17 15", "feature": "", "posture": ""},
        ], arty_ready_state)
        self.assertEqual(len(deconf), 2)
        self.assertEqual(deconf[0]["action"], "suppress")
        self.assertEqual(deconf[1]["action"], "artillery_fire")

        # FFE confirmation allowed strictly when awaiting_adjustment == True
        arty_wait_state = dict(arty_ready_state, offmap_arty={
            "ready": False, "active": True, "awaiting_adjustment": True, "can_correct": True, "target_grid": "17 15",
        })
        ffe_ok = sanitize_orders([{"callsign": "STEEL RAIN", "action": "artillery_ffe", "grid": "", "feature": "", "posture": ""}], arty_wait_state)
        self.assertEqual(len(ffe_ok), 1)
        self.assertEqual(ffe_ok[0]["action"], "artillery_ffe")
        ffe_blocked = sanitize_orders([{"callsign": "STEEL RAIN", "action": "artillery_ffe", "grid": "", "feature": "", "posture": ""}], arty_ready_state)
        self.assertEqual(ffe_blocked, [])
        self.assertEqual(expanded[1]["action"], "mortar_undeploy")

    def test_zero_enemy_blind_arty_blocked_and_sniper_hq_trust_boundaries(self) -> None:
        from riverfront_tactical_brain import (
            TacticalBrain,
            _choose_sniper_overwatch_grid,
            _reconcile_tf_radio_reply,
            sanitize_orders,
        )

        # 1. Zero-enemy map: MOVE click excludes STEEL RAIN from schema, and sanitize_orders blocks blind artillery/mortar!
        empty_enemy_state = {
            "grid_min": [10, 10], "grid_max": [19, 18],
            "suspected_enemy_front": {"axis_dir": "east", "rear_dir": "west", "front_grid": "17 14"},
            "offmap_arty": {"ready": True, "active": False, "can_correct": False, "target_grid": ""},
            "allies": [
                {"callsign": "ALPHA 1", "type": "infantry", "grid4": "11 14"},
                {"callsign": "HQ 1", "type": "command_hq", "grid4": "11 14"},
                {"callsign": "LONGBOW 1", "type": "sniper", "grid4": "11 13"},
                {"callsign": "REDLEG 1", "type": "mortar", "grid4": "10 14", "mortar_state": "deployed"},
            ],
            "enemies": [],
            "task_forces": [{
                "slot": 1, "callsign": "DELTA 1", "lead_unit": "HQ 1",
                "members": [
                    {"callsign": "ALPHA 1", "role": "frontline", "grid4": "11 14"},
                    {"callsign": "HQ 1", "role": "command_hq", "grid4": "11 14"},
                    {"callsign": "LONGBOW 1", "role": "recon_overwatch", "grid4": "11 13"},
                    {"callsign": "REDLEG 1", "role": "fire_support", "grid4": "10 14", "mortar_state": "deployed", "dist_to_obj_m": 260},
                ],
            }],
        }
        brain = TacticalBrain(enable_llm=False)
        _ctx, callsigns = brain._build_tf_context(empty_enemy_state["task_forces"][0], empty_enemy_state, "16 16", include_offmap_arty=False)
        self.assertNotIn("STEEL RAIN", callsigns)
        blind_arty = sanitize_orders([
            {"callsign": "STEEL RAIN", "action": "artillery_fire", "grid": "17 14", "feature": "", "posture": ""},
            {"callsign": "REDLEG 1", "action": "mortar_area", "grid": "17 14", "feature": "", "posture": ""},
        ], empty_enemy_state, require_spotted_for_indirect=True)
        self.assertEqual(blind_arty, [])

        # Offline click fallback moves HQ to rear cover AND moves sniper with tactical posture (NEVER stealth_move!)
        fb = brain.interpret_task_force_click_order({"task_force": "DELTA 1", "intent": "move", "grid": "16 16"}, empty_enemy_state)
        by_cs = {o["callsign"]: o for o in fb.orders}
        self.assertIn("HQ 1", by_cs)
        self.assertEqual(by_cs["HQ 1"]["grid"], "15 16")
        self.assertEqual(by_cs["HQ 1"]["posture"], "defensive")
        self.assertEqual(by_cs["LONGBOW 1"]["action"], "move")
        self.assertEqual(by_cs["LONGBOW 1"]["posture"], "tactical")

        # 2. Sniper trust boundaries during combat:
        #    (a) Never walk into/adjacent to spotted hostiles (auto-clamps to safe standoff >= 2 grids away!)
        #    (b) Never lock into stealth_move/Hold Fire
        #    (c) Hold still on tf_battle_eval when sniper already has LOS & safe 125-370m standoff!
        combat_state = {
            "grid_min": [10, 10], "grid_max": [19, 18],
            "suspected_enemy_front": {"axis_dir": "east", "rear_dir": "west", "front_grid": "17 15"},
            "allies": [
                {"callsign": "ALPHA 1", "type": "infantry", "grid4": "15 15"},
                {"callsign": "LONGBOW 1", "type": "sniper", "grid4": "13 16", "moving": False},
                {"callsign": "REDLEG 1", "type": "mortar", "grid4": "11 15", "mortar_state": "deployed", "moving": False},
            ],
            "enemies": [
                {"callsign": "CINDER 1", "type": "infantry", "grid4": "17 15"},
                {"callsign": "CINDER 2", "type": "infantry", "grid4": "17 14"},
            ],
            "task_forces": [{
                "slot": 1, "callsign": "DELTA 1", "lead_unit": "ALPHA 1",
                "members": [
                    {"callsign": "ALPHA 1", "role": "frontline", "grid4": "15 15"},
                    {"callsign": "LONGBOW 1", "role": "recon_overwatch", "grid4": "13 16", "has_los": False, "nearest_threat_m": 210, "threatened": False, "moving": False},
                    {"callsign": "REDLEG 1", "role": "fire_support", "grid4": "11 15", "mortar_state": "deployed", "threatened": False, "nearest_threat_m": 290},
                ],
            }],
        }
        # Suicidal move onto 16 15 (adjacent to CINDER 1 at 17 15!) must redirect to safe standoff >= 2 grids away!
        clamped = sanitize_orders([
            {"callsign": "LONGBOW 1", "action": "stealth_move", "grid": "16 15", "feature": "treeline", "posture": "stealth"},
        ], combat_state, trigger_kind="tf_battle_eval")
        self.assertEqual(len(clamped), 1)
        self.assertEqual(clamped[0]["action"], "move")
        self.assertEqual(clamped[0]["posture"], "tactical")
        ge, gn = int(clamped[0]["grid"][:2]), int(clamped[0]["grid"][3:5])
        self.assertGreater(max(abs(ge - 17), abs(gn - 15)), 1)
        self.assertGreater(max(abs(ge - 17), abs(gn - 14)), 1)

        # When sniper ALREADY has LOS & safe standoff (210m), battle_eval must NOT interrupt it (nor emit hold_position)!
        combat_state["task_forces"][0]["members"][1]["has_los"] = True
        held = sanitize_orders([
            {"callsign": "LONGBOW 1", "action": "move", "grid": "14 17", "feature": "high_ground", "posture": "tactical"},
            {"callsign": "LONGBOW 1", "action": "hold_position", "grid": "", "feature": "", "posture": ""},
        ], combat_state, trigger_kind="tf_battle_eval")
        self.assertEqual(held, [])

        # 3. Safe mortar (290m away) must NEVER be undeployed on tf_support_threatened, and screening infantry never uses stealth_move!
        thr_orders = sanitize_orders([
            {"callsign": "REDLEG 1", "action": "mortar_undeploy", "grid": "", "feature": "", "posture": ""},
            {"callsign": "ALPHA 1", "action": "stealth_move", "grid": "16 15", "feature": "treeline", "posture": "stealth"},
        ], combat_state, trigger_kind="tf_support_threatened")
        self.assertEqual(len(thr_orders), 1)
        self.assertEqual(thr_orders[0]["callsign"], "ALPHA 1")
        self.assertEqual(thr_orders[0]["action"], "move")
        self.assertEqual(thr_orders[0]["posture"], "tactical")

        # Radio caption claiming "mortar undeployed" when mortar order was dropped must be rewritten truthfully!
        fixed_reply = _reconcile_tf_radio_reply("Alpha 1 screens, mortar undeployed. Over.", thr_orders, "DELTA 1")
        self.assertNotIn("undeploy", fixed_reply.lower())
        self.assertIn("ALPHA 1", fixed_reply)

        # _choose_sniper_overwatch_grid always maintains >= 2 grids standoff from all hostiles
        ovw = _choose_sniper_overwatch_grid(combat_state["task_forces"][0], combat_state)
        self.assertTrue(len(ovw) == 5)
        oe, on = int(ovw[:2]), int(ovw[3:5])
        self.assertGreater(max(abs(oe - 17), abs(on - 15)), 1)

        # 4. Blind stationary suppress on frontline infantry with los==False converts to forward advance instead of freezing 120m back!
        los_state = dict(combat_state)
        los_state["allies"] = list(combat_state["allies"]) + [{"callsign": "HQ 1", "type": "command_hq", "grid4": "14 15"}]
        los_state["task_forces"] = [{
            "slot": 1, "callsign": "DELTA 1", "lead_unit": "HQ 1",
            "members": [
                {"callsign": "ALPHA 1", "role": "frontline", "grid4": "14 15", "has_los": False},
                {"callsign": "HQ 1", "role": "command_hq", "grid4": "14 15"},
            ],
        }]
        adv_orders = sanitize_orders([
            {"callsign": "ALPHA 1", "action": "suppress", "grid": "17 15", "feature": "", "posture": ""},
            {"callsign": "HQ 1", "action": "move", "grid": "17 15", "feature": "cover", "posture": "defensive"},  # Walking into hostiles -> clamped rear!
        ], los_state, trigger_kind="tf_support_threatened")
        by_u = {o["callsign"]: o for o in adv_orders}
        self.assertEqual(by_u["ALPHA 1"]["action"], "move")
        self.assertEqual(by_u["ALPHA 1"]["grid"], "16 15")
        self.assertIn("HQ 1", by_u)
        hq_e, hq_n = int(by_u["HQ 1"]["grid"][:2]), int(by_u["HQ 1"]["grid"][3:5])
        self.assertGreater(max(abs(hq_e - 17), abs(hq_n - 15)), 1)

        # Caption mentioning "Mortar FFE" when no mortar order survived must be rewritten truthfully!
        fixed_m = _reconcile_tf_radio_reply("Mortar FFE on 15 16, suppress on high ground. Over.", [by_u["ALPHA 1"]], "DELTA 1")
        self.assertNotIn("mortar", fixed_m.lower())

    def test_doctrine_constraints_and_6tuple_expansion(self) -> None:
        from riverfront_tactical_brain import _expand_compact_orders, sanitize_orders

        state = {
            "grid_min": [10, 10], "grid_max": [19, 18],
            "allies": [
                {"callsign": "ALPHA 1", "type": "infantry", "grid4": "14 15"},
                {"callsign": "LONGBOW 4", "type": "sniper", "grid4": "12 16"},
                {"callsign": "HQ 3", "type": "command_hq", "grid4": "13 15"},
            ],
            "enemies": [{"callsign": "CINDER 1", "type": "infantry", "grid4": "18 15"}],
            "task_forces": [{
                "slot": 1, "callsign": "DELTA 1", "lead_unit": "HQ 3",
                "members": [
                    {"callsign": "ALPHA 1", "role": "frontline", "grid4": "14 15"},
                    {"callsign": "LONGBOW 4", "role": "recon_overwatch", "grid4": "12 16"},
                    {"callsign": "HQ 3", "role": "command_hq", "grid4": "13 15"},
                ],
            }],
        }
        expanded = _expand_compact_orders([
            ["ALPHA 1", "hold_position", "", "", "defensive", "hold_strict"],
            ["LONGBOW 4", "move", "14 17", "high_ground", "tactical", ""],
            ["HQ 3", "move", "14 15", "cover", "defensive", ""],
        ])
        clean = sanitize_orders(expanded, state)
        by_u = {o["callsign"]: o for o in clean}
        self.assertEqual(by_u["ALPHA 1"]["doctrine"], "hold_strict")
        self.assertEqual(by_u["ALPHA 1"]["leash_m"], 0)
        self.assertFalse(by_u["ALPHA 1"]["allow_ordnance"])
        # Blank doctrines infer exact role defaults (sniper -> overwatch 120m pullback; HQ -> hq_rear 125m pullback)
        self.assertEqual(by_u["LONGBOW 4"]["doctrine"], "overwatch")
        self.assertEqual(by_u["LONGBOW 4"]["pullback_m"], 120)
        self.assertEqual(by_u["LONGBOW 4"]["priority"], "heavy")
        self.assertEqual(by_u["HQ 3"]["doctrine"], "hq_rear")
        self.assertEqual(by_u["HQ 3"]["pullback_m"], 125)
        # Indirect fire orders never carry movement doctrines
        m_orders = sanitize_orders([
            {"callsign": "REDLEG 5", "action": "mortar_area", "grid": "18 15", "feature": "", "posture": "", "doctrine": "flank_free"},
        ], {**state, "allies": state["allies"] + [{"callsign": "REDLEG 5", "type": "mortar", "grid4": "11 15", "mortar_state": "deployed"}]})
        self.assertEqual(len(m_orders), 1)
        self.assertNotIn("doctrine", m_orders[0])

    def test_tf_two_way_radio_chatter_matches_orders_and_contacts(self) -> None:
        from riverfront_tactical_brain import (
            build_tf_contact_chatter,
            build_tf_field_report_chatter,
            build_tf_order_chatter,
        )

        state = {
            "task_forces": [{
                "slot": 1, "callsign": "DELTA 1", "lead_unit": "HQ 3",
                "members": [
                    {"callsign": "HQ 3", "role": "command_hq"},
                    {"callsign": "ALPHA 1", "role": "frontline"},
                    {"callsign": "LONGBOW 4", "role": "recon_overwatch"},
                ],
            }]
        }
        orders = [
            {"callsign": "HQ 3", "action": "move", "grid": "15 15", "feature": "cover", "posture": "defensive", "doctrine": "hq_rear"},
            {"callsign": "ALPHA 1", "action": "assault", "grid": "17 15", "feature": "treeline", "posture": "aggressive", "doctrine": "assault_push"},
            {"callsign": "LONGBOW 4", "action": "move", "grid": "14 17", "feature": "high_ground", "posture": "tactical", "doctrine": "overwatch"},
        ]
        exchanges = build_tf_order_chatter("DELTA 1", "HQ 3", orders, state, intent="attack")
        self.assertEqual(len(exchanges), 2)
        self.assertEqual(exchanges[0]["voice_unit"], "HQ 3")
        self.assertEqual(exchanges[0]["display_callsign"], "DELTA 1 -> ALPHA 1")
        self.assertEqual(exchanges[0]["channel"], "DELTA 1")
        self.assertEqual(exchanges[0]["net_tag"], "TF")
        self.assertIn("17 15", exchanges[0]["caption"])
        self.assertIn("LONGBOW 4 overwatch 14 17", exchanges[0]["caption"])
        self.assertTrue(exchanges[0]["caption"].endswith("Over."))
        self.assertEqual(exchanges[1]["voice_unit"], "ALPHA 1")
        self.assertEqual(exchanges[1]["display_callsign"], "ALPHA 1 -> DELTA 1")
        self.assertIn("17 15", exchanges[1]["caption"])
        self.assertTrue(exchanges[1]["caption"].endswith("Out."))

        # Initial Contact report -> spotter reports enemy type, bearing, grid, range + HQ solid copy
        contacts = build_tf_contact_chatter({
            "task_force": "DELTA 1", "spotter": "LONGBOW 4",
            "enemy_type": "dshk", "enemy_grid": "18 15",
            "bearing": "east", "dist_m": 216, "count": 1,
        })
        self.assertEqual(len(contacts), 2)
        self.assertEqual(contacts[0]["voice_unit"], "LONGBOW 4")
        self.assertIn("heavy machine gun", contacts[0]["caption"].lower())
        self.assertIn("18 15", contacts[0]["caption"])
        self.assertIn("220 meters", contacts[0]["caption"])
        self.assertEqual(contacts[1]["voice_unit"], "HQ 1")

        # 0ms C++ micro-autonomy field report
        fr = build_tf_field_report_chatter({
            "task_force": "DELTA 1", "unit": "LONGBOW 4",
            "kind": "auto_pullback", "target_grid": "13 17", "dist_m": 108,
        })
        self.assertIsNotNone(fr)
        assert fr is not None
        self.assertEqual(fr["voice_unit"], "LONGBOW 4")
        self.assertIn("110 meters", fr["caption"])
        self.assertIn("13 17", fr["caption"])

        # HQ pullback broadcasts to all Task Force elements rather than addressing itself!
        hq_fr = build_tf_field_report_chatter({
            "task_force": "DELTA 1", "unit": "HQ 3",
            "kind": "auto_pullback", "target_grid": "14 15", "dist_m": 115,
        })
        self.assertIsNotNone(hq_fr)
        assert hq_fr is not None
        self.assertEqual(hq_fr["display_callsign"], "DELTA 1 -> ALL")
        self.assertIn("All DELTA 1 elements", hq_fr["caption"])

    def test_radio_channel_filtering_and_distinct_locked_voices(self) -> None:
        from riverfront_radio_tts import RealtimeRadioSpeaker

        sp = RealtimeRadioSpeaker(backend="off")
        sp.backend = "qwen3"  # Exercise channel queue logic without starting audio thread
        # Distinct locked voices for HQ vs ALPHA 1 vs ALPHA 2 vs LONGBOW
        self.assertNotEqual(sp.resolve_persona("HQ 3").calm_instruct, sp.resolve_persona("ALPHA 1").calm_instruct)
        self.assertNotEqual(sp.resolve_persona("ALPHA 1").calm_instruct, sp.resolve_persona("ALPHA 2").calm_instruct)
        self.assertNotEqual(sp.resolve_persona("ALPHA 1").calm_instruct, sp.resolve_persona("LONGBOW 4").calm_instruct)

        # Tune to DELTA 1 -> accepts DELTA 1 TF chatter, drops ECHO 2 TF chatter, always accepts CMD NET
        sp.set_tuned_channel("DELTA 1")
        sp.speak("ALPHA 1", "Actual, Delta 1 copy. Out.", channel="", net_tag="CMD", priority=2)
        sp.speak("HQ 3", "Alpha 1, Delta 1, move 16 15. Over.", channel="DELTA 1", net_tag="TF", priority=1)
        sp.speak("ALPHA 1", "Delta 1, Alpha 1, copy 16 15. Out.", channel="DELTA 1", net_tag="TF", priority=1)
        sp.speak("HQ 5", "Bravo 1, Echo 2, move 12 12. Over.", channel="ECHO 2", net_tag="TF", priority=1)
        # Immediate repeat of identical 2-line TF exchange is deduped cleanly!
        sp.speak("HQ 3", "Alpha 1, Delta 1, move 16 15. Over.", channel="DELTA 1", net_tag="TF", priority=1)
        sp.speak("ALPHA 1", "Delta 1, Alpha 1, copy 16 15. Out.", channel="DELTA 1", net_tag="TF", priority=1)
        self.assertEqual(sp._queue.qsize(), 3)  # 1 CMD + 2 DELTA 1 TF jobs; ECHO 2 & duplicate pair were dropped!

        # Switching tuned channel to ECHO 2 immediately flushes queued DELTA 1 TF jobs while preserving CMD job!
        sp.set_tuned_channel("ECHO 2")
        self.assertEqual(sp._queue.qsize(), 1)
        rem = sp._queue.get_nowait()
        assert rem is not None
        self.assertEqual(rem.net_tag, "CMD")

    def test_dynamic_dialogue_feature_flag_schemas_and_validation(self) -> None:
        from riverfront_tactical_brain import (
            _extract_dynamic_tf_exchange,
            build_compact_click_schema,
            build_compact_tf_trigger_schema,
        )

        # FAST mode schema (dynamic_dialogue=False) must NOT add tx/rx/tu tokens!
        fast_click = build_compact_click_schema(["ALPHA 1", "HQ 3"], dynamic_dialogue=False)
        self.assertEqual(fast_click["required"], ["o"])
        self.assertNotIn("tx", fast_click["properties"])

        # DYNAMIC mode schema (dynamic_dialogue=True) adds tu/tx/rx inside the same single LLM call!
        dyn_click = build_compact_click_schema(["ALPHA 1", "HQ 3", "STEEL RAIN"], dynamic_dialogue=True)
        self.assertIn("tx", dyn_click["required"])
        self.assertIn("rx", dyn_click["required"])
        self.assertNotIn("STEEL RAIN", dyn_click["properties"]["tu"]["enum"])

        dyn_trig = build_compact_tf_trigger_schema(["ALPHA 1", "LONGBOW 4"], dynamic_dialogue=True)
        self.assertIn("tx", dyn_trig["properties"])
        self.assertIn("rx", dyn_trig["properties"])

        state = {
            "task_forces": [{
                "callsign": "DELTA 1",
                "members": [
                    {"callsign": "HQ 3", "role": "command_hq"},
                    {"callsign": "ALPHA 1", "role": "frontline"},
                    {"callsign": "LONGBOW 4", "role": "recon_overwatch"},
                ],
            }]
        }
        orders = [
            {"callsign": "ALPHA 1", "action": "assault", "grid": "17 15"},
            {"callsign": "HQ 3", "action": "move", "grid": "15 15"},
        ]
        # Truthful bespoke exchange passes validation & appends radio endings cleanly
        tu, tx, rx = _extract_dynamic_tf_exchange(
            {"tu": "ALPHA 1", "tx": "Alpha 1, Delta 1, hit that treeline at 17 15 hard", "rx": "Delta 1, Alpha 1, pushing 17 15 now"},
            orders, "DELTA 1", state,
        )
        self.assertEqual(tu, "ALPHA 1")
        self.assertTrue(tx.endswith("Over."))
        self.assertTrue(rx.endswith("Out."))

        # Rejects HQ self-address, unordered units, and hallucinated dropped mortar/155mm actions!
        self.assertEqual(_extract_dynamic_tf_exchange({"tu": "HQ 3", "tx": "HQ move 15 15", "rx": "Copy"}, orders, "DELTA 1", state), ("", "", ""))
        self.assertEqual(_extract_dynamic_tf_exchange({"tu": "LONGBOW 4", "tx": "Longbow move 14 17", "rx": "Copy"}, orders, "DELTA 1", state), ("", "", ""))
        self.assertEqual(_extract_dynamic_tf_exchange({"tu": "ALPHA 1", "tx": "Alpha 1, Steel Rain 155 inbound 17 15", "rx": "Copy"}, orders, "DELTA 1", state), ("", "", ""))


if __name__ == "__main__":
    unittest.main()
