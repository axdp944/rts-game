# UH-60M/L Black Hawk — Unit and Ability Tradeoff Design

Designed 2026-11-27 for the Riverfront tactical prototype (`Chalk 1`), aligned with the [charter](../modern-combat-rts-charter-and-plan.md) (**Fantasy > Challenge > Sensation**; commitments have opportunity costs; situation readable at tactical camera scale).

## Unit Role

**Chalk 1 (UH-60M/L Black Hawk)** is an Allied rotary-wing troop transport armed with dual window-mounted **M134 7.62 mm Miniguns**. It gives the player vertical envelopment and rapid squad repositioning over riverside warehouses and chokepoints, paired with close-in anti-infantry suppression — at the cost of hull fragility and exposed landing windows.

## Player Decisions and Tradeoffs

### 1. Air Insertion vs. Ground Advance (Embark / Disembark)

Compare moving an Allied infantry squad (`Alpha` or `Bravo`) across the riverfront warehouses on foot versus lifting it aboard `Chalk 1` in the same engagement.

| Choice | Concrete benefit (observable behavior) | What the player gives up / risks | Plausible situation where it is the better pick |
| --- | --- | --- | --- |
| **Air-lift via Chalk 1** (right-click `Chalk 1` with squad to embark; press `U` or right-click LZ to unload) | Bypasses warehouse walls, containers, and ground pathfinding at high speed (`~11.5 m/s` vs infantry `~3.2 m/s`) to drop a full squad on a flank or high-value position in seconds. | Embarked squad cannot fire while aboard; loading and unloading force `Chalk 1` to descend to `Z = 0` and slide its troop doors open for a `~2.4 s` touchdown dwell. If OPFOR has line-of-sight on the LZ, concentrated fire damages the lightly armored helicopter (`105 HP`) and risks losing the lift asset or forcing an aborted drop. | Flanking an OPFOR squad pinned by `Rover 1` or `Jackal 1` onto an uncontested warehouse alley, or extracting a low-ammo squad (`Alpha`) before it is overrun. |
| **Advance on foot** | Squad stays in solid cover / brush, retains full M4/M249/M203 firepower throughout the move, and keeps `Chalk 1` free to provide M134 flank fire or stay out of enemy arcs. | Slow movement around industrial obstacles; takes longer to close distance or reinforce an exposed flank. | Pushing directly into an area with active OPFOR sightlines where a descending helicopter would be exposed to uninterrupted fire. |

### 2. Closed-Door Transit & Stand-off M134 Fire vs. Hot-LZ Insertion

Both sliding troop doors remain **closed by default** during hover, transit, and M134 firing, and open automatically only during embark/disembark touchdown.

| Choice | Concrete benefit (observable behavior) | What the player gives up / risks | Plausible situation where it is the better pick |
| --- | --- | --- | --- |
| **Stand-off M134 hover support** (order `Chalk 1` to attack OPFOR at medium range, doors closed) | Dual M134 door gunners traverse toward the target and fire rapid 7.62 mm bursts (`120°` flank arcs, `28 m` range) over low cover, suppressing/attriting exposed OPFOR infantry before ground units commit. | `Chalk 1` has lower durability than armored vehicles (`105 HP` vs `Rover` armor) and no heavy anti-armor cannon; hovering in enemy sightlines draws return fire from every OPFOR unit in range. | Softening or finishing an exposed OPFOR squad across the yard so the LZ is safe before descending to unload troops. |
| **Direct LZ touchdown & unload** (`U` or move-to-unload) | Puts boots on the ground immediately with minimal flight loiter time; doors slide open on touchdown, squad deploys beside the skids/wheels, doors slide closed on liftoff. | Zero fire from the carried squad during approach, and `Chalk 1` sits stationary at ground level while doors cycle. | Exploiting a brief gap in OPFOR coverage or dropping troops behind a warehouse that blocks enemy line of sight. |

### 3. Failure Modes (When Conditions Go Wrong)

- **Destroyed while carrying a squad**: If `Chalk 1` is shot down in transit, the embarked squad emergency-disembarks at the crash/drop position with heavy casualties (`40%` immediate hull-loss damage to the squad), creating a real operational consequence rather than a risk-free taxi.
- **Interrupted embark**: Ordering `Chalk 1` to move or attack while a squad is running toward it cancels the pickup and closes the doors immediately so the player retains crisp control.

## Controls & Readability

- **Left-click `Chalk 1`**: Select Black Hawk (tactical marker + altitude shadow clearly distinguish it from ground vehicles).
- **Right-click ground / OPFOR**: Fly to point (doors closed, rotor/bank animation) or engage OPFOR with dual M134 door gunners.
- **Select Allied infantry squad -> Right-click `Chalk 1`**: Order squad to embark (`Chalk 1` descends, slides troop doors open, loads squad, closes doors, lifts to hover).
- **Select loaded `Chalk 1` -> Press `U`**: Descend at current position, slide troop doors open, unload carried squad, close doors, and lift back to hover.
