# US infantry cover and rifle posture

The [local gallery](../../ReferenceArchive/Riverfront/US-infantry/cover-stance-02/README.md) contains the four supplied references. The two gameplay shots show the idle and combat problems at a sandbag wall. The standing and kneeling photos informed the shoulder contact, cheek angle and sight line. The player supplied the images without photographer credits. None of the images is part of a game texture or mesh.

## Runtime pose

[RiverfrontSquad.cpp](../../Source/ModernCombatRTS/RiverfrontSquad.cpp) places the rifle by the butt pad in the right shoulder pocket. It compensates for torso angle so a prone soldier can sight forward. Recoil rotates about that contact. The M4, SAW and launcher-equipped M16 use measurements from the project's [M4](../../Tools/create_riverfront_m4_variants.py), [M249](../../Tools/create_riverfront_m249_prop.py) and [M16](../../Tools/create_riverfront_m16_m203_prop.py) builders. The existing [articulated hands](us-infantry-hands.md) follow the resulting weapon transform.

One standing carbine user carries the rifle muzzle down after a quiet pause. A short procedural webbing segment joins the shoulder and stock. It approximates a single-point sling without cloth physics. The original body and weapon assets are unchanged.

## Review setup

Run the game with `-RiverfrontSandbox -RiverfrontCoverShowcaseProof -RiverfrontLineReview -RiverfrontCaptureDir=<absolute path>`. Repeat with `-RiverfrontSingleWall` for the limited-capacity case. Allow 21 simulation seconds. [The review scene](../../Source/ModernCombatRTS/RiverfrontSandbox.cpp) starts with a relaxed squad, orders it to cover, measures world positions and minimum spacing, then orders an attack. Search the log for `RIVERFRONT_LINE_REVIEW`.

At both 20 and 50 simulation steps per second the squad placed six soldiers on the ordered wall and five on the neighboring section. Nobody went prone. With the second section removed the same five took prone positions. Closest spacing in these runs was 0.943 m. The first side views showed the eyes above the optics. The final pass adjusted the head toward the sight axis by up to 6 cm. This is an approximate sight line shared across head variants.
