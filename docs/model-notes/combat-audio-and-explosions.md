# Combat Audio & 3D Volumetric Explosion VFX Overhaul

## Why this changed
Playtesting highlighted two major presentation gaps across encounters:
1. **Weapon & explosion audio**: Outside the real-recorded 12.7 mm DShK (`1.50 s`, `RMS 0.195`, played at `0.64`), infantry rifles, machine guns, and heavy ordnance sounded weak or synthetic:
   - OPFOR AK-47s and US M16A1s fell back to a `0.23 s` `sin(192 Hz)` synthesized `SW_RifleShot`.
   - `SW_M4Shot01..03` were truncated to `0.32–0.42 s` (`RMS 0.073`) and played at `0.27` volume (`~15 dB` quieter than DShK).
   - `SW_AutomaticRoll*` were chopped to `0.28–0.39 s` and shared between US M249 SAW and OPFOR PKM.
   - RPG-7 and AT-4 detonations relied on filtered white-noise/sine-wave synthesis (`SW_RPGImpact01..02`) with artificial whistling tones, and the M136 AT-4 lacked dedicated launch/impact banks.
2. **Explosion visuals**: 40 mm, M67 Frag, RPG-7, AT-4, Mortar, and Technical detonations reused a single static `2×2` 2D procedural Perlin atlas (`T_RPGExplosionAtlas`), looking flat and low-resolution compared to modern RTS ordnance effects.

## What changed

### 1. Real-Recorded 48 kHz Combat Audio Banks
All rifle, MG, launcher, cannon, and explosive banks were rebuilt in [build_riverfront_real_audio.py](../../Tools/build_riverfront_real_audio.py) from verified Public Domain (U.S. DoD / USMC / U.S. Army DVIDS), CC0 (*The Free Firearm Sound Library* & OpenGameArt), and CC BY 3.0 (Wikimedia Commons) recordings, mastered to 48 kHz 16-bit mono PCM WAVs in [Tools/RiverfrontAudio/](../../Tools/RiverfrontAudio/) and imported via [create_riverfront_weapon_audio.py](../../Tools/create_riverfront_weapon_audio.py):

- **US M4A1 / M16A1 (5.56 mm)**: `SW_M4Shot01..04` (`1.25–1.32 s`, 96 kHz/24-bit CC0 outdoor AR-15 recordings with natural valley echo). Fallback `SW_RifleShot` replaced with real 5.56 mm recording (zero synth rifles remain).
- **OPFOR AK-47 / AKM (7.62×39 mm)**: Dedicated new bank `SW_AKShot01..04` (`1.38 s`, 96 kHz/24-bit CC0 outdoor AK-47 recordings — deeper chest punch and metallic bolt snap distinct from 5.56 mm).
- **US M249 SAW (5.56 mm, ~800 RPM)**: `SW_AutomaticRollShort/""/Long` (`1.25–1.62 s`, 4/6/8 rounds at `0.075 s` cadence) built from Public Domain US DoD live M249 SAW bursts reinforced with crisp 96 kHz 5.56 mm outdoor tails.
- **OPFOR PKM (7.62×54R, ~650 RPM)**: Dedicated new bank `SW_PKMBurst01..03` (`1.38–1.68 s`, 4/6/7 rounds at `0.093 s` cadence) built from real PKM live-fire cyclic rhythm layered with 96 kHz/24-bit CC0 7.62×54R outdoor cracks — clearly heavier and slower than the US M249 SAW while distinct from the 12.7 mm DShK.
- **40 mm Launchers & HE / M67 Frag Detonations**: `SW_GrenadeLaunch` (Public Domain USMC M32 live 40 mm pop), `SW_MK19Launch` (real MK 19 live range), and `SW_GrenadeImpact` / `02` / `03` (`1.98–2.15 s` real military HE blasts).
- **RPG-7 Launch & Warhead**: `SW_RPGLaunch01..02` (`1.48 s`, Public Domain USMC live RPG-7 firing) and `SW_RPGImpact01..02` (`2.50 s`, real shaped-charge shockwave + downrange warhead blast + rolling outdoor thunder, removing all synthetic whistle tones).
- **M136 AT-4 84 mm & Technical Catastrophic Cook-Off**: Dedicated new banks `SW_AT4Launch01..02` (`1.65–1.75 s`, Public Domain U.S. Army M136 AT-4 live launches), `SW_AT4Impact01..02` (`2.85 s`, heavy anti-armor concussion with deep sub-bass), `SW_VehicleCookoff01..02` (`3.30 s`, double-stage catastrophic fuel/ammo detonation), and upgraded `SW_ArmorFire` (`1.75 s`).
- **Balanced Tactical Mix**: Updated [RiverfrontWeaponEffects.cpp](../../Source/ModernCombatRTS/RiverfrontWeaponEffects.cpp), [RiverfrontGame.h](../../Source/ModernCombatRTS/RiverfrontGame.h), and [RiverfrontTechnical.cpp](../../Source/ModernCombatRTS/RiverfrontTechnical.cpp) so M4A1 (`0.56`), AK-47 (`0.58`), M249 SAW (`0.55`), and PKM (`0.58`) sit crisply alongside the DShK (`0.64`), while 40 mm (`0.96`), Frag (`1.00`), RPG (`1.08`), AT-4 (`1.18`), and Technical cook-offs (`1.25`) deliver authoritative weight with expanded spatial falloff (`165 m` inner / `380 m` falloff).

