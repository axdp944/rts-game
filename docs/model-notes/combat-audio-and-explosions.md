# Combat Audio & 3D Volumetric Explosion VFX Overhaul (Rev 2 — Judge Approved)

## Why this changed
1. **Initial Overhaul (Rev 1, checkpoint `22ceca2`)**: Replaced weak/synthetic rifles, MGs, launchers, and 2D static explosion sprites with real-recorded 48 kHz banks and 3D Blender Cycles OpenVDB volumetric flipbooks, craters, and camera shake.
2. **Playtest Critique & Refinement Pass (Rev 2)**:
   - **Audio critique**: Rocket/grenade launches sounded great and gunfire was strong, but gunfire carried a faint shimmer/reverb artifact and explosions had an unmistakable artificial digital hall/cavern reverb tail.
   - **Visual critique**: Rev 1 explosions looked too solid pitch-black with very little transparency, rather than airy, translucent sculpted smoke illuminated from within by warm orange-gold firelight with wispy arcing ember/smoke trails (matching the 5 user-supplied reference photos `04-..08-*`).

## What changed in Revision 2

### 1. Zero-Artifact Real-Recorded 48 kHz Combat Audio Banks
Rebuilt in [build_riverfront_real_audio.py](../../Tools/build_riverfront_real_audio.py) and re-imported via [create_riverfront_weapon_audio.py](../../Tools/create_riverfront_weapon_audio.py):
- **Eliminated DSP ringing & stereo comb-filtering**:
  - Replaced circular-FFT EQ (`fft_eq`) and linear pitch interpolation (`np.interp`) with 64-bit minimum-phase biquad IIR filtering and band-limited Kaiser-windowed sinc resampling (`ffmpeg` `aresample=48000:filter_size=64:phase_shift=12:cutoff=0.97`).
  - Extracted single microphone channels (`pan=mono|c0=c0`) on multi-mic 96 kHz CC0 firearm recordings (`AR-15`, `AK-47`, `Mosin Nagant`) instead of `L+R` stereo averaging, eliminating subtle hollow phase-reverb shimmer on gunfire.
  - Trimmed interior rounds in M249 SAW and PKM bursts cleanly so overlapping tails never wash into fake ambience.
- **Permanently banned artificial-reverb & speech-contaminated explosion sources**:
  - Removed `oga_cc0_explosion.wav` (metallic sci-fi laser tail), `pd_explosion_10.wav` (digital bathroom reverb), `oga_cc0_chunky_explosion.wav` (hollow cavern reverb), and `us_at4_firing.wav @ 15.22s` (range cheering).
- **100% Dry, Open-Air Military Explosions (Zero Comb-Stagger)**:
  - Built exclusively from ear-verified dry recordings: studio-clean military HE `SW_MortarImpact01..03.wav`, Public Domain U.S. Army M777 155 mm Saber Strike live fire (`us_army_m777_saber.wav @ 51.82s`, strictly after crew voice), dry Public Domain `pd_explosion_ls100155.wav`, dry U.S. Army AT-4 downrange impact (`us_at4_firing.wav @ 3.74s..4.40s`), dry CC BY 3.0 supersonic shockwave crack (`ccby_sonic_boom.wav @ 0.48s..1.25s`), and subtle CC0 shattering debris (`cc0_demo_blast_01.wav @ 1.70s`, vehicle breakup only).
  - Preserved the praised launch sounds (`SW_AT4Launch01..02`, `SW_RPGLaunch01..02`, `SW_GrenadeLaunch`, `SW_MK19Launch`) with cleaner biquad EQ.

### 2. Sculpted Translucent 3D Volumetric Explosions, Arcing Smoke Ribbons & Organic Ground Skirts
Informed directly by the 5 newly archived reference photos ([04-..08-*](../../ReferenceArchive/Riverfront/40mm-impact-effects/references/)):
- **Dual-Regime 3D Cycles Volumetric Flipbooks** ([create_riverfront_volumetric_explosions.py](../../Tools/create_riverfront_volumetric_explosions.py)):
  - `T_Explosion_Fireball_6x6.png` (`1920×1920` RGBA = 36 `320×320` frames): Multi-scale Voronoi F1 + FBM sculpted sunlit charcoal-grey cauliflower lobes wrapped in a soft wispy translucent outer veil, framing localized deep crimson → fiery orange → golden internal fire pockets & glowing Voronoi crevices. Smooth continuous cooling across all 36 frames (zero blank tail frames, zero solid pitch-black tar, zero washed-out pastel cotton candy).
  - `T_Explosion_DirtPlume_6x6.png` (`1920×1920` RGBA = 36 `320×320` frames): Continuously rising, expanding, billowing, and shredding sunlit earth/dust plume through frame 35 (eliminates static upper silhouette).
  - `T_Explosion_ShockRing.png` (`1024×1024` RGBA): Replaced the thin geometric white ring with an organic, turbulent, billowing translucent pale-grey misty ground dust skirt.
  - `T_Explosion_Crater.png` (`1024×1024` RGBA): Softer, wider feathered radial dark scorch decal.
