# Visibility and fire superiority

Implementation and verification checklist. Keep Natural Valley unchanged. Use a dedicated QA level derived from its environment and run final field checks on Natural Valley. Exclude every other existing map from testing. Leave mortar behavior unchanged.

## 1. Establish the baseline

- Trace distances from unit specs through range checks, hit probability, AI, HUD and orders. The original scale counted two tactical metres per ground metre. Combat now matches the landscape ruler 1:1. This doubles physical infantry aimed and suppression ranges and changes distance-based accuracy, spotting and close combat thresholds without resizing the map. Some paths use raw coordinates. Record the current effective ranges before changing them. Use tactical metres for the agreed distances below and verify them against the player-facing ruler. Flag any resulting change to existing weapon reach explicitly. Avoid rescaling unrelated weapons or map geometry.
- Record existing behavior for acquisition, retained attack orders, patrol alerts, special attacks, fire and maneuver, suppression, aircraft and player fog. Include a hidden moving target to demonstrate any information leaks.
- Run map-independent ModernCombatRTS.Riverfront automation and record baseline frame time and unit counts on Natural Valley. Verify the launch level explicitly for every world test.

## 2. Build a repeatable VisibilityQA level

Duplicate the saved Natural Valley landscape into /Game/Maps/VisibilityQA with Tools/build_visibility_qa.py. Guard against writing to the original level or shared source assets. Reuse landscape height sampling, lighting, navigation and terrain LOS. Check map-name branches so QA uses the same runtime path. Omit normal spawns, ambient encounters and uncontrolled cover in test lanes. Verify ground heights against the rendered surface and reject obstructed calibration lanes.

Use simple test structures with known footprints and heights. Build visible walls, roofs, door openings and collision from the same dimensions used for sight and projectile tests. Include a low wall, a solid roofed block, a courtyard with a doorway and an offset alley. Use no existing building prefabs. Check that an observer can see through the doorway, beside the corner and over the low wall when exposed. Verify that a roof blocks an aircraft looking down.

Provide scenario selection, reset, fixed seeds, faction viewpoint and a developer-only overlay. Log time, observer, target, measured distance, obstruction, detection progress, report age, estimated position, fire authorization, pressure and order outcome. Keep ground truth out of player and AI decisions. Repeat runs with identical inputs and compare event traces before trusting the level.

| Test area | Acceptance check |
| --- | --- |
| Open measured lane | Test just below, at and above 30, 200, 275 and 350 tactical metres in both directions. Verify observation, aimed fire and area fire independently. |
| Compound | At less than 30 m a solid wall still blocks sight and direct fire. Firing behind it yields at most an audible estimate. Flanking changes directional protection. |
| Ridge and hollow | Moving across the crest changes LOS at the measured eye height. A hidden target moving down the reverse slope cannot be tracked. |
| Treeline | Compare edge, interior and intervening foliage with equal separation. Test stationary, moving, firing and displaced targets. |
| Smoke lane | Compare dense smoke at 5, 8, 10 and 30 m. Verify renewed observation after dissipation and no automatic reveal from movement alone. |
| Ambush crossing | Repeat the same approach with each posture, then with supporting fire, smoke and a protected withdrawal route. |
| Separated squads | One witness, one listener and one distant recipient. Check immediate Allied reports, delayed Taliban reports and independent sound cues. |
| Air corridor | Test canopy, roof, ridge and sensor arc exits. Confirm thermal-only contacts and frozen last positions during the five-second buffer. |

## 3. Implement in independently verifiable stages

