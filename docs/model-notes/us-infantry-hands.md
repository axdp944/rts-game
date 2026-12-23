# US infantry hand articulation

The [review gallery](../../ReferenceArchive/Riverfront/US-infantry/hand-rig-01/README.md) preserves the player's two screenshots and the sandbox comparisons. The front view showed an open hand extending through the rifle. The original mesh bound the palms and fingers to the forearms.

## Model and animation

[The rig generator](../../Tools/rig_riverfront_us_hands.py) reads the existing project's `SK_USInfantry.glb` from [the US art archive](../../Tools/RiverfrontUSInfantryArt.zip). This mesh supplies the geometry, UVs and original skin. The screenshots were visual references only. Each forearm now has a palm with five individually weighted two-joint chains. The weight regions use the original hand proportions and will need recalibration after any topology change.

[RiverfrontSquad.cpp](../../Source/ModernCombatRTS/RiverfrontSquad.cpp) places wrists relative to the weapon and turns the palms for a vertical grip or an under-barrel hold. The trigger finger bends on the shot timer. Free hands relax as the grip releases. Fingers use preset angles, with no collision solver or independent nail joints. The separate OPFOR meshes retain their original rigs.

## Reproduction

Run Unreal Editor's PythonScript commandlet with `-EnablePlugins=PythonScriptPlugin -run=pythonscript -script=<absolute path to Tools/rig_riverfront_us_hands.py>` on this project. It writes a temporary GLB to `Intermediate/HandRig` and saves `SK_USInfantryHands` and its skeleton in [the US content folder](../../Content/Riverfront/Infantry/US/). The original mesh remains available. The standard uniform and equipment materials must already be installed.

Run the game with `-RiverfrontSandbox -RiverfrontInfantryArtProof -RiverfrontHandReview -RiverfrontCaptureDir=<absolute directory>` for close-ups. Allow at least 13 simulation seconds. The generated GLB passed checks for joint coverage, normalized weights, valid triangle indices and inverse bind matrices.

## Review

The first in-game pass buried the support hand in the larger housings. The final pass uses a 23.2 cm elbow-to-wrist distance and offsets based on [the SAW](../../Tools/create_riverfront_m249_prop.py) and [launcher](../../Tools/create_riverfront_m16_m203_prop.py) geometry. Sandbox close-ups show separate grips on the M4 foregrip and rail, visible fingers under the SAW and launcher, and a relaxed off hand. Some fingertip overlap remains possible. The combat run completed, but movement and casualty response obscured individual trigger motions.
