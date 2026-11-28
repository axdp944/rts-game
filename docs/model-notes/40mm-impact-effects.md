# Riverfront 40 mm impact effect

The M203 and MK 19 share one world effect. A dark smoke column rises while a lower tan dust cloud spreads along the surface. Small flecks of dirt appear briefly, and the smoke fades over several seconds. The MK 19's three staggered shots can leave several clouds visible at once. Each impact plays its sound at the landing point.

The first photo guided the outdoor scale and soft edges. The second guided the separation between the smoke column and the lighter dust. The third guided the dense center and short-lived debris. The three supplied photos were used as visual references. [40 mm impact reference gallery](../../ReferenceArchive/Riverfront/40mm-impact-effects/visual-references.md)

Riverfront starts with a 65% near-target roll for the M203 and 55% per MK 19 round. Each roll picks a varied point in its band, including near-target rolls. The projectile, sound, and effect use that point. The assigned unit can take damage if it is still close enough at impact. Those settings are for game balance. Dust and debris are visual effects.

The particle animation lives in [RiverfrontGrenadeImpact.cpp](../../Source/ModernCombatRTS/RiverfrontGrenadeImpact.cpp). Generate the shared [impact material](../../Content/Riverfront/Effects/M_GrenadeImpact.uasset) with [the Unreal Python commandlet script](../../Tools/create_riverfront_grenade_impact_material.py). To capture review frames, pass `-RiverfrontGrenadeFrames` with `-RiverfrontCaptureDir=<absolute-path>` and either `-RiverfrontSquadProof` or `-RiverfrontHumveeProof`.

The Windows build was packaged and reviewed using Charlie's M203 at the low camera angle and Jackal 1's MK 19 at the tactical angle. The MK 19 review recorded one hit and two misses in the opening burst, with three distinct landing points. The gallery preserves stills from both views and a silent clip. [In-game animation preview](../../ReferenceArchive/Riverfront/40mm-impact-effects/game-and-studio-reviews/riverfront-40mm-preview.mp4)

## Impact audio revision

The impact sound now starts with a sharp broadband crack over a short low thump. Three quieter reflections lead into a diffuse tail. The M203 and MK 19 share three original synthesized takes, with immediate repeats avoided. Impacts retain positional playback and the MK 19 uses a slightly lower level per round to leave headroom during a burst.

Run [the audio generator](../../Tools/create_riverfront_grenade_impact_audio.py) with the Unreal Python commandlet to regenerate and import the cues. The archived comparison plays the previous cue, one revised cue, and three revised impacts at the MK 19 burst spacing. [Before and after audio](../../ReferenceArchive/Riverfront/40mm-impact-effects/audio-reviews/riverfront-impact-audio-comparison.wav)