1. **Observation.** Separate sensor range, target signature, geometric LOS and weapon eligibility. Use 360-degree ground observation, height-aware hard blockers, directional exposure, foliage depth, smoke, posture, movement, firing and vehicle signatures. Accumulate detection only within the effective threshold. Require immediate close detection inside 30 m except solid obstruction and dense smoke. Start dense smoke at 8 m. Sample a signed 1ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â€šÂ¬Ã…â€œ4 second variation around 10 seconds per firing episode. Test across frame rates and fixed seeds.
2. **Knowledge.** Maintain personal observation and faction reports for Hidden, Suspected, Located, Spotted and Lost Contact. Sound gives an uncertain area. Incoming fire can locate a source without identifying troops. Share Allied reports immediately and Taliban reports after 30 seconds using the original timestamp and position. Expand uncertainty with time and mobility. Expire stale information at 60 seconds from observation. Never overwrite fresher knowledge with an older report.
3. **Engagement and AI.** Use the same knowledge rules for manual orders, automatic fire, retained targets, pursuit, threat selection, flanking, grenades, aircraft and alerts. Aimed fire requires personal identification, weapon eligibility and a clear firing path. Shared or approximate contacts permit area fire at an estimate with dispersion and friendly-fire checks. Stop automatic suppression after 10 seconds without renewed contact or incoming fire. A wall stops rounds even if the report remains valid. Preserve existing accuracy and damage logic where applicable. Audit dedicated suppression damage separately.
4. **Postures and surprise.** Keep Tactical as default. Add Stealth and Aggressive alongside Defensive. Automate individual stance and cover selection. Allow independent fire discipline. Prepare Ambush after roughly six quiet seconds in suitable protection. Offer manual or 30/75/150 m triggers. Movement or firing ends readiness. Credible incoming fire cancels Hold Fire and permits retaliation after the surprise response. Detection alone does not cancel it. Test local cover seeking, finite smoke use and resuming interrupted orders.
5. **Fire superiority.** Extend existing pressure, pinning and recovery. Base pressure on actual incoming fire, nearby impacts, protection and sustained volume. Reduce exposed shooters, observation and return fire as pressure rises. Avoid counting the same loss again through damage multipliers. Test that shifting fire away permits recovery and that blind fire into empty ground has no effect on a displaced squad.
6. **Morale and leadership.** Separate temporary pressure from longer stress and casualty effects. Include leader loss, automatic succession, support, reconstitution and situational morale. Permit delayed or refused exposed advances, limited fallback when breaking and reduced effectiveness when pushing through fire. Always accept withdrawal. Repeated clicks cannot reroll a refusal. Defer surrender and forced advances.
7. **Player feedback and air observation.** Show friendly pressure, morale and order reasons, approximate observed enemy suppression, uncertain contacts and a movement preview based on known threats. Add automatic Apache thermal highlighting, wide sensor coverage and a five-second display buffer without live tracking through obstructions. Ground troops still require personal identification for aimed fire. Add rate-limited radio reports for suspected detection, thermal contacts, support and refusal using locked voice profiles.

## 4. Balance and release checks

| Infantry rule | Allied | Taliban |
| --- | ---: | ---: |
| Initial open observation | 350 m | 200 m |
| Aimed fire limit | 275 m | 200 m |
| Area fire limit | 275 m | 275 m |

At 250 m, Allied infantry can aim at an identified enemy. Taliban infantry can suppress a reported position and should evaluate closing under protection or withdrawing. Test against holding in good cover. At 180 m both can aim if personally observing.

Run `./Tools/test_visibility_qa.ps1 -Cases RangeClose,RangeCover` to compare two 250 m lanes with repeated firing signatures. Allied aimed volleys and grenadier launches are deferred for the first 40 seconds. In the open, a squad can use the reload interval to close toward an estimated 190 m, risking exposure in exchange for a chance at aimed fire. A protected squad can keep its cover and resume area fire. Personal identification is still required within 200 m. These checks measure authorization separately from hits.

Run `./Tools/test_visibility_qa.ps1 -Cases ValleyPatrol` for the opt-in 80-second Natural Valley field check. Two Allied squads approach on separate routes against an ambush squad and a patrol. Both receive withdrawal orders at 32 seconds. The test checks movement, contact, suppression and both final positions. It runs headless and does not measure rendered frame time.

### Area fire after contact loss

Automatic fire on reports shares the squad's normal volley timer, rifle participation, double taps and machine-gun rotation. Losing or regaining sight cannot reset that timer. Infantry near misses delay pressure decay by 1.5 seconds so staggered rounds can build pressure. A deliberate suppression order still uses rapid bursts every 0.62 seconds. On the same crossing, ordering suppression puts more fire on the suspected position to cover movement, at the cost of committing the squad to the volley and reload.

