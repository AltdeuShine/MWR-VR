# World size

Launcher setting `vr_worldSize` (Calibration, 50-200%, default 100%, restart or
`vr_reinit` to apply). It divides the existing raw `vr_worldScale` (game units per
tracked metre, default 39.3700787) at VR (re)initialisation, the same reciprocal
convention as upstream Overlord and Baseplate (`docs/h1-world-scale.md`):
200% = 19.685 units/m (the world feels twice as large), 50% = 78.74 units/m.

Head translation, controller distances and stereo eye separation use the one
scale together. Maps, collision, weapon assets and native eye height are not
changed. Hidden from the in-game VR menu (launcher-only), like first-person size.

Mock check 2026-11-19 (Heat): `vr_worldSize 2; vr_reinit` -> world_scale 39.370 ->
19.685, half_eye_offset_units 1.240 -> 0.620, rendering and hands continue.
Headset comfort not checked.