- **ACES-Safe Selective Saturated Fire Shader** ([import_riverfront_explosion_vfx.py](../../Tools/import_riverfront_explosion_vfx.py)):
  - Keeps daylight smoke albedo un-bleached (`0.90×`) and adds tightly thresholded saturated deep-orange `(1.0, 0.24, 0.015)` HDR glow ONLY to the hottest core pockets (`pow(..., 2.1)`), decaying steeply (`Pow(1 - Progress, 2.2)`) over lifetime so UE ACES Filmic yields rich molten gold-orange inside crisp sunlit charcoal-grey billows without desaturating to pastel pink/cream.
- **Ballistic Arcing Embers, Slender Pale-Grey Smoke Ribbons & Multi-Tier Escalation** ([RiverfrontGrenadeImpact.cpp](../../Source/ModernCombatRTS/RiverfrontGrenadeImpact.cpp)):
  - Removed origin-clumped giant spiky starburst needles across every ordnance tier; replaced with tight volumetric core flashes and irregular dark debris specks.
  - Added `AddArcingEmberTrails` spawning compact fiery orange-gold ember heads trailed by 4–5 staggered, tapering translucent pale-grey smoke puffs along gravity-curved parabolic arcs, scaled clearly by tier (5 on 40 mm, 6 on M67 Frag, 10 on RPG-7, 14 on 81 mm Mortar, 16 on AT-4, 20 on Technical Cook-Off).
  - Upgraded `TechnicalFireball` into a 3-stage staggered multi-plume cook-off (`0.00 s`, `0.24 s`, `0.52 s`) so towering sunlit charcoal-grey translucent billows frame fresh lower glowing amber secondary fireballs.

## Independent Judge Agent Review (`combat-av-judge`)
- **Round 1**: Directly listened to all 15 mastered `.wav` files and inspected all 5 reference photos, both 6×6 contact sheets, and 9 in-game UE captures. Issued **`AUDIO VERDICT: PASS`** on all 15 audio clips, and **`VISUALS VERDICT: FAIL`** flagging ACES pastel peach blowout, spiky starburst needles, straight radial streaks, thin geometric shockwave ring, and frozen dirt-plume peak.
- **Round 2**: After applying all 5 visual fixes, re-baking both 36-frame atlases, recompiling UE, and capturing fresh `-RiverfrontOrdnanceProof` frames, the Judge Agent inspected all updated contact sheets, ground skirt, and 10 live UE frames and issued **`AUDIO VERDICT: PASS`**, **`VISUALS VERDICT: PASS`**, **`OVERALL VERDICT: APPROVED`**.

## Reviewed Artifacts
- **Synchronized 20 FPS Audio + Video Proof Demo**: [combat-audio-and-explosions-demo.mp4](../../ReferenceArchive/Riverfront/Shared-weapon-audio/ingame-reviews/combat-audio-and-explosions-demo.mp4) (`20.4 s`, 1280×720 20 FPS H.264 + frame-synced 48 kHz AAC mix).
- **Side-by-Side Audio Audition Reel**: [riverfront-weapon-and-explosion-audition-reel.wav](../../ReferenceArchive/Riverfront/Shared-weapon-audio/audio-reviews/riverfront-weapon-and-explosion-audition-reel.wav) (DShK benchmark followed by every upgraded weapon and dry explosion cue).
- **Explosion Reference Photos (Refs 04–08)**: [40mm-impact-effects/references/](../../ReferenceArchive/Riverfront/40mm-impact-effects/references/)
- **Volumetric Flipbook Contact Sheets & In-Game Stills**: [volumetric-vfx-reviews/](../../ReferenceArchive/Riverfront/40mm-impact-effects/volumetric-vfx-reviews/) (`contact_fireball_6x6.png`, `contact_dirt_6x6.png`, and 5 Judge-approved 20 FPS detonation frames).

## Sources & Credits
See [Riverfront Weapon Audio References](../riverfront-weapon-audio-references.md) for the complete source URL, timestamp, and license table (U.S. DoD Public Domain, CC0, and CC BY 3.0 attributions).
