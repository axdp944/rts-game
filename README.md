# Modern Combat RTS

Windows C++ project for Unreal Engine 5.8.4. Natural Valley is the playable map. Bootstrap hosts the deployment menu. See the [development charter and plan](docs/modern-combat-rts-charter-and-plan.md) for the tactical visual references and prototype scope.

## Windows development

Use Unreal Engine 5.8.4, Visual Studio 2022 C++ Build Tools, the Windows SDK, and a .NET Framework SDK. The .NET Framework SDK is a separate Visual Studio Installer component, such as **.NET Framework 4.8 SDK**.

Run from the workspace root in PowerShell. Update the installation path if needed.

```powershell
$engineRoot = 'C:/Epic/UE_5.8/Engine'
$projectFile = (Resolve-Path -LiteralPath './ModernCombatRTS.uproject').Path

# On this PC, use the locally extracted .NET Framework SDK when available.
$localAutoSdk = Join-Path $env:LOCALAPPDATA 'ModernCombatRTS/Toolchain/AutoSDK'
if (Test-Path -LiteralPath $localAutoSdk) {
    $env:UE_SDKS_ROOT = $localAutoSdk
}

& "$engineRoot/Build/BatchFiles/Build.bat" ModernCombatRTSEditor Win64 Development "-Project=$projectFile" -WaitMutex -NoHotReloadFromIDE
```

Open the project in Unreal Editor after the build succeeds.

```powershell
& "$engineRoot/Binaries/Win64/UnrealEditor.exe" $projectFile
```

## Package and launch

```powershell
$archive = Join-Path (Get-Location).Path 'Builds/RiverfrontOpforSquadWin64'
& "$engineRoot/Build/BatchFiles/RunUAT.bat" BuildCookRun "-project=$projectFile" -platform=Win64 -clientconfig=Development -build -cook -stage -package -pak -iostore -archive "-archivedirectory=$archive" -nop4 -unattended -utf8output -nodebuginfo
```

Run `Builds/RiverfrontOpforSquadWin64/Windows/ModernCombatRTS.exe` to open the deployment menu and select Natural Valley. Keep the entire packaged folder together when moving or sharing the build.

## Natural Valley and visibility testing

Natural Valley starts with fog enabled and AI on hold. Toggle AI in the placement palette to start autonomous engagements. Hold F3 to access the palette in windows shorter than 720 pixels.

| Control | Action |
| --- | --- |
| Y | Cycle Defensive, Tactical, Stealth and Aggressive |
| Shift+Y | Cycle weapons free, return fire, hold fire and 30/75/150 m triggers |
| Left Ctrl over terrain | Preview sightlines and exposure to known contacts |
| C | Designate a suppression zone |
| L | Toggle the player fog display while retaining individual observation checks |

Stealth slows movement and defaults to holding fire. Stay still in cover or concealment for six quiet seconds to prepare an ambush. Incoming fire permits a defensive response. A **FIRE** marker indicates an estimated source. The estimate can be suppressed even when individual troops remain hidden. **SOUND** marks a less precise cue.

The development level VisibilityQA uses a separate copy of Natural Valley. Launch a scenario or run the headless checks from the project root using the variables above.

```powershell
& "$engineRoot/Binaries/Win64/UnrealEditor.exe" $projectFile /Game/Maps/VisibilityQA -game -VisibilityCase=Compound -VisibilityMetres=24
& ./Tools/test_visibility_qa.ps1
```

Use `-VisibilityProof` for a HUD screenshot after six simulation seconds in a development build. Review captures go to the ignored `ReferenceArchive/Riverfront/VisibilityQA/` directory. The [implementation plan](docs/visibility-gameplay-plan.md) lists observation and balance checks.

## Legacy Riverfront controls (archived)

| Input | Action |
| --- | --- |
| W, A, S, D or arrow keys | Pan |
| Hold Q / E | Rotate the tactical view counterclockwise / clockwise |
| Mouse wheel | Zoom |
| 1 / 2 | Elevated tactical view / lower riverfront view |
| F | Center the lower camera on the selected unit and zoom in |
| Hover a soldier in the close-up view | Identify the weapon carried by a member of the selected squad |
| Left click | Select an Allied squad or vehicle |
| Right click on ground | Move the selected unit |
| Right click an OPFOR marker | Order the selected unit to attack |
| X | Stop the selected unit’s current order |
| R | Restart the encounter |
| Tab | Inspect the division shipment or return to the tactical view |
| Exit button | Close the game from either view |