Run `./Tools/test_visibility_qa.ps1 -Cases Cadence,Located,LostLeft,LostRight,Renew,Wipe` to compare emitted rounds over equal eight-second windows before, during and after smoke, then check pressure, scatter, renewed contact and cancellation. Cadence exercises the firing and presentation paths without applying aimed volley damage.

On loss of contact, automatic fire stays centered on the last observation for up to ten seconds. A new firing estimate tightens and recenters the pattern. A renewed personal sighting permits aimed fire if the weapon can reach. A deliberate order on empty ground retains a fixed 5.5 m radius and a six-second duration.

For a stationary contact the outer radius progresses through 5.5, 8, 11, 14 and 18 m at two-second intervals. A previously moving contact advances through those steps every 1.6 seconds. Bias fire toward the last observed direction, or sweep along a nearby vegetation edge when direction is unknown. The HUD shows the outer footprint. Individual rifles concentrate closer to the center. Machine guns sweep wider and fire more rounds. Wider fire covers more ground at the cost of lower concentration.

Use LostLeft and LostRight to check that hidden displacement cannot steer the fire. Renew checks a new firing estimate and the timeout. Located checks treeline spread and pressure. Wipe checks immediate cancellation.

### Ambush crossings and defensive smoke

Run `./Tools/test_visibility_qa.ps1 -Cases ScreenMove,CrossTactical,CrossSupportTactical`. Substitute Defensive, Stealth or Aggressive for Tactical to compare the same 94 m crossing. The squad starts moving at seven seconds. Opposing infantry in woodland have a 75 m fire trigger. Support trials add an Allied squad with a preplanned suppression order at 15 seconds. Times run from scenario start. First fire can be directed at the supporting squad. The living count includes wounded survivors.

In one eight-run comparison, unsupported Stealth delayed detection until 39.5 seconds while Aggressive drew fire at 19.4 seconds. With support the Stealth squad crossed unseen, but the ambushers fired on its supporting squad. Treat this as a scenario result. Compare more runs before changing posture balance.

Moving Allied squads can screen an exposed route under suppression using a recent threat report. Aggressive waits until pinned. A defensive throw preserves the route and consumes a grenade on release. Smoke can also interrupt friendly observation. ScreenMove checks a 32 m withdrawal, ignition and one remaining grenade. Orders checks the same reaction during a pinned tactical withdrawal.

### Reading contacts

Spotted infantry can show UNDER FIRE from 40% pressure and LIKELY PINNED from 80% while stationary. These are estimates. Losing sight removes both. A squad taking suppression shows POSSIBLY SPOTTED for up to three seconds. The warning uses incoming fire as evidence and never queries enemy knowledge.

An Apache can reveal a squad across a compound while ground troops still lack a direct shot. Turning away sacrifices live tracking. THERMAL HOLD marks the last fix for five seconds, then LAST SEEN replaces it. The dashed outline grows with report age and grows faster for previously moving contacts. Waiting for a new sighting improves aim but gives the enemy time to relocate.

Run Air to check the sensor arc exit, movement behind the aircraft, pressure estimate removal and expiry of the frozen thermal marker.

### Apache searches in woodland

Calling CAS while a concealed squad is firing gives the Apache a stronger thermal signature to acquire. Waiting until the shooting stops reduces that advantage. Canopy depth still matters. Reports within 48 m of the designation and at most 20 seconds old prompt a closer search at 42 m altitude, extending the search from 8 to 18 seconds while reports remain recent. The tighter orbit exposes the aircraft to nearby threats. Reports alone cannot authorize a shot.

CASWoods simulates two suppressed squads firing every two seconds under canopy. The original mission returned clear without firing. Check that the Apache now identifies both, releases weapons and leaves ground observers without personal sightings. CASSmoke adds smoke over both positions and expects a sustained search followed by NO_VISUAL with no weapons release.

### Leadership and morale

