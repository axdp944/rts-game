# Mortar support redesign

The player chooses how much control to delegate and how much risk to put on the section. General Support shares the section across the company. Direct Support dedicates the section to one squad while retaining a buffer. Attached Support keeps the section close enough to respond and adjust quickly, at the cost of exposure.

This is the revised design from Adam’s follow-up. The existing build and storyboard show the earlier prototype. Riverfront’s map is too small to use the distances in the brief literally. For the prototype, use distinct map-relative bands for a protected trailing position and a close trailing position. Judge them by the movement and exposure they create on screen.

The prototype now has [voiced fire requests and corrections](m224-light-mortar.md#fire-mission-radio). Request authority, leader ratings, spacing, and response differences are still part of this redesign.

| Mode | Who requests fire | What the mode gives the player | What the player gives up |
| --- | --- | --- | --- |
| **General Support** | The player can place a manual request. Any eligible squad leader can request support when the section is idle, but normally asks only when pinned, holding under pressure, or losing an exchange. | Keep control of scarce rounds and shift support between squads as the fight moves. | A shared section can already be busy. Requests take longer to reach the first round, and a leader with poor observation or low competence makes the fire less reliable. |
| **Direct Support** | Only the assigned squad leader requests fire. | The whole section is dedicated to that squad. It follows at a wider gap, seeks positions that keep it out of enemy direct fire, and responds sooner once set up. A view from the section itself improves its estimate of the target. | Other squads lose access. The player delegates shot selection. If the section has to move away from a threat, the supported squad can temporarily lose fire support. |
| **Attached Support** | Only the assigned squad leader requests fire. | The section follows close behind the squad and can start fire sooner when set up. The feedback loop is faster, so follow-up shots can tighten around a point that the leader or section can still observe. A clear view from the section gives the strongest accuracy benefit. | The section is much more likely to be caught by a flank or ambush. It may need to stop supporting and move when the parent squad has to fall back. The player delegates shot selection, and other squads lose access. |

## How the player reads the choice

- **Authority.** In General Support, the player can order fire from the section or an infantry squad. In Direct and Attached, the player chooses the assignment and can change or cancel it. The squad leader decides whether and where to request fire. The HUD explains why a manual order is unavailable.
- **Initiative.** In Direct and Attached, the leader can ask for fire during an observed engagement without waiting for the squad to be pinned or losing. The leader can still hold fire if a target is fleeting, friendlies are too close, or the section is moving. Show the reason in the order status.
- **Position.** Show the linked squad and whether the section is following, setting up, ready, or avoiding a threat. Direct prioritizes finding a safer position over maintaining perfect spacing. Attached tries to keep close without moving ahead of the squad. Both need a usable firing position.
- **Leader ability.** Give squad leaders a named observation rating. It affects the reliability of the initial estimate and how quickly the leader can correct it. A clear view from the crew provides a second source of information. Corrections need a visible impact and an eligible observer.
- **Commitment.** Count a section as busy until it finishes or cancels the mission. Changing a mode or assignment releases queued shots. Rounds already launched resolve normally. Ammo is spent at launch.

## Review scenarios

1. **Two squads need help at once.** In General, use the section with either squad. While it is busy, a second request is unavailable. In Direct, reserve the whole section for one squad and see the leader call for it without a player fire order.
2. **One squad advances while the flank stays quiet.** Keep team count and starting stock equal for the comparison. Compare the section’s position, time to first round, and follow-up spread for the same squad and target in Direct and Attached. Attached should offer a real response advantage. Direct should keep a visible buffer and still support the squad.
3. **A flank opens during the same advance.** Direct should be better able to remain outside the emerging threat, even if support pauses. Attached should risk taking fire or losing support before the section can pull back.
4. **The leader or the crew loses sight.** Without adequate observation, the next correction should stall. Repeating the same engagement with a stronger observer should make a visible difference. Compare the same leader across modes to isolate the effect of each posture.

[Original brief and open requirements](m224-original-requirements.md) · [Earlier prototype storyboard](m224-support-storyboard.md)
