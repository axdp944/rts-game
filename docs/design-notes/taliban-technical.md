# Taliban Technical (Toyota Hilux + DShK 12.7 mm) & Vehicle Destruction Design Note

## Purpose and Charter Fit

Modern asymmetric combat pits fast, improvised civilian pickup gun-trucks ("technicals") against disciplined infantry and combined-arms units. Unlike armored fighting vehicles (`Lancer`, `Rover`), a Toyota Hilux Technical carries **zero armor protection**—it wins through speed, flanking mobility, and a 360° heavy 12.7 mm DShK machine gun in the pickup bed, while paying for that speed with realistic physical vulnerability to **tiered damage** from small arms, 40 mm explosives, and shoulder-fired anti-tank rockets.

## Player Decision 1: Countering an Approaching Technical (Allied Player)

**Scenario**: A fast OPFOR Toyota Hilux Technical (`13.5 m/s`, bed-mounted DShK 12.7 mm) races down a flank toward two US Rifle Squads (`ALPHA 1` in cover, `ALPHA 2` moving to a flanking wall) at `30 m` range.

| Allied Player Choice | Concrete Benefit & Observable Behavior | What the Player Gives Up / Risks | Best Plausible Game Situation | Failure Mode (When Conditions Go Wrong) |
|---|---|---|---|---|
| **Small-Arms Focus Fire (Rifles & M249 SAW)** | Costs zero limited ordnance (`0` frags, `0` AT-4s). Every hit visibly stamps sheet-metal bullet holes across the cab/doors, shatters windshield/cab glass (`SM_Technical_GlassBroken`), shoots out **individual tires** (each flat visibly squashes to the rim & cuts speed `-22%`, crippling mobility at 3+ flats), damages the **engine** (hood pops ajar venting grey/dark smoke, `-35%` speed), and can wound/kill the exposed **Gunner** (silencing the DShK) or **Driver** (stalling the truck). | Takes `2–4` volley cycles (`~6–10 s`) to neutralize; the DShK keeps hammering Allied squads until the gunner drops or the truck dies, and a healthy driver can flee out of range before enough tires blow out. | When the Technical is already slowed/flanked, or when the squad must **conserve its single AT-4** for a heavier OPFOR armored vehicle (`Lancer`) expected later. | Leaving the Technical alive for 3 volleys lets its heavy 12.7 mm DShK chew through an exposed moving squad (`ALPHA 2`) before enough tires/engine hits accumulate. |
| **40 mm M203 / Hand Frag (`G`)** | Deals **major explosive damage** (`~35–48%` HP), immediately shatters remaining glass, flattens 1–2 tires, pops the hood, and **ignites active vehicle fires** (flickering 3D flames + thick black smoke burning HP continuously over time). | M203 fires on a periodic grenadier cooldown and can miss a fast-moving truck; hand frags (`G`) have a `1.10 s` ground fuse that a healthy driver can drive past; still does not guarantee an instant 1-hit kill on a full-HP truck. | Finishing a crippled/stalled Technical (flat tires or dead driver) or burning it out behind light cover without spending the squad's lone AT-4. | Throwing a frag at a full-speed Technical (`13.5 m/s`) lets the truck roll clear of the `5.5 m` blast radius before detonation. |
| **M136 AT-4 (`T: AT4`)** | **Instant catastrophic kill** at up to `48 m`: direct flat-trajectory 84 mm HEAT round detonates the truck in a massive fireball, **breaking the Hilux apart into flying 3D pieces** (hood, doors, tailgate, wheels, DShK tumbling across the grass around a burning scorched chassis) and **launching both Driver and Gunner out like ragdolls**. Immediately eliminates the DShK threat. | Spends the squad's **only disposable AT-4** (`1` per US squad), requires a `1.35 s` standing/over-cover shoulder windup, and exposes the squad's position with a huge fiery/white backblast (`SPOTTED`). | Stopping a fresh, fast-charging Technical before it flanks an exposed squad or shreds a light vehicle (`Humvee` / `Black Hawk`). | Burning your only AT-4 on a Technical right before an armored OPFOR `Lancer` rolls into view leaves the squad with no heavy anti-armor answer (since rifles cannot scratch heavy armor). |
| **Suppressive Fire (`C: Suppress`)** | High cyclic bullet volume rapidly peppers the unarmored chassis with bullet holes, quickly popping multiple tires and shattering windows while pinning any supporting enemy infantry nearby. | Immobilizes the firing squad, inflicts `-45%` lethal damage per round, and triggers a `2.6 s` `RELOADING` lull afterward. | Stripping tires/engine off a Technical alongside dismounted OPFOR infantry escorting it. | If the Technical survives into the `2.6 s` `RELOADING` window, its DShK fires back unopposed. |

