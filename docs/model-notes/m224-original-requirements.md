# M224 light mortar section design record

For the later changes to these modes, see the [support redesign](m224-support-redesign.md).

This records the gameplay requirements from Adam’s original brief and the later clarification about making each mode do something different on the map.

| Original design requirement | Riverfront implementation or open decision |
| --- | --- |
| Dedicated company support section separate from the rifle squads. Two light mortar teams with three crew members each. | MORTAR 1 is a distinct selectable unit with two crew stations and its own stock. The crew roles in the brief were leader, gunner, and ammunition bearer. Individual duties are a future animation pass. |
| **General Support.** Keep the two teams together and available to support any friendly infantry squad. | Any eligible spotting squad can submit a request. Two teams can participate while the section is together. |
| **Direct Support.** Keep the teams together and dedicate them to one specific infantry formation. | The section holds its position. Only the assigned squad can request support. Assigning a squad does not relocate the section. The current formation layer supports squads. |
| **Attached.** Detach one three-person team to travel with a chosen formation. | One team follows the assigned squad and handles its requests. The other stays visible at the split point. Selecting General or Direct sends the mobile team back to regroup. The reserve is part of the same section and is shown in place. It is not a separately selectable combat unit. |
| Three distinct responsibilities in the fire request chain. The observer identifies a point, a coordination step acknowledges the request, and the mortar team carries it out. | A player can request support from the selected infantry squad. The HUD shows observer, queued rounds, flight, and impact. The original brief also asked for a confirmation or readback beat and an explicit acknowledgement before fire. The game currently uses the queue as the acknowledgement. |
| A choice between a spotting round with observation and correction, or an immediate mission. The request should convey who is asking, their intent, the point, what has been spotted, the effect requested, and when to release it. | The build has one immediate queued mission with an eligible observer and friendly-area check. A spotting mission, a player-controlled follow-up on the map, and explicit release timing remain open design items. |
| Options for explosive, smoke screening, and illumination effects. Visual distinction between a deployed and mobile team. | This build has one impact round and a visible deployed prop. Screening and illumination gameplay effects are open. The preset omits distinct mobile equipment meshes and handheld variants. |
| Different equipment configurations, reach, fire rate, and ammunition are part of the source context. | Riverfront uses fictional map distances, setup time, delay, and stock chosen for play on this map. |

The brief included video, background, and doctrine references. This repository records the game requirements and the exterior art source. The [M224 reference gallery](../../ReferenceArchive/Riverfront/M224-light-mortar/visual-references.md) preserves the photo and review captures. [DVIDS exterior reference and credit](https://www.dvidshub.net/image/431657/marines-test-new-mortar-system)
