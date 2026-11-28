# Taliban infantry character studies

The second review shows three full characters on the same skinned body and motion foundation used for the US infantry preview. The supplied photos show variation in headwear, outer layers, and canvas equipment. The slate tunic uses the dark wrapped turban and beard from photos 3, 4, and 6. The woodland jacket, wool pakol, and captured carbine silhouette draw on photos 1 and 7. The desert outfit uses the earth tones and covered face from photo 2 and the scarf drape from photo 5. The model faces are fictional composites based on existing character heads. The photographs are visual references only. [Reference gallery](../../ReferenceArchive/Riverfront/Taliban-infantry/visual-references.md)

The [review script](../../Tools/review_riverfront_taliban_infantry.py) uses the existing local Riverfront studio under Intermediate/RiverfrontRiflemanStudio. The textured human assets are adapted from Microsoft Rocketbox under the [MIT license](../../Content/ThirdPartyNotices/Microsoft-Rocketbox.txt). The preview uses the same Mixamo idle and walk clips as the US study. The custom fabric uses procedural meshes and shading. The tunic hem and hanging fabric follow the rig through skin weights.

The review consists of a full-body lineup, face close-ups, and a rotation and walking segment for each outfit. These are standalone 3D previews for visual approval. The clothing is simplified for game scale, and the movie checks the shared walk cycle. The original head and torso GLBs remain in the archive for comparison.

## Beard and scarf revision

The woodland head now has one beard that joins the upper lip and jaw at the corners of the mouth. A small change to the jaw mesh adds beard volume along the cheeks and chin. Photo 1 provides the reference for a connected beard under the pakol.

The desert scarf uses a continuous sheet across the lower face, with uneven folds and turned edges. The free end tucks into the side wrap and hangs across the vest. Photo 2 informs the face coverage, and photo 5 informs the drape and subdued woven pattern. The cloth follows the head and upper torso through skin weights. The close-ups and walking preview show the two changes on the shared rig. [Revised review](../../ReferenceArchive/Riverfront/Taliban-infantry/visual-references.md#beard-and-scarf-revision)

## Turban and scarf portrait revision

The turban character now uses an uninterrupted beard from upper lip to jaw, preserving the longer chin profile in photo 6. For the scarf character, photos 2 and 5 inform face coverage and portrait direction. The revision uses a distinct textured head with dark eyes and brows and adjusts the skin tones on the face and hands together. The head wrap was widened slightly for the new hairline. These are fictional game portraits adapted from the existing head library. The same turntable and walking review is available for comparison. [Current character review](../../ReferenceArchive/Riverfront/Taliban-infantry/visual-references.md#turban-and-scarf-portrait-revision)

## Render locally

From the repository root, run the review script with the studio's Python environment and pass the `--movie` flag to render the MP4 as well as the stills.

```powershell
& Intermediate/HumveeArtPython/Scripts/python.exe Tools/review_riverfront_taliban_infantry.py --movie
```
