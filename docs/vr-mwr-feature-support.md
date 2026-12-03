# MWR launcher feature bindings

The November 19 feature audit found working launcher persistence with missing
runtime providers. The MWR component gate now admits stabilization, waist quick
reload, launcher cheats, recording frames, enemy combat and EXO punch.

- Head, hand and desktop stabilization use their existing filters and saved
  strengths. The MWR desktop mirror runs at the swapchain Present boundary using
  the completed right eye, an optical crop and a state-restoring command list.
  It does not enable the H2 GUI hook or add a scene render.
- Waist quick reload recognizes the MWR Beretta, USP, Colt .45 and Desert Eagle
  feed descriptors. Eject the magazine, hold the pistol at a waist holster for
  one second, and rack/release the slide when required. Reloading preserves the
  existing chamber and action; a closed, chambered Beretta can retain 15+1.
- Launcher health and notarget options use native entity flags. Reserve mode
  scans the H1 inventory at playerState +0x2cc. Infinite ammo uses the H1 dvar
  setter at 0x14041BE20; the previous missing binding could call address zero
  when infinite ammo was enabled or disabled.
- Incoming enemy melee scaling filters native G_Damage at 0x140296C30. The H1
  sentient/actor layout is validated before installing the filter. Bullet,
  world and friendly damage keep native policy.
- Dog pounce suppression uses the native dog decision's early return, validating
  its 126-byte function and H1 canonical field IDs 0x5b8b and 0x2cd9.
- EXO punch resolves native H1 death functions and invokes the native immediate
  ragdoll helper for a matching lethal VR melee claim. It preserves temporary
  direction/location fields and gives the official Ragdoll Impact option
  precedence. The H2 virtual-script compiler and Lua host remain excluded.
- The depth-of-field setting now controls the VR override. Enabling it restores
  native DOF; disabling it forces both native DOF switches off.

Native script function discovery observes H1's existing loader. The shared
script redirect bridge preserves volatile integer and SIMD registers and skips
C++ dispatch outside the registered source range. Script redirects are cleared
before native scripts are freed. `vr_script_function <file> <function>` dumps a
loaded function to `minidumps/mwr-script-function.bin` for diagnosis.

## Validation

Release builds and the focused 76-case feature policy test pass. War Pig mocks
confirmed native and DXVK rendering, recording frames/captions, stabilization
configuration, native god/notarget flags, reserve replenishment, infinite-ammo
on/off transitions, and Beretta waist reload with chamber/action preservation.
Native DOF switches were observed changing from 1/1 to 0/0 with the option.

The broader melee suite reports two failures in existing tactical-equipment
fixtures; the new MWR feed/dog checks pass. Real headset stabilization feel, an
actual dog attack, incoming enemy melee damage and a lethal EXO ragdoll still
need gameplay acceptance. Function binding alone is not proof of those events.
