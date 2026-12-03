# DShK team shadow readability

Revised 2026-11-28 after the user noted that the receiver and crew became too dark in the game. The [prior integration captures](../../ReferenceArchive/Riverfront/DShK-M1938/game-integration-01/README.md) supplied the baseline. The [original reference gallery](../../ReferenceArchive/Riverfront/DShK-M1938/visual-references.md) continues to inform the gun's dark finish, olive mount and crew appearance.

The scene's sky fill now has intensity 2.6 instead of 1.38 and a restrained warm lower-hemisphere color of (0.14, 0.13, 0.11) to represent ground bounce. This is a scene lighting correction, so other shaded units and structures also receive the fill. The sun and exposure retain their established settings.

The runtime blued-steel material now uses linear base color (0.050, 0.060, 0.058), metallic 0.42 and roughness 0.54. This broadens the shaded response of the coated finish while retaining its dark color. The crew retains its skin textures and wardrobe colors; no emissive material or attached fill light was added.

Implementation lives in [scene lighting](../../Source/ModernCombatRTS/RiverfrontEnvironment.cpp) and the reproducible [support material refresh](../../Tools/refresh_riverfront_support_materials.py). The approved model sources and game assemblies remain under [DShK source assets](../../SourceAssets/Riverfront/DShK-M1938/) and [support runtime GLBs](../../SourceAssets/Riverfront/SupportUnits/).

The [matched before/after gallery](../../ReferenceArchive/Riverfront/DShK-M1938/shading-review-02/README.md) preserves idle and elevated-aim captures at the same camera, placement and capture times. [Archive tool](../../Tools/archive_riverfront_dshk_shading.py) records sizes and SHA-256 checksums in the local manifest and measures fixed screen regions as supporting evidence. Those measurements describe screenshot luminance, not physical surface reflectance.

This pass changes presentation rather than unit rules. The existing [unit roles, decisions and integration limitations](apache-dshk-game-integration.md) still apply. Production lighting should also be evaluated across other maps and times of day.

## Verification

Win64 Development, Editor and the updated package built successfully. Both editor and packaged game reviews completed reciprocal fire and a surviving Apache retreat, retaining the baseline contact health values of 104 and 48. The added support materials produced no usage fallback warnings.

The final packaged idle capture increased median screenshot luminance in the receiver region from 3.79 to 20.22, tunic from 12.37 to 23.80, and face region from 8.86 to 12.92 on an 8-bit scale. The nearby road region changed from 139.04 to 132.55. Visual inspection confirmed clearer receiver and clothing structure in idle and elevated poses, with deep contact shadows and the shade beneath headwear still present. The Apache and surrounding scene were also inspected for excess brightness.

[Packaged verification record](../../ReferenceArchive/Riverfront/DShK-M1938/shading-review-02/verification.json) · [Screen-region measurements](../../ReferenceArchive/Riverfront/DShK-M1938/shading-review-02/measurements.json)