The Allied force has nine blue units and OPFOR has four red units. Attack orders move the Allied unit into range and clear sight before firing. OPFOR returns fire at opposing units in range after the first Allied volley. Warehouses, containers, and storage tanks block ground-to-ground shots; aircraft use simplified elevated sightlines. Health bars and tracers show the exchange, and the encounter ends when either side runs out of active units.

**Viper 1** is the Allied Apache attack helicopter. Select its blue marker, then right-click to fly or attack and press F to inspect it. **DSHK 1** is a stationary Taliban heavy machine-gun position with a gunner and crouched loader. It threatens aircraft within its forward arc; ground units can clear the position or approach its flank. Both guns show recoil, smoke and ejected cases, and the DShK belt feeds while firing. Apache rocket pods are currently visual art. [Integration, tradeoffs and review notes](docs/model-notes/apache-dshk-game-integration.md)

**Jackal 1** is the Allied Humvee with a roof-mounted MK 19 40 mm grenade launcher. It starts between Bravo and Rover 1 and uses the same move and attack controls. The Humvee moves faster and has less health than the armored vehicles. Its launcher traverses independently and fires short three-grenade bursts with visible arcs, a distinct sound, and damage on impact.

Infantry squads have six soldiers in Alpha and five in Bravo. Alpha includes the squad leader. Each team has a team leader and two riflemen with M4A1s, an automatic rifleman with an M249 SAW, and a grenadier with an M16A1 and M203. The squad leader carries an M4A1 for this prototype. Alpha, Bravo, and Charlie are US infantry squads. Each fields the approved eleven-person roster with fitted carriers, soft packs, covered ACH helmets, ComTac-style headsets, sleeve ranks, and individual faces. Six soldiers have mustaches and three wear wraparound sunglasses. The M4A1 has a compact silhouette, the M249 has a broad olive ammunition pouch, and the grenadier rifle has a longer profile with a visible underbarrel attachment.

Idle soldiers scan, wander close to the formation, kneel, set down packs, or lie back to rest. Each soldier has a separate stride and recoil pose. In combat, soldiers lie prone in the open, duck and lean near concrete barriers, or crouch into brush. Solid cover modestly reduces incoming squad damage when soldiers occupy it. Brush provides visual concealment, and the tactical markers stay visible.

M4 shots have uneven timing. A squad's two M249 gunners alternate brief recorded bursts with synchronized muzzle flashes and tracers. The mix leaves a gap between bursts so the rifles and squad chatter have room to come through. Rifle and automatic fire still use squad-level volleys for damage. Each grenadier can launch roughly four to six grenades per minute in a sustained engagement, with a random 10–15 second wait between shots. Grenades have a visible arc, distinct launch and impact cues, and a separate squad-level hit when the target remains near the impact point. Alpha and Bravo leaders have six brief exchanges with variable reply timing. The squad can hold a voice line until its own automatic fire fades. Armored turrets aim independently from the hull and the barrels recoil.

The shipment demonstration remains available under Tab. Combat currently uses health, range, and shot cooldowns. Alpha begins with 18 available ammunition. The division's 20-ammunition shipment takes 32 seconds in the interactive build. The same state drives the operational shipment panel and the tactical HUD.

## Verification and asset sources

The standalone [radio effects CLI](docs/radio-fx-cli.md) analyzes reference recordings, prepares clean dry speech through an optional TTS backend hook, and applies configurable tactical handset DSP using `radio_fx.py`.

The Unreal automation test `ModernCombatRTS.Riverfront.ShipmentCreditsOnce` checks that the cargo is unavailable in transit and credits the receiving unit exactly once. The packaged build accepts `-RiverfrontCaptureDir=<absolute-path>` to exercise a squad move, both cameras, and the shipment handoff. Add `-RiverfrontFrames` to capture the review sequence as numbered PNGs or `-RiverfrontHumveeProof` to capture Jackal 1 moving and engaging a target.

