# Hero redesign: three directions (user rejected the chrome visor AND the current VISOR logo)

The user's words: "i dont like the main visual element, give me 3 new variants that i can choose from, also re-design the visor logo".
Earlier words: modern, high-end, BOLD, contrast, everything fits together, typography more unique, inspired by refs/. They hate looks that
"have AI written all over them". So: no liquid chrome blobs, no glossy 3D, no reuse of the current wordmark or its letterforms, nothing resembling any band's helmet.
What stays: black ground, silver line/type, heat ramp only where there is sound, the lower deck (y >= 430 on the 1200x760 canvas) and the preset block at top right
(x 888..1172, y 20..190). The hero is everything else above y ~470; it may bleed off the left, right and top edges and may tuck behind the deck.
The hero must be the live meter of the voice (32 bands low to high, level, voiced) and must be drawable live at 30 fps on the CPU
(vectors, dots, or a small pixel buffer; under ~4 ms on this machine).

Each direction = one picture idea + its own logo, designed together. The logo is part of the composition, not a label stuck on top.
Every one must read V-I-S-O-R at first glance.

## 1. MOUTH  (output: shots/variant_1_mouth.png)
A gigantic pair of lips, bleeding off the frame, made ONLY of halftone dots (dot-matrix letters in 1_metro_sheet, lens halftone and closed lips in pin.jpg).
A real lit 3D lip form (height field + light direction: cupid's bow, soft lower-lip highlight, fine creases) sampled on a rotated dot grid; dot size = brightness, crisp round dots, large enough to be graphic
(pitch about 7 to 9 px at 1x) so it reads as a printed poster close up and as a sensual, slightly eerie mouth from afar. It is speaking: opening and width follow the vowel (first/second formant region of the bands). Inside the mouth
and along the lips' inner edge dots burn in heat colours by band, left = low, right = high; the rest is silver on black. Silent = closed, silver only.
Logo: razor-sharp flowing lettering, one continuous gesture, thick-thin contrast and long tapered blades (attitude of the "array" logotype in 2_hacked and the script over the type in 3_instinct),
large, laid ACROSS the lips with a clean black offset outline so both stay readable.

## 2. PLANET  (output: shots/variant_2_planet.png)
A colossal wire globe (globes in 1_metro_sheet), so big it is cropped by the frame: only its upper part rises behind the deck like a planet horizon, tilted about 18 degrees. Pure precise line art, hidden lines removed,
one line weight with depth falloff. 32 latitude rings = the 32 bands: each ring swells outwards into peaks where that band is loud, and burns in heat colours there, silver elsewhere. Meridians bend with it, so a loud vowel turns the planet into a mountain range of
light. Silent = a perfect silver wire sphere. Maybe one thin orbit ring with the sung note riding on it as a small star (4_badges).
Logo: wide, mirror-symmetrical ribbon lettering (attitude of the symmetrical logotype in 1_metro_sheet; do not copy it): V and R answer each other left and right, the S in the axis, one ribbon width, sharp 45-degree joints, small inline gaps where ribbons
cross. Emblem-like, could be a badge on hardware.

## 3. POSTER  (output: shots/variant_3_poster.png)
The logo IS the picture (3_instinct and the giant "06" and hazard bars in 2_hacked). VISOR in colossal ultra-condensed letters filling the hero edge to edge and about 400 px tall, solid silver, tight as a wall. The wall is cut into 32 slanted slats
(about 20 degrees): each slat is a band. Loud bands slide their slat up or down and open a gap where the heat field (Source/UI/HeatField.h, flat and hard-edged, more like ink than glow) shows through; letters stay readable
because slats move at most ~14 px and always as whole clean cuts. Silent = an unbroken solid wall of type. The preset block sits in a clean notch cut out of the last letter's upper right, planned as part of the lettering.
Letters custom-drawn, not a font: e.g. V as a wedge, O as a slot, S with flat straight spine, extremely heavy, hairline gaps.

## For all
Make a complete 2400x1520 PNG: your hero + the real deck and preset block copied from the newest shots/ui_follow.png (deck part: y >= ~430; its dials and Talk lens are drawn over chrome there, so rebuild that area cleanly from the interface code
or have the plugin render it over plain ground: `shot` tool in /home/claude/build-visor; or mask around the elements). No leftover chrome anywhere. Use a believable loud vowel spectrum. Also render the silent state as shots/variant_N_silent.png.
Loop: render, look at full size and at 600 px wide, compare with refs, be brutally honest, redo. At least six rounds. It must look art-directed by a human with taste, not generated: strong silhouette, big crop, negative space, perfect edges.
Write code in /home/claude/variants/N/ (C++ g++ -O3 or python/cv2/PIL/headless Chrome canvas are all fine). Do not touch other folders except your shots. No git. Only two CPU cores are shared by everybody: draft at half size.
Final message: file paths, one line on how it is drawn live, and what is weak.
