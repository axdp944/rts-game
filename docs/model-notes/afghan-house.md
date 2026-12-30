# Two-storey Afghan house

In Natural Valley, hold F3 and choose House under Cover. Place it on a clear, level patch at least 13 m across. When placing infantry, hold Shift and click the house to put a squad on the roof. Allied infantry use the roof automatically. Taliban squads fill the ground floor, upper floor and roof in that order unless you use Shift. Each level holds one squad. Opposing forces cannot share a house.

At a road junction, a roof squad can shoot over low cover that cuts off the ground-floor windows. The parapet protects the squad against rifle fire and the marksman has a central firing port. Under explosive fire the indoor squads have better protection. In an intact house, the roof takes 74% of normal blast damage and the interior takes 30%. Garrisons hold the building. The indoor squads keep their assigned windows. Roof sentries can shift between firing ports.

## Revision 04

Small-arms impacts leave individual scars. Concentrated fire chips through the struck bay in two steps. A fresh bay takes roughly 50 rifle or 34 automatic impacts to open a small hole. Small arms alone cannot collapse the house. Each bay tracks one growing opening.

A first 40 mm hit makes a medium breach. A second hit on that bay widens it, and a third can open it as far as an RPG or AT4 strike. Mortars and rockets can break the roof deck. A follow-up overhead shot through an opening can reach the floor below. Focusing fire on a bay opens a firing lane faster, while spreading fire exposes defenders on more than one side.

The collapse threshold is 16 structural damage points. A 40 mm hit contributes 0.6, an RPG or AT4 contributes 2, a mortar or Hydra contributes 1.6, and a Hellfire or tank shell contributes 4. Local cover loss is capped per section.

See the [damage sequence](../../ReferenceArchive/Riverfront/Afghan-house/revision-04/stages.jpg) for bullet marks, widening breaches, overhead damage and collapse.

## Revision 03

The parapet has five firing ports per side. Six roof sentries normally watch all four sides. When fire comes from one side they can bring five rifles to that wall and keep one sentry watching the rear. Moving between ports costs firing time and leaves the flanks less guarded. An incoming hit supplies a bearing only. Aimed fire still requires a sighting.

Select the wall or roof itself for AT4 or suppressive fire. The order keeps the clicked height. Direct attacks on a garrison use its elevation. An intervening wall can still intercept the shot. Brick courses break in steps around the impact, and the opening used by sight and shot traces follows those steps.

The [comparison sheet](../../ReferenceArchive/Riverfront/Afghan-house/revision-03/stages.jpg) shows revision 02 above revision 03. The first two columns compare the same hits. The third shows initial watch and the response to contact. The last shows the settled rubble. The structural test wipes the upper and roof squads before collapse to exercise frozen body placement.

## Construction and collapse

A stone footing, recessed timber frames, blue shutters, a woven shade and a hanging kilim break up the brick elevations. A stair head, tank, pipework, aerial and cable mark the roofline. The parapet sections break independently of the nine deck panels. A timber ledge supports the defenders along the perimeter.

The shell has three bays per side per floor, including one closed ground-floor door. Gunfire and explosions weaken the struck side. Breaches open lines of sight and fire. Use G within throwing range of a window. Aim on the near half for the ground floor or more than 1.5 m beyond the center for the upper floor. The thrower picks a window on the near wall.

Collapse releases the footprint, damages and suppresses survivors, and leaves a bed of fines under fractured masonry and broken beams. Dust blooms at impact and drifts for up to 13 seconds after collapse. The dust and rubble are visual effects. Neither provides gameplay concealment or cover.

## Checks

Run `Tools/test_visibility_qa.ps1 -Cases House,HouseCombat`. House checks occupancy, firing lanes, parapet obstruction, cover, grenade delivery, damage and collapse. HouseCombat runs a live 75 m engagement followed by two targeted 40 mm shots at the upper storey and roof. The [revision 02 review sheet](../../ReferenceArchive/Riverfront/Afghan-house/revision-02/stages.jpg) uses VisibilityQA with `-VisibilityCase=House -VisibilityMetres=24 -HouseReview -fixedseed -benchmark -fps=30 -seconds=33 -ResX=1280 -ResY=720 "-ExecCmds=r.Shadow.Virtual.Cache 0"`. The review camera clears decorative trees in the test lane and hides the HUD. The shadow cache override prevents stale terrain shadows during the scripted camera cuts and applies only to this capture. For the [silent review clip](../../ReferenceArchive/Riverfront/Afghan-house/revision-02/House.mp4), use `-HouseMovie` with `-fps=24 -seconds=32` to save a PNG sequence under `Saved/HouseMovie`.