### 2. AAA 5-Layer 3D Volumetric Explosion VFX, Blast Craters & Camera Micro-Shake
- **3D Cycles OpenVDB Flipbooks** ([create_riverfront_volumetric_explosions.py](../../Tools/create_riverfront_volumetric_explosions.py)):
  - `T_Explosion_Fireball_6x6.png` (`2304×2304` RGBA = 36 `384×384` frames): 3D OpenVDB volumetric fireball erupting from 4200 K incandescent white-gold plasma through raging molten orange flames wrapped in sunlit self-shadowed black cauliflower diesel soot, dissolving cleanly to zero alpha.
  - `T_Explosion_DirtPlume_6x6.png` (`2304×2304` RGBA = 36 `384×384` frames): 3D OpenVDB vertical earth, brown topsoil, and dark Comp-B soot geyser with a brief base flash for realistic 40 mm, Frag, Mortar, and ground impacts.
  - `T_Explosion_ShockRing.png` (`1024×1024` RGBA): Supersonic expanding ground pressure & dust ring.
  - `T_Explosion_Crater.png` (`1024×1024` RGBA): Organic charred blast crater and radial soot scorch mark.
- **Smooth Sub-UV HDR Unreal Shaders** ([import_riverfront_explosion_vfx.py](../../Tools/import_riverfront_explosion_vfx.py)):
  - `M_ExplosionFlipbook` & `M_ExplosionDirtFlipbook`: Native UE 5.8 material graph smoothly crossfading adjacent `6×6` frames driven by `UV1.x` (`0..35`), with **selective fire-heat HDR emissive bloom** (boosting warm orange/white flame pixels up to `8.5×` while keeping dark soot smoke matte in daylight) and `DepthFade` ground blending.
  - `M_ExplosionShockwave` & `M_BlastCrater` (lit translucent instanced crater decal).
- **5-Layer `ARiverfrontGrenadeImpact` + Craters + Camera Shake** ([RiverfrontGrenadeImpact.cpp](../../Source/ModernCombatRTS/RiverfrontGrenadeImpact.cpp), [RiverfrontEnvironment.cpp](../../Source/ModernCombatRTS/RiverfrontEnvironment.cpp), [RiverfrontGame.cpp](../../Source/ModernCombatRTS/RiverfrontGame.cpp)):
  - Distinct per-ordnance profiles for `Grenade40mm` (tall sunlit vertical dirt geyser), `HandGrenade` (crisp Comp-B burst + radial steel shrapnel), `RPGShrapnel` (volumetric fireball mushroom + 5.8 m shockwave ring), `Mortar81mm` (colossal vertical earth plume + fireball), `AT4Impact` (twin volumetric fireballs + dual earth plumes + 7.8 m shockwave ring), and `TechnicalFireball` (triple staggered fuel/ammo cook-off fireballs + 8.8 m shockwave ring).
  - Persistent ground blast craters (`AddBlastCrater`, up to `160` instanced terrain-hugging decals) and distance-attenuated damped camera micro-shake (`TriggerCameraShake`).
  - Existing AT-4 directional backblast, muzzle puff, RPG backblast, smoke ignition, and glass shatter effects were preserved untouched.

## Reviewed Artifacts
- **Synchronized Audio + Video Proof Demo**: [combat-audio-and-explosions-demo.mp4](../../ReferenceArchive/Riverfront/Shared-weapon-audio/ingame-reviews/combat-audio-and-explosions-demo.mp4) (`20.4 s`, 1280×720 20 FPS H.264 + frame-accurate 48 kHz AAC mix of real US M4A1, M249 SAW, OPFOR AK-47, PKM, 40 mm M203, M67 Frag, RPG-7, and US M136 AT-4 destroying a Taliban Technical).
- **Side-by-Side Audio Audition Reel**: [riverfront-weapon-and-explosion-audition-reel.wav](../../ReferenceArchive/Riverfront/Shared-weapon-audio/audio-reviews/riverfront-weapon-and-explosion-audition-reel.wav) (starts with `SW_DShKBurst01` benchmark followed by every upgraded weapon and explosion cue).
- **Volumetric Flipbook Contact Sheets & In-Game Stills**: [volumetric-vfx-reviews/](../../ReferenceArchive/Riverfront/40mm-impact-effects/volumetric-vfx-reviews/) (`contact_fireball_6x6.png`, `contact_dirt_6x6.png`, and 5 verified close-up detonation frames).

## Sources & Credits
See [Riverfront Weapon Audio References](../riverfront-weapon-audio-references.md) for the complete source URL, timestamp, and license table (U.S. DoD Public Domain, CC0, and CC BY 3.0 attributions).

## Known Limitations & Follow-Ups
- **Suppressed vs unsuppressed PKM**: Because the Wikimedia CC BY 3.0 PKM meltdown clip used a suppressor on some late segments, its cyclic mechanical/belt cadence was layered with CC0 96 kHz/24-bit unsuppressed 7.62×54R outdoor cracks (`Mosin Nagant`, identical cartridge) to restore authentic outdoor unsuppressed muzzle snap.
- **Distance-filtered distant gunfire**: Future audio polish could add a low-pass distance reflection tail layer at extreme tactical zoom (`>120 m`).