The industrial geometry, terrain layout, vehicles, and OPFOR squad silhouettes are original prototype geometry. The M16, MK 19, and armor effects and the temporary squad voices are synthesized. To regenerate the voices, run `Tools/create_riverfront_squad_voice.ps1`, then run `Tools/create_riverfront_weapon_audio.py` with the Unreal Python commandlet. The import script reads the three M4 shots and three M249 bursts in `Tools/RiverfrontAudio` and saves them as uncompressed PCM Sound Waves. The imported surface maps and tree are CC0 assets from Poly Haven. The tree was simplified for real-time use. The included Unreal assets are sufficient to build and run. [Poly Haven license](https://polyhaven.com/license)

The recorded M4 and M249 cues come from footage by Ruediger Hess, U.S. Army, identified as public domain by DVIDS. [M4 and M249 audio references and source credits](docs/riverfront-weapon-audio-references.md)

The appearance of U.S. Department of War (DoW) visual information does not imply or constitute DoW endorsement. [DVIDS usage notice](https://www.dvidshub.net/about/copyright)

The US heads and uniform are adapted from Microsoft Rocketbox and use the project’s field equipment. The packaged game includes the [Rocketbox license](Content/ThirdPartyNotices/Microsoft-Rocketbox.txt). To reimport the US art, run `Tools/import_riverfront_us_infantry.py` with the Unreal Python commandlet and PythonScriptPlugin and EditorScriptingUtilities enabled. The script reads the import-ready meshes and baked textures in `Tools/RiverfrontUSInfantryArt.zip`.

The modular OPFOR infantry and weapon meshes are original game art. To rebuild them, run `python Tools/create_riverfront_squad_models.py`, then use the Unreal Python commandlet to run `Tools/import_riverfront_squad_models.py` with PythonScriptPlugin and EditorScriptingUtilities enabled.

The M249 prop uses a separate mesh and shares the carbine finish. To rebuild it, run `python Tools/create_riverfront_m249_prop.py` and import it with the Unreal Python commandlet using `Tools/import_riverfront_m249_prop.py`. See the [model reference archive](docs/riverfront-model-references.md) for the photo gallery.

To rebuild the Humvee art, run `python Tools/create_riverfront_humvee_models.py` and `python Tools/create_riverfront_humvee_textures.py` (the texture generator uses NumPy and Pillow 10.1 or later). Import the results with `Tools/import_riverfront_humvee_models.py` using the same Unreal commandlet and plugins.

The turret art combines the flared sand-colored side plates from the project reference with a separate forward shield. The vehicle photo informed the spacing around the gunner, and the side profile informed the launcher's stepped cover and barrel silhouette. [USMC Humvee at Yuma](https://www.dvidshub.net/image/2677566/sand-sharks-hone-skills-with-crew-served-weapons) � [USMC MK 19 side profile](https://www.dvidshub.net/image/5619115/mk-19-range)

- Surface maps from [Leafy Grass](https://polyhaven.com/a/leafy_grass), [Asphalt 06](https://polyhaven.com/a/asphalt_06), [Concrete Floor 02](https://polyhaven.com/a/concrete_floor_02), [Brick Wall 001](https://polyhaven.com/a/brick_wall_001), [Corrugated Iron](https://polyhaven.com/a/corrugated_iron), [Factory Wall](https://polyhaven.com/a/factory_wall), and [Dry River Pebbles](https://polyhaven.com/a/dry_river_pebbles).
- Near-field trees from [Tree Small 02](https://polyhaven.com/a/tree_small_02).

## Local Sprint 0 verification

The Win64 Development package loaded Riverfront on Unreal 5.8.4 and Direct3D 12. The capture run verified Alpha reached the scripted waypoint, switched both cameras, and received its 20 ammunition exactly once. The separate Unreal shipment automation test passed.

The elevated camera profile used the NVIDIA TITAN RTX at 1280×720 with the project defaults and screenshot capture disabled. After excluding the first 120 frames, 360 samples had a median frame time of 7.08 ms and a p95 of 12.83 ms. Unreal wrote a complete CSV. The profiling launcher returned 777003 during shutdown, while the ordinary packaged capture run exited with code 0.

The two tactical captures, logistics screenshot, gameplay clip, and CSV are in `Builds/RiverfrontReview/Final`.

## Combat verification

The Unreal automation test `ModernCombatRTS.Riverfront.EngagementRules` covers fire cooldowns, applying damage, defeat, and obstruction. Run the packaged executable with `-RiverfrontCombatProof -RiverfrontCaptureDir=<absolute-path>` to exercise the opening exchange, OPFOR return fire, and defeat of the targeted unit. Use `-RiverfrontSquadProof` with a capture directory to inspect idle, movement, prone, and cover poses and a grenade in flight. Use `-RiverfrontInfantryArtProof` with a capture directory for close-ups of all three weapon roles. Add `-RiverfrontFrames` to sample intermediate frames for the combat and squad captures.
