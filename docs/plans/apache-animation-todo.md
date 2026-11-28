# Apache animation todo

Requested 2026-11-27. The approved model remains the visual baseline. Work proceeds as standalone previews before gameplay integration.

## 1. Rotors and hover — complete

- [x] Animate both existing rotor pivots at flight speed, with continuous rotation.
- [x] Add rotor motion blur that reads well in the video.
- [x] Add subtle hover bob, small attitude corrections, and a gentle banked turn.
- [x] Review a close view and a higher tactical-style camera view.
- [x] Save an editable animation scene and display a looping preview in Codex.
- [x] Archive review media, source notes, checksums, and reproduction steps.

Delivered: [hover review 01](../../ReferenceArchive/Riverfront/Apache/hover-review-01/), [combined video](../../ReferenceArchive/Riverfront/Apache/hover-review-01/apache-hover-review.mp4), [editable scene](../../SourceAssets/Riverfront/Apache/AH64_Apache_Hover01.blend), and [model revision notes](../model-notes/apache.md#rotor-and-hover-revision-01--2026-11-27). Rotor speed, loop continuity, ground clearance, frame counts, GIF duration and MP4 decoding checks passed. Tactical readability was reviewed with a higher studio camera; in-game evaluation remains future work.

## 2. Chain gun — complete

- [x] Animate gun aiming from its existing pivot.
- [x] Add small firing recoil and brief muzzle flashes.
- [x] Add visible rounds and coordinated target impacts.
- [x] Preview a short burst from close and tactical camera distances.
- [x] Check that flashes and impacts communicate firing without obscuring the target.
- [x] Archive review media and update model revision notes.

Delivered: [chain-gun review 01](../../ReferenceArchive/Riverfront/Apache/chain-gun-review-01/), [combined video](../../ReferenceArchive/Riverfront/Apache/chain-gun-review-01/apache-chain-gun-review.mp4), [editable scene](../../SourceAssets/Riverfront/Apache/AH64_Apache_ChainGun01.blend), and [revision notes](../model-notes/apache.md#chain-gun-revision-01--2026-11-27). A 13-round burst uses a shared shot/effect schedule. Cadence, bore alignment, flight-before-impact timing, recoil, return to rest and media checks passed. Studio range and display-round speed are authored for review; gameplay and game-map evaluation remain future work.

Requested receiver-effects follow-up:

- [x] Add one tumbling brass spent case per shot, ejected from the receiver.
- [x] Add small grey smoke puffs from both sides of the receiver during firing.
- [x] Review in detail and context, archive revision 02, and verify timing/media.

Delivered: [brass and smoke review 02](../../ReferenceArchive/Riverfront/Apache/chain-gun-review-02/), [normal-speed and quarter-speed video](../../ReferenceArchive/Riverfront/Apache/chain-gun-review-02/apache-chain-gun-review.mp4), [editable scene](../../SourceAssets/Riverfront/Apache/AH64_Apache_ChainGun02.blend), and [revision notes](../model-notes/apache.md#chain-gun-revision-02-brass-and-smoke--2026-11-27). Checks passed for 13 cases, 26 bilateral puffs, shot timing, falling cases, loop cleanup, frame counts, GIF duration and video decoding.

## Base model corrections — complete

- [x] Flare the lower avionics bays into pronounced sloping shoulders.
- [x] Shorten and broaden the engine housings, square their cross-sections, and reduce the round intakes.
- [x] Review matched front/quarter/side views, archive all three new references, and check animation compatibility.

## Cockpit and crew corrections — complete

- [x] Extend the upper front glass to the bordering frame.
- [x] Use the two-pane side layout on both sides.
- [x] Add clearer tinted glass, two seated crew members and a simple interior.
- [x] Review front/side/quarter views, archive all five references, and check the animated scene.

- [x] Lower rear pilot visibility to mid-torso, fill the inter-seat instrument stack and angle the front window lower edge.
- [x] Reuse approved US infantry bodies/faces/textures in seated poses with flight helmets.

## Landing gear correction — complete

- [x] Put the main wheels aft of their forward mounts with rearward trailing arms.
- [x] Use separate inboard upper shock mounts and outboard lower arm joints, retaining upright tires.
- [x] Review side/front/detail and archive three new photos plus the inspected Army gear diagrams.
- [x] Retain cockpit/crew and verify existing rotor, gun, brass and smoke animation compatibility.

Current model baseline: [landing gear correction 05](../../ReferenceArchive/Riverfront/Apache/landing-gear-review-05/). The latest combined firing/receiver-effects scene is [ChainGun06](../../SourceAssets/Riverfront/Apache/AH64_Apache_ChainGun06.blend). Reuse this model for subsequent animation work.

## 3. Rockets — complete

- [x] Add launch origins aligned to individual pod tubes.
- [x] Animate individual rockets leaving the pod.
- [x] Add brief ignition flash, exhaust, and a restrained smoke trail.
- [x] Coordinate rocket flight and target impact in a standalone demonstration.
- [x] Check effects readability at tactical camera distance.
- [x] Archive review media and update model revision notes.

Delivered: [rocket review 01](../../ReferenceArchive/Riverfront/Apache/rocket-review-01/), [combined close/tactical video](../../ReferenceArchive/Riverfront/Apache/rocket-review-01/apache-rockets-review.mp4), [editable scene](../../SourceAssets/Riverfront/Apache/AH64_Apache_Rockets01.blend), and [revision notes](../model-notes/apache.md#rocket-animation-01---2026-11-27). Four alternating rockets leave distinct pod tubes, unfold their fins after exit, emit brief flashes/exhaust and drifting trails, and reach coordinated ground impacts. Checks cover actual tube alignment, world-space flight, impact ordering, fin timing, clean loop endpoints, tire clearance and media integrity. Display travel is deliberately slowed for review.

## Later: combined demonstration and game preparation

- [ ] Combine hover, a gun burst, and a rocket launch into one review video.
- [ ] Plan production animation/effect sockets, LODs, collision, and draw-call consolidation.
- [ ] Define player decisions and resource/commitment tradeoffs before adding a playable unit or weapon modes.
- [ ] Integrate and measure performance in Unreal when requested.