## Player Decision 2: Operating a Technical vs. Other OPFOR Units

| OPFOR Unit | Speed & Mobility | Firepower & Arc | Survivability & Damage Model | Best Role |
|---|---|---|---|---|
| **Taliban Technical (Hilux + DShK)** | **Fast (`13.5 m/s`)**, rapid flanking & hit-and-run redeployment. | **360° bed-mounted DShK 12.7 mm** (anti-infantry, anti-light-vehicle, anti-helicopter). | **Unarmored (`65` HP)**: rifles shoot out tires/windows/engine/crew; 40 mm starts fires; AT-4 causes instant catastrophic breakup & ragdoll crew ejection. | Mobile flanker, ambush raider, fast counter-flank response. |
| **Static DShK Emplacement** | **Immobile (`0 m/s`)**. | Narrow `±80°` front firing arc, dedicated AA priority. | Hardened emplacement profile, low silhouette, never suffers flat tires or engine fire. | Anchoring a known air/road corridor. |
| **OPFOR Armored Vehicle (`Lancer`)** | Slower (`9.2 m/s`). | Heavy main cannon vs. vehicles & cover. | **Heavy armor**: immune to small-arms tire/glass/engine crippling; survives an AT-4 hit (`46` dmg out of `160` HP). | Frontline breakthrough & direct assault against infantry cover. |

## Observable Tiered Vehicle Damage Architecture

1. **Tier 1 — Small Arms (`ERiverfrontDamageClass::SmallArms`)**:
   - Persistent local-space sheet-metal bullet holes (`AddVehicleBulletHole`, up to `48` scars moving with the chassis).
   - Window shatter (`bGlassBroken`: bursts glass shards + swaps `SM_Technical_GlassIntact` -> `SM_Technical_GlassBroken`).
   - Individual flat tires (`bTireFlat[0..3]`: squashes deflated wheel `Z = 0.62`, drops axle `-11 cm`, tilts truck body pitch/roll toward flat side, `-22%` speed per flat, immobilized at `>= 3` flats).
   - Engine damage (`bEngineDamaged`: hood pops ajar `+11°`, steady radiator steam & grey-black engine smoke billows from engine bay, `-35%` speed).
   - Exposed crew casualties (`bGunnerDown` silences DShK; `bDriverDown` stalls vehicle movement).
2. **Tier 2 — 40 mm Grenade / Frag (`ERiverfrontDamageClass::Explosive40mm`)**:
   - Major structural damage + instant glass shatter + 1–2 flat tires + engine damage + **active vehicle fires** (`bOnFire`: flickering 3D orange-yellow flames & rising black oil smoke + `3 HP/s` burn DoT).
3. **Tier 3 — AT-4 / Tank Main Cannon (`ERiverfrontDamageClass::HeavyAntiArmor`)**:
   - Instant **Catastrophic Breakup** (`TriggerCatastrophicBreakup`): massive fiery HEAT cookoff explosion, swaps intact body for scorched `SM_Technical_ChassisWreck` with lingering wreck flames, launches 8+ physical 3D flying debris parts (`Hood`, `DoorL`, `DoorR`, `Tailgate`, detached `Wheels`, `DShK` assembly) via `ARiverfrontVehicleDebris`, and ejects both **Driver** and **Gunner** out through the air as animated tumbling ragdolls!
