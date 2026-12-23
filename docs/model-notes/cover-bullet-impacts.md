# Bullet marks on cover

The [local review gallery](../../ReferenceArchive/Riverfront/CoverProps/impact-review-01/README.md) includes the two annotated player screenshots. They show paired cylinders over empty space near the tops and ends of sandbag walls and rubble. The images were used for visual comparison only.

The game retains the existing ballistic hit boxes. [RiverfrontEnvironment.cpp](../../Source/ModernCombatRTS/RiverfrontEnvironment.cpp) projects a decal inward from the hit face, with depth limited by the cover thickness. A visible surface must receive the mark. Empty pixels between objects stay clear. The projection can span more than one nearby facet of a broken surface. Moving technicals have separate chassis damage effects.

[The material generator](../../Tools/create_riverfront_impact_decal.py) builds [M_BulletImpact](../../Content/Riverfront/Effects/M_BulletImpact.uasset) in the Unreal PythonScript commandlet. The pattern uses a dark central tear, broken edges and a soft dust falloff. Surface type, seed and projection axis arrive through decal color. The shader reduces streaking on faces nearly parallel to the projection. No external texture is used. Components are recycled at 420 marks or after 180 seconds. Changing a cover damage stage clears affected marks.

For a repeatable comparison, run the game for 14 simulation seconds with `-RiverfrontSandbox -RiverfrontCoverShowcaseProof -RiverfrontImpactReview -RiverfrontCaptureDir=<absolute directory>`. [The test](../../Source/ModernCombatRTS/RiverfrontSandbox.cpp) traces a seeded spread of rounds into sandbags and rubble, captures two angles, and clears the rubble marks.

The 90-round sandbox review showed small, dark punctures in the fabric and brighter broken edges on rubble. The side views showed no suspended discs. The same-angle rubble comparison confirmed the marks cleared. Sandbag damage is subtle in shadow. The effect adds no physical holes or changes to cover strength.
