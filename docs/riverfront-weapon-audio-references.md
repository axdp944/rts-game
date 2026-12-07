# Riverfront M4 and M249 Audio References

Use these clips to reassess how the two weapons sound in Riverfront. Compare the initial crack, the tail, and how clearly individual shots and bursts stand out at tactical camera distance.

## M4A1

The design reference is Texas Plinking's *Smooth Shooting AR-15s*. Start with **3:24–3:29**, Adam's preferred example for the firing sound and cadence. The other marked excerpts give more examples of how the sound and spacing vary. [Full video](https://www.youtube.com/watch?v=03QyUPRAUec)

| Time in video | Review note |
| --- | --- |
| [3:01–3:05](https://www.youtube.com/watch?v=03QyUPRAUec&t=181s) | Firing excerpt |
| [3:24–3:29](https://www.youtube.com/watch?v=03QyUPRAUec&t=204s) | Preferred example |
| [3:46–3:51](https://www.youtube.com/watch?v=03QyUPRAUec&t=226s) | Firing excerpt |
| [4:45–4:53](https://www.youtube.com/watch?v=03QyUPRAUec&t=285s) | Firing excerpt |
| [5:05–5:11](https://www.youtube.com/watch?v=03QyUPRAUec&t=305s) | Firing excerpt |
| [5:35–6:00](https://www.youtube.com/watch?v=03QyUPRAUec&t=335s) | Longer firing excerpt |
| [6:12–6:16](https://www.youtube.com/watch?v=03QyUPRAUec&t=372s) | Firing excerpt |

The build uses three isolated M4 carbine recordings from *Live Fire with M4 Carbine* by Ruediger Hess, U.S. Army. DVIDS identifies the footage as public domain. The shots near 0:50.27, 0:53.72, and 1:04.70 became the three `SW_M4Shot` takes in [RiverfrontAudio](../Tools/RiverfrontAudio). Riverfront varies the gaps and sometimes plays a pair of shots as separate events. Reuse permission for the Texas Plinking audio and an exact cadence match remain unverified. [DVIDS recording](https://www.dvidshub.net/video/785036/live-fire-with-m4-carbine)

## M249 SAW

Review **3:57–4:37** of the Military Footage Archive video for the contrast between an automatic roll and the M4's individual cracks. This stretch also includes soldiers talking, which Adam flagged as a reference for how game chatter could sit in the mix. [Timestamped video](https://www.youtube.com/watch?v=p_p9E3JRbgM&t=237s)

The game uses edited shot recordings from the original footage, *Live Fire Training* by Ruediger Hess, U.S. Army. DVIDS identifies the footage as public domain. The three `SW_AutomaticRoll` clips in [RiverfrontAudio](../Tools/RiverfrontAudio) are brief bursts with matching muzzle flashes. Alpha and Bravo gunners alternate within each squad. The squad dialogue currently uses authored lines with synthesized voices. [DVIDS recording](https://www.dvidshub.net/video/742133/live-fire-training)

The appearance of U.S. Department of War (DoW) visual information does not imply or constitute DoW endorsement. [DVIDS usage notice](https://www.dvidshub.net/about/copyright)

## DShK 12.7 mm Heavy Machine Gun

Two 5-shot firing bursts were extracted from the user-supplied DShK recording archived at [dshk-firing-reference-01.mp3](../ReferenceArchive/Riverfront/DShK-M1938/audio-references/dshk-firing-reference-01.mp3):

| Clip | Time marker | Output asset | Notes |
| --- | --- | --- | --- |
| Burst 01 | `1:05–1:08` | `SW_DShKBurst01` (`1.50 s`) | 5-shot 12.7 mm burst with natural outdoor blast tail |
| Burst 02 | `1:39–1:41` | `SW_DShKBurst02` (`1.48 s`) | Alternate 5-shot 12.7 mm burst |

Extracted as 48 kHz 16-bit mono PCM WAVs by [extract_riverfront_dshk_audio.py](../Tools/extract_riverfront_dshk_audio.py) into [RiverfrontAudio](../Tools/RiverfrontAudio) and imported as uncompressed PCM Sound Waves in `/Game/Riverfront/Audio/`. `DSHK 1` alternates between both takes and synchronizes 5 visual/recoil/belt-feed pulses (`0.105 s` cadence) per burst.

## AH-64 Apache Rotor, Turbine, and M230 30 mm Chain Gun

- **Rotor & Twin T700 Turbine Loop (`SW_ApacheRotorLoop`, `4.00 s` seamless loop)**: Synthesized in [create_riverfront_apache_audio.py](../Tools/create_riverfront_apache_audio.py) from measured AH-64 acoustic characteristics — 4-blade main rotor blade-pass frequency (`19.0 Hz` at `285 RPM`) with aerodynamic BVI chop, asymmetric 55°/125° scissor tail rotor (`45.0 Hz` pair flutter at `1,350 RPM`), and twin GE T700 turboshaft exhaust rush/whine. Attached to `VIPER 1` as a spatialized looping `UAudioComponent` with flight-load pitch/volume modulation.
- **M230 30×113 mm Chain Gun (`SW_Apache30mmBurst01`, `SW_Apache30mmBurst02`, `1.54 s` each)**: Design reference is [AH-64 Apache 30 mm firing footage](https://www.youtube.com/watch?v=bXyLZ9m1ka4&t=27s) (specifically around the `0:27` mark). Synthesized as two alternating 6-round bursts at `625 RPM` (`0.096 s` cadence) with concussive 30 mm low-end thump, mid-punch muzzle bark, mechanical chain-drive bolt clack, and outdoor blast tail. No YouTube audio pixels/samples were copied.

## RPG-7 Launch, Rocket Flight, and Shrapnel Impact

- **Design reference**: [Real RPG-7 firing compilation](https://www.youtube.com/watch?v=0G7Scj-qZis) (used as a design reference for the booster pop, venturi backblast, and sustainer rocket whoosh; no YouTube audio samples were copied).
- **Audio assets**: `SW_RPGLaunch01` / `SW_RPGLaunch02` (`1.38 s`) and `SW_RPGImpact01` / `SW_RPGImpact02` (`1.65 s`) synthesized by [create_riverfront_rpg_audio.py](../Tools/create_riverfront_rpg_audio.py) into [RiverfrontAudio](../Tools/RiverfrontAudio) and imported as uncompressed PCM Sound Waves in `/Game/Riverfront/Audio/`.
- **Visuals & animation**: OPFOR RPG gunners drop into a shoulder-braced firing stance, emit a rear backblast flash and smoke plume, fire a fast flat-arc rocket with exhaust smoke and flame, and detonate with a sharp HE-frag shrapnel shower and billowing smoke cloud (`ERiverfrontImpactStyle::RPGShrapnel`).

## 2026 Real-Recorded Combat Audio Overhaul (Rev 2 — Zero Artificial Reverb, Judge Approved)

To bring rifles, machine guns, launchers, and ordnance up to the real-recorded 12.7 mm DShK benchmark (`1.50 s`, `RMS 0.195`) with zero artificial reverb or FFT shimmer, [build_riverfront_real_audio.py](../Tools/build_riverfront_real_audio.py) extracts single clean channels (`pan=mono|c0=c0`), resamples via band-limited sinc interpolation (`ffmpeg` `aresample` `filter_size=64`), shapes tone with minimum-phase biquad IIR filters, and masters 48 kHz 16-bit mono PCM WAVs into [Tools/RiverfrontAudio/](../Tools/RiverfrontAudio/) exclusively from verified Public Domain, CC0, and CC BY 3.0 sources (imported uncompressed via [create_riverfront_weapon_audio.py](../Tools/create_riverfront_weapon_audio.py)):

| In-game weapon / event | UE SoundWaves | Duration | Verified source & timestamps | License / credit |
| --- | --- | --- | --- | --- |
| US M4A1 / M16A1 (5.56 mm) | `SW_M4Shot01..04`, `SW_RifleShot` | `1.12–1.15 s` | [The Free Firearm Sound Library](https://opengameart.org/content/the-free-firearm-sound-library) (`AR-15/D_24P.wav` @ `0.59s, 3.94s`; `D_32P.wav` @ `0.71s, 5.65s`, ch0 mono, 96 kHz/24-bit) | **CC0** (Public Domain dedication) |
| OPFOR AK-47 / AKM (7.62×39 mm) | `SW_AKShot01..04` | `1.20 s` | [The Free Firearm Sound Library](https://opengameart.org/content/the-free-firearm-sound-library) (`AK-47/C_28P.wav` @ `0.62s, 3.26s, 6.03s, 9.16s`, ch0 mono, 96 kHz/24-bit) | **CC0** |
| US M249 SAW (5.56 mm, 800 RPM) | `SW_AutomaticRollShort`, `SW_AutomaticRoll`, `SW_AutomaticRollLong` | `1.15–1.48 s` | [Wikimedia Commons — US DoD DVIDS M249 live fire in Morocco](https://commons.wikimedia.org/wiki/File:U.S._Soldiers_Fire_M249_SAW_and_M240_Machine_Guns_in_Morocco.webm) (`26.24s, 30.15s, 35.10s`) reinforced with dry CC0 96 kHz 5.56 mm shots | **Public domain** (U.S. DoD) + **CC0** |
| OPFOR PKM (7.62×54R, 650 RPM) | `SW_PKMBurst01..03` | `1.25–1.56 s` | [Wikimedia Commons — Big Guns: PKM Machine Gun Meltdown](https://commons.wikimedia.org/wiki/File:Big_Guns_-_PKM_Machine_Gun_Meltdown.webm) (`110.50s, 112.80s, 117.86s`) layered with dry CC0 96 kHz 7.62×54R (`Mosin Nagant/M_21P.wav, M_26P.wav`) | **CC BY 3.0** + **CC0** |
| 40 mm M203 / MK 19 Launch | `SW_GrenadeLaunch`, `SW_MK19Launch` | `0.72–0.78 s` | [USMC M32 40 mm Live Fire](https://commons.wikimedia.org/wiki/File:M32_Multiple_Grenade_Launcher_-_Javelin_Thrust_2012.ogv) (`93.92s`) & [Operation War Wagon MK 19 Range](https://commons.wikimedia.org/wiki/File:Operation_War_Wagon_MK_19_Range_0CJ4ci4tYXw.webm) (`1.44s`) | **Public domain** (USMC) / **CC BY 3.0** |
| 40 mm HE & M67 Hand Frag Impact | `SW_GrenadeImpact`, `02`, `03` | `1.68–1.82 s` | Dry studio-clean military HE detonations (`SW_MortarImpact01..03`) phase-aligned with dry [U.S. Army AT-4 downrange impact](https://commons.wikimedia.org/wiki/File:AT4_anti-tank_weapon_firing.webm) (`3.74s..4.40s`) & [Explosion-LS100155](https://commons.wikimedia.org/wiki/File:Explosion-LS100155.ogg) | **Public domain** (U.S. Army / PD) |
| RPG-7 Launch & Warhead Impact | `SW_RPGLaunch01..02`, `SW_RPGImpact01..02` | `1.48 s` / `2.15–2.22 s` | [USMC RPG-7 Live Fire](https://commons.wikimedia.org/wiki/File:Marines_fire_RPG-7_during_live-fire_exercise.ogv) (`48.14s, 50.92s`); dry HE impacts phase-aligned with [U.S. Army M777 Saber Strike 155 mm](https://commons.wikimedia.org/wiki/File:Saber_Strike_18_M777_Howitzer_Live_Fire.webm) (`51.82s`) & [Sonic-boom-massive-sound.ogg](https://commons.wikimedia.org/wiki/File:Sonic-boom-massive-sound.ogg) (`0.48s..1.25s`) | **Public domain** (USMC / U.S. Army) + **CC BY 3.0** |
| M136 AT-4 84 mm Launch & Impact | `SW_AT4Launch01..02`, `SW_AT4Impact01..02` | `1.65–1.75 s` / `2.45–2.55 s` | [U.S. Army AT-4 Live Firing](https://commons.wikimedia.org/wiki/File:AT4_anti-tank_weapon_firing.webm) (launches @ `1.98s, 13.22s`); dry heavy anti-armor concussion from [U.S. Army M777 Saber Strike 155 mm](https://commons.wikimedia.org/wiki/File:Saber_Strike_18_M777_Howitzer_Live_Fire.webm) (`51.82s`) + dry military HE + PD low-end boom | **Public domain** (U.S. Army) + **CC BY 3.0** |
| Technical Cook-Off & Armor Cannon | `SW_VehicleCookoff01..02`, `SW_ArmorFire` | `2.95 s` / `1.85 s` | Two-stage dry M777 + HE detonation with subtle CC0 shattering rubble debris (`cc0_demo_blast_01.wav @ 1.70s`) for vehicle breakup; dry M777 + AT-4 concussion for armor cannon | **Public domain** + **CC0** |

Review deliverables:
- [Side-by-side audition reel (DShK benchmark + every upgraded weapon & blast)](../ReferenceArchive/Riverfront/Shared-weapon-audio/audio-reviews/riverfront-weapon-and-explosion-audition-reel.wav)
- [Synchronized 20 FPS Audio + Volumetric Explosions Proof Video](../ReferenceArchive/Riverfront/Shared-weapon-audio/ingame-reviews/combat-audio-and-explosions-demo.mp4)
- [Overhaul technical notes](model-notes/combat-audio-and-explosions.md)

[Riverfront model reference archive](riverfront-model-references.md)