Keep an unpinned infantry squad within 45 m and a clear line of sight to help a squad under pressure. On the same exposed crossing, holding the second squad nearby slows morale loss and speeds recovery by 50%. Sending it on a wide flank gives up that support for a new firing angle.

The squad leader hands off to a surviving team leader, then to another available soldier. Each loss of command costs 15 morale points and interrupts recovery for five seconds. Sustained pressure delays recovery, and casualties limit how far morale can recover. The selected squad shows pressure, morale and changes in command or support.

A pinned squad below 60% morale can refuse an exposed advance toward the nearest fresh report. The threshold rises by ten points during succession and falls by ten with support. Repeating the order under identical conditions gives the same answer. Try smoke, a covered destination or a withdrawal. Movement still requires a route.

Use Leadership to compare isolated and supported squads after identical losses. Orders checks ordinary, direct, forced bound, attack and queued movement followed by withdrawal using shared information.

### Tactical movement controls

A Tactical squad alternates Bravo and Alpha so one team can fire while the other moves. Two Tactical squads ordered together alternate as whole squads. On a 40 m open crossing, aim 14 m beyond the supporting fireteam or 18 m beyond a supporting squad. On longer routes that spacing grows to 30 m or 36 m respectively at 160 m. Favor reachable cover near the planned stop, including up to 14 m farther ahead, and skip short final handoffs. Longer bounds reduce pauses but leave the moving element exposed for longer. Larger selections form pairs in selection order. An unpaired squad uses its own teams. Nearby cover and obstacles can change the actual stops. New individual orders break the pair.

- Right-click ground to use the selected posture. Tactical also bounds away from a recently spotted threat during withdrawal.
- Press B and pick ground to force bounding in any infantry posture.
- Ctrl + right-click ground for a direct move without changing posture. On the same crossing this gets everyone moving sooner and gives up stationary covering fire.
- Selected units show their current role. Suppression can cause a pause, a short dash to cover, or a fallback to support that ends the advance.

Compare all four postures on the same crossing. Stealth trades speed for surprise. Defensive gives up firing angles for protection. Tactical balances both. Aggressive accepts exposure to exploit a pinned opponent. Compare approach time, first detection, effective volleys, losses and objective completion with and without support. Rebalance if one posture consistently dominates.

Add map-independent tests in RiverfrontSystemsTest.cpp for boundaries, state transitions, timers, report ordering, suppression and order compliance. Run scripted QA scenarios with fixed seeds, then multiple seeds for balance. Repeat with a hidden enemy taking two different routes after contact loss. Until new evidence arrives, AI decisions, aim points and player indicators must remain identical. Check minimap, selection, previews, effects, radio and death notifications for leaks.

Finish with a Natural Valley patrol, ambush, suppression, flank and disengagement. Compare frame time with the baseline at matching unit counts. Record failures, tuning changes and remaining limitations. Keep binary review media local and ignored.

## Infantry contact and reload checks

At a single sandbag with scattered flank cover, Defensive keeps the group close for a quick withdrawal. Tactical sends up to two soldiers at once to protected firing positions within 25 m while the others cover. Aggressive can reach a second line of rocks 28 m out by searching 30 m and moving three at once. That leaves fewer rifles in place during the move and can take longer to regroup. These are search limits. A soldier with protection and a clear shot stays put. Pinned squads wait before sending more people.

Run Tools/test_visibility_qa.ps1 with -Cases SpreadDefensive,SpreadTactical,SpreadAggressive,Reload,Cadence. The spread cases simulate incoming pressure against the same visible contact at 120 m. Count soldiers with directional cover and a clear lane at 24 seconds. Smoke obscures the target from 25 to 43 seconds. Check each soldier holds within one metre of their position at 40 seconds. Ground positions persist until new orders or a better firing position becomes necessary. Reload checks the pause after ordered suppression. Add -ReloadReview to the rendered Reload case for close-up frames. Check weapon clearance while prone and return to the firing grip.

During quiet intervals in Natural Valley, listen for occasional birds and nearby Allied squad sounds. Compare a healthy stationary squad with Stealth and active combat. Chatter uses the existing Alpha and Bravo recordings.
