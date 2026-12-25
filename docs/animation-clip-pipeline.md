# Infantry Skeletal Animation Clip Pipeline

## Current Runtime Baseline

Infantry soldiers currently render through `FRiverfrontSoldierVisual::SkinnedBody` (`UPoseableMeshComponent`) in [RiverfrontSquad.h](../Source/ModernCombatRTS/RiverfrontSquad.h) and [RiverfrontSquad.cpp](../Source/ModernCombatRTS/RiverfrontSquad.cpp). Procedural joint transforms drive idle scans, walking strides, kneeling/prone cover poses, aiming pitch/yaw, grenade throws, AT4 deployment, melee, and buddy aid directly from C++.

This gives instant tactical responsiveness and exact weapon alignment, but locomotion cycles and complex transitions benefit from authored `UAnimSequence` clips blended under procedural upper-body aiming/recoil overlays.

## Asset Convention & Export Rules

Follow [.agents/skills/rts-gaming-skill/references/blender-3d-pipeline.md](../.agents/skills/rts-gaming-skill/references/blender-3d-pipeline.md) for cleanup, part-tagged weighting, and clip QA:

- **Target Unreal folder**: `/Game/Riverfront/Infantry/Anims/`
- **Single locked rest pose**: All clips derive from the exact armature rest pose matching `USInfantryBody` and `OpforInfantryBodies` (`max 4` bone influences per vertex).
- **Safe Blender FBX export**: `Apply Transform = OFF`, `Add Leaf Bones = OFF`, `scale = 1.0`, headless invocations via `Tools/riverfront_blender_qa.py` (`--background --python-exit-code 1`).
- **Required baseline clip set** (looping unless noted):
  - `AS_Soldier_Idle_Alert`
  - `AS_Soldier_Walk_Rifle` / `AS_Soldier_Jog_Rifle`
  - `AS_Soldier_Sprint`
  - `AS_Soldier_Crouch_Idle` / `AS_Soldier_Crouch_Walk`
  - `AS_Soldier_Prone_Idle`
  - `AS_Soldier_Reload_M4` (one-shot, notify `AnimNotify_ReloadComplete`)
  - `AS_Soldier_Grenade_Throw` (one-shot, notify `AnimNotify_Release`)
- **Required numeric QA before import**: planted foot slide (cm), lowest vertex `Z >= 0`, hips height range, and first-vs-last frame delta on looping clips.

## Core Bone Map

The existing `FRiverfrontSoldierVisual::BodyJoints` and `FHandRig` expect standard humanoid naming:

| Role | Bone Name | Notes |
| --- | --- | --- |
| Root/Pelvis | `Hips` | Locomotion bob, crouch/prone Z drop |
| Spine / Chest | `Spine`, `Spine1`, `Chest` | Upper-body aim pitch/yaw overlay |
| Head | `Neck`, `Head` | 100% rigid head/helmet weight |
| Arms | `Shoulder_L/R`, `UpperArm_L/R`, `LowerArm_L/R`, `Hand_L/R` | Rigid gear receives `0` arm weight |
| Hands | 5×2 finger bones | Driven by `FHandRig::Grip` |
| Legs | `UpperLeg_L/R`, `LowerLeg_L/R`, `Foot_L/R` | IK-planted contact feet in Blender |

## Incremental Runtime Migration Path

Do not rip out `UPoseableMeshComponent` until FBX clips are imported and verified in-engine. Introduce clips incrementally:

1. **Dual-component opt-in**: Add an optional `USkeletalMeshComponent* AnimBody` alongside `SkinnedBody` (`UPoseableMeshComponent*`), enabled only when `/Game/Riverfront/Infantry/Anims/AS_Soldier_Idle_Alert` loads cleanly.
2. **Lower-body clips + procedural upper-body overlay**: Drive locomotion via `UAnimSingleNodeInstance` or a lightweight `UAnimInstance` layered blend (`LayeredBlendPerBone` at `Spine`), keeping procedural aim yaw/pitch, weapon recoil, grenade windup, AT4 shoulder, and melee overrides in `AnimateSquad`.
3. **One-shot action parity**: Replace procedural throw/reload curves only after programmatic peak-velocity hit/release frames are stamped as `UAnimNotify` markers matching `RiverfrontHandGrenadeWindup`.
4. **LOD gating**: Reuse existing `FogAnimLod` (`0/1/2`) tiers from `ARiverfrontUnit::ApplyDistanceCullingAndLOD` to tick `AnimBody` at full rate up close, throttled mid-range, and paused in deep fog.
