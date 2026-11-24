# Modern Combat RTS Development Charter and Plan

**Draft for review.** This game pairs a brigade and division operational map with battalion and regiment tactical battles. The first milestone is one playable operation that demonstrates consequences in both directions. The proposed aesthetic order, pillars, and prototype defaults below are working decisions for review.

Companion process: [Agentic Game Development Playbook](agentic-game-development-playbook.md). Design reference: [Shared concept discussion and mockups](https://share.gemini.google/9l7yhiQjdyby).

## Product charter

**Player fantasy.** Direct a force across an operation, then take command of the battles where your commitments come due. When the fighting ends, decide what the force can still do with the units, time, and supplies it has left.

### MDA and the aesthetic tiebreaker

**Fantasy > Challenge > Sensation.** This is the proposed priority when two viable designs produce competing experiences.

1. **Fantasy.** The player feels responsible for one force across both scales, with authority to make commitments and a clear view of their consequences.
2. **Challenge.** Limited resources, incomplete information, and competing demands reward judgment. The player can recognize a meaningful decision while there is time to act.
3. **Sensation.** Audio, movement, terrain, and battlefield scale convey intensity and support situational awareness.

If a live operational clock creates urgency but routinely pulls players away from a decisive tactical moment, prioritize the command fantasy and try a slower clock or an explicit pause. If smoke and debris add atmosphere but obscure selected units and their status, preserve the combat atmosphere and give consequential cues a clear visual channel.

![One shared reserve can lead players to weigh a hard choice or repeat a routine allocation.](illustrations/mda-shared-reserve.png)

| Mechanic | Expected dynamic | Intended aesthetic and evidence |
| --- | --- | --- |
| A force consumes supplies according to its activity, while resupply takes time and the opposing force recovers. | Players weigh pressing a temporary advantage against holding to restore their ability to sustain another engagement. | Players feel the tension of deciding how far to push a win and can explain the supply and timing risks behind their choice. |
| Each tactical battle returns unit status, expenditures, and control changes. | Players weigh the immediate objective against the force they will need for the next decision. | **Fantasy.** Players can point to a later operational choice affected by what happened in battle. |
| The operational map shows commitments and timing. The tactical HUD shows relevant squad status and orders. | Players notice a change, understand its implications, and respond within the decision window. | **Challenge and sensation.** Observe whether cues remain legible at the intended camera scale and during busy moments. |

### Ranked pillars

| Pillar | Design commitment | Review trigger |
| --- | --- | --- |
| **1. The operation shapes the battle, and the battle reshapes the operation.** | Expose specific tactical effects of operational choices and carry concrete battle results back to the map. | A player can complete a battle without seeing how the operation affected it, or returns to a map where its outcome changes no available decision. |
| **2. Commitments have opportunity costs.** | A reserve, supply allocation, or time commitment solves one problem and limits another option. | The same commitment wins across materially different situations, or players manage supplies through routine clicks with little strategic payoff. |
| **3. The situation is readable at both scales.** | The operational map emphasizes formations, sectors, routes, and commitments. The higher tactical camera emphasizes terrain, squads, status, and orders. | Players repeatedly miss a consequential event, misread what a unit can do, or lose the chance to act because the cue is hard to find. |

**Candidate pillar for review.** Logistics determines what a force can sustain. A victory creates an opportunity, and the condition of the force determines what the player can risk next. Review this pillar if supply has little effect on available choices or if players consistently choose the same posture regardless of the resupply outlook.

The anti-goals are opaque outcomes, routine logistics bookkeeping, and competing alerts that repeatedly demand attention at once. Use the mockups as visual direction for the two scales. Judge their layout by the decisions players can make at the intended camera altitude.

### Tactical battle visual reference

These screenshots are look-and-feel references for the tactical layer. The high-angle view shows several blocks at once and keeps squads and vehicles readable. The lower-angle view captures the riverfront atmosphere, the scale of its industrial buildings, and how unit markers sit against grounded terrain.

![High-angle tactical rendering of squads and armored vehicles around riverside warehouses, with the arriving reserve highlighted in cyan.](illustrations/rts-tactical-riverfront-concept.png)

![Lower-angle tactical view of squads and armored vehicles around a riverside industrial district and bridge.](illustrations/rts-tactical-riverfront-lower-angle.png)

## Sprint 0 visual target

The first pass must demonstrate the tactical look in a playable Unreal Windows build. Build one polished riverfront block with industrial structures, a bridge approach, a small group of squads and vehicles, and restrained unit markers. Use the two screenshots above as the review references.

- **Match the visual direction.** Capture the same scene from both reference angles. Review terrain and building scale, materials, lighting, atmosphere, and the way unit markers sit against the environment.
- **Review it in motion.** Pan and zoom between the two angles, select units, and watch a few move through the scene. Check whether squads and vehicles remain distinguishable and selection stays clear as the camera moves.
- **Record the test conditions.** Save both captures and a short gameplay clip. Record the hardware, resolution, graphics settings, and representative frame times so the result can be reproduced. Use this run to establish a performance baseline for larger scenes.

Sprint 0 has two review criteria. The visual sample needs to establish the quality bar for the tactical layer. The logistics scenario needs to show that a shipment can arrive and update stock exactly once through the operational-to-tactical handoff. The polished sample can stay small while the gameplay test uses prototype content.

## First research sprint

**Decision.** Should operational time pause during a tactical battle or advance at a reduced rate? Start with a pause as the baseline and compare a reduced-rate variant. In both variants, tactical time advances. Calculate the remaining travel time for relief already committed to the active battle at battle entry, then count it down on the tactical clock in both variants. This keeps relief timing comparable while the wider map follows the policy under test. Log both clocks when an event crosses the boundary.

![Tactical time advances in both variants. Operational time pauses in variant A and advances at a reduced rate in variant B.](illustrations/operational-clock-comparison.png)

Use the same map, forces, reserve choices, and scripted events across runs. In the first variant, events on the wider map wait for operational time. In the second, a single event in another sector can become relevant during the battle. Keep a short record of how each variant handles arrivals and alerts so players face comparable tradeoffs. Observe whether they can predict an arrival, complete their current tactical decision, and explain what happened in the other sector. Counterbalance the presentation order when players try both. Record their actions and explanations before discussing preferences.

Carry the selected timing policy into the clock and event contracts only after the comparison. If both versions confuse players about arrivals, improve the time cues and repeat the comparison. If the reduced-rate version repeatedly interrupts decisions that matter, keep the paused baseline for the next increment. Timing outside this prototype, larger unit counts, and final camera and presentation tuning remain open.

## First playable operation

Start immediately after an Allied victory. The player holds a newly captured position, ammunition is low, and a resupply shipment is already in transit. The opposing force is falling back and has time to regroup if the player waits. Give the player a choice to press while the opportunity is open or hold and wait for resupply. Pressing risks running short before the next engagement is decided. Holding gives the opponent time to strengthen its position or threaten the newly captured ground.

Use one playable follow-on engagement and a return to the operational map. For the first test, model ammunition as the resource that limits sustained combat. Compare a credible near-term delivery with a delayed delivery from the same starting state. Keep starting forces, stocks, opponent behavior rules, and terrain fixed. Show current ammunition and the shipment status before the player chooses. The broader division allocation concept includes artillery companies, ammunition, fuel, and manpower.

![Operational map with two shipment trucks traveling from the division depot toward blue Allied unit markers. Both dashed routes end at the units receiving supplies. The HUD shows the selected shipment, and an amber warning marks interdiction risk on the delayed route.](illustrations/rts-division-unit-delivery-hud.png)

*Operational logistics concept. The HUD shows what the commander has assigned. Shipment markers show what is still traveling or delayed. Resources become available in a sector on delivery. The amber warning identifies a route at risk of interdiction. All values are illustrative.*

### Contracts and ownership

![The operational map sends forces, supplies, and reinforcement timing. The tactical battle returns unit status, expenditures, and control changes.](illustrations/operation-battle-loop.png)

| Boundary | Proposed responsibility and payload |
| --- | --- |
| Operation to battle | The operation owns sector control, reserve assignment, the supply ledger, and the operation clock. It provides stable engagement and unit IDs, assigned forces, delivered starting stocks, and pending shipments with their delivery timing and recipients. |
| Battle to operation | The tactical simulation owns live unit state and tactical time. It reports a result keyed by engagement ID with control changes, surviving and lost units, expenditures and returns, and reinforcement arrivals or pending commitments. |
| Result application | Apply a result once per engagement ID. A duplicate submission leaves state unchanged. Validate referenced IDs and supply totals before changing the operation state. |
| Presentation | Each view reads its authoritative state and issues commands through simulation boundaries. The prototype surfaces allocation, arrival, and outcome at the appropriate scale. |

Before parallel work, the integrator should publish one worked engagement and result fixture with expected balances and unit assignments. Work can then be owned by operation simulation, tactical simulation, or map and HUD integration. Assign a reviewer who can run the scenario independently and report issues against the criteria below. For a single agent, follow the same contract and evidence sequence during implementation.

## Harness and verification

Record the build, scenario and seed where used, clock variant, shipment ETA and delivery time, the player's posture choice, control changes, and the final supply and unit ledger. Add a repeatable scenario entry point and a short fixed-view capture of each layer. Use a scripted run for rule checks and a playable scenario for human review.

| Claim | Evidence and review criterion |
| --- | --- |
| The handoff preserves the force and its resources. | Complete a round trip. Compare the result with expected rosters and balances. Check duplicate results and invalid unit or supply references. In-transit ammunition is unavailable to the recipient until delivery. Check that each delivery credits stock exactly once. |
| Resupply timing changes the risk of pressing or holding. | Compare near-term and delayed delivery from the same post-victory state. Script both postures to check their consequences, then watch players choose without coaching. Ask what they expected supplies and opponent recovery to change. Review the scenario if one posture dominates both variants. |
| Both layers communicate consequences. | Observe fresh players without coaching. Ask what they expect before committing, then ask what changed elsewhere and what the battle changed when they return to the map. Note missed cues and when they happened. |
| The result can be independently verified. | The reviewer can rerun the named scenario from a recorded build and find the evidence supporting the decision. Record technical checks and human playtest status separately. |

Close the sprint with a recorded decision on the clock and cross-layer loop. Keep the loop if the handoff passes and playtesters can identify a consequence in each direction. If the choice has no material effect, revise the scenario or mechanics. If it has an effect that players miss, revise the cues and rerun the observation. Record pending playtest evidence when only the technical checks have run.

## Review decisions

1. Does **Fantasy > Challenge > Sensation** capture how you want this game to resolve design conflicts?
2. Do the three pillars describe the game you want at both scales, especially the obligation to carry consequences in both directions?
3. Is the paused operational clock a fair first baseline for the comparison?
4. Does the post-victory press-or-hold scenario capture the logistics tradeoff, and should sustainment become a ranked pillar?
