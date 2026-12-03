## MWR VR — Beta 12

Unofficial VR mod for the *Call of Duty: Modern Warfare Remastered* campaign, based on [Overlord](https://github.com/Aeka0/Overlord) by Aeka0.

> **Test build.** Expect crashes and rough edges.

### Changes since Beta 11

**Performance and rendering**

- **DXVK on OpenVR:** DXVK now works on the **OpenVR** backend in addition to OpenXR, submitting Vulkan eye and overlay textures directly to SteamVR.
- **Wide-FOV right-edge terrain culling:** ported and enabled shared stereo terrain tessellation (`vr::engine_stereo_tessellation`) on MWR so outer-edge world geometry is no longer cut off in Quest 3 and wide-FOV headsets.
- **OpenXR implicit layer resilience:** validates implicit OpenXR layer DLLs before loading to disable broken/non-x64 layers, and retries `xrCreateInstance` once without implicit layers on failure.
- **Wrapped swap-chain / 2D fallback fix:** hooks the game DXGI factory's `CreateSwapChain` so driver presentation layers (such as NVIDIA Smooth Motion / `NvPresent64.dll`) no longer leave the game stuck in 2D.
- **OpenVR / Pimax controller pose fallback:** falls back to the SDK controller pose when standard OpenXR render-model grip components are missing (so hands still appear on headsets like Pimax Dream Air), and logs a warning for canted displays.
- **Desktop mirror, stabilization, recording frame and DOF:** enabled the native desktop mirror copy, view stabilization, recording frame/caption, and depth-of-field controls on MWR.

**Weapons**

- **Auto holster (optional):** Weapon interaction › **Auto holster** (`vr_autoHolster`, off by default) returns released weapons to their holster automatically instead of dropping them; picking up a new weapon with no free slot drops the replaced holstered gun at your feet.
- **Holster afterimage fix:** fixed lingering receiver, bolt, magazine and chamber-round ghosts (confirmed on MP5) when stowing weapons into the back or waist holster or mounting turrets.
- **One-handed ADS and sprint while ADS:** ADS now activates with one-handed grips (left or right hand) as well as two-handed holds, and **Sprint while ADS** (`vr_adsSprint`) is ported to MWR.
- **Barrett (`One Shot, One Kill`):** keeps the player inside the hotel window while routing only the scope camera to the far native sniper viewpoint (1:1 crosshair alignment with the shot), hides the duplicate static window Barrett, restores missing arms/hands gripping the Barrett, raises the scope zoom cap to **20×**, and auto-grips both hands on mount.
- **AK-47 / Dragunov reload and quick reload:** widened the AK-47 and Dragunov magazine hook range (`3.5 → 6 cm`, `15° → 25°`) for easier rock-in insertion, and enabled waist quick reload for MWR pistols.
- **Claymore and air support:** holding a claymore shows a yellow placement silhouette and plants on release at the ground or pointed spot (removing accidental floor auto-plant). Widened the air-support radio ear zone and recognized Heat's `airstrike_support` designator.

**Movement, cutscenes and mounted guns**

- **180° inverted movement fix:** canonicalizes upright headset orientation after tilting past 90° and recentering so movement stick directions no longer invert 180°.
- **Cutscene head lock and look checks:** clamped script-linked camera rigs (such as *The Coup* and *Crew Expendable* intros) now allow free head turning and report the composed VR look direction to script angle checks.
- **Mounted guns (Minigun / Mk19):** entry centres the player facing the gun's arc centre with absolute neutral handles, and Heat's minigun assists spin-up while holding Trigger so it reliably fires.
- **Vent rappel fix (`No Fighting in the War Room`):** bound the floor rope coil (`rope_coil_obj`) as a visual proxy for the floating rappel trigger so grabbing the coil starts the descent.
- **Enemy combat and EXO punch:** enabled MWR enemy melee/dog scaling and EXO punch providers.

**Launcher and setup**

- **World size:** added Launcher › Calibration › **World size** (**50–200%**).
- **Steam version required:** requires an unmodified Steam installation with a logged-in Steam account owning MWR (offline mode and Family Sharing supported).
- **Launcher cheats and debug options:** enabled MWR cheats (god mode, reserve/infinite ammo, fixing a crash when toggling infinite ammo) and reload/performance debug tools.
- Launcher and executable now display **Beta 12** (file version **0.1.0.12**).

### Downloads

| File | Use |
| --- | --- |
| `MWR-VR-Beta-12-Setup.exe` | One-click installer (recommended) |
| `MWR-VR-Beta-12.zip` | Manual install: extract next to `h1_sp64_ship.exe` |
| `MWR-VR-Beta-12-source.zip` | Full source snapshot with dependencies (GPLv3) |

### Validation and known issues

- Checked with a simulated headset (D3D11 and DXVK), SteamVR null-driver DXVK runs (5,019 frames, 0 submit failures), and focused C++ unit tests (heading/recenter, ADS, mounted guns, tessellation view replacement, remote scope origin, and 8192-unit placement compensation).
- **Real-headset checks remain:** Barrett hotel-window remote scope + restored arms, MP5 auto-holster release without afterimages, Quest 3 right-edge tessellation in live exteriors, DXVK on real OpenVR headsets/AMD GPUs, Pimax controller angles, and Heat airstrike firing (the radio selects the designator, but triggering the strike itself remains open).
- Wrapped swap-chain recovery (`NvPresent64.dll` / Smooth Motion) and Steam Family Sharing / cracked-copy rejection paths have not been reproduced on live reporter hardware.
- Temporal AA can still shimmer on fine detail, and earlier pending checks remain (such as Javelin sight/lock/fire and long-session DXVK stability).

### Reporting problems

Email **lesan00622@gmail.com**, attaching the ZIP made by **Ctrl+Shift+F8** in-game while the problem is occurring.

---

## MWR VR — Beta 12 (한국어)

> **시험판입니다.** 충돌이나 미완성 기능이 있을 수 있습니다.

### Beta 11 이후 변경 사항

**성능과 렌더링**

- **OpenVR DXVK 지원:** OpenXR뿐 아니라 **OpenVR** 백엔드에서도 DXVK를 사용할 수 있습니다(Vulkan 눈·오버레이 텍스처를 SteamVR에 직접 제출).
- **광시야각(Quest 3) 우측 지형 컬링 수정:** 공유 스테레오 지형 테셀레이션(`vr::engine_stereo_tessellation`)을 MWR에 이식·활성화해 Quest 3 등 넓은 시야각에서 화면 오른쪽 끝 지형이 잘려 보이던 문제를 수정했습니다.
- **OpenXR 암시적 레이어 오류 복구:** 손상되거나 x64가 아닌 암시적 OpenXR 레이어 DLL을 사전 검사해 비활성화하고, `xrCreateInstance` 실패 시 암시적 레이어를 끄고 1회 재시도합니다.
- **래핑된 스왑체인 / 2D 고정 완화:** 게임 DXGI 팩토리의 `CreateSwapChain`을 후킹해 NVIDIA Smooth Motion(`NvPresent64.dll`) 등 드라이버 프레젠테이션 레이어 환경에서 2D로 남는 문제를 대응했습니다.
- **OpenVR / Pimax 컨트롤러 포즈 폴백:** 표준 OpenXR 그립 컴포넌트가 없는 헤드셋(Pimax Dream Air 등)에서 손이 사라지지 않도록 SDK 포즈로 폴백하며, 기울어진 디스플레이(cant) 감지 시 경고를 기록합니다.
- **데스크톱 미러·흔들림 보정·녹화 프레임·DOF:** MWR에서 네이티브 데스크톱 미러, 시야 안정화, 녹화 테두리·자막, 피사계 심도(DOF) 옵션을 활성화했습니다.

**총기**

- **자동 홀스터 (선택):** 무기 상호작용 › **자동 홀스터**(`vr_autoHolster`, 기본 꺼짐)를 켜면 홀스터 밖에서 놓은 무기가 떨어지지 않고 자동으로 홀스터에 들어가며, 빈 홀스터 없이 새 무기를 주우면 기존 홀스터 무기가 발밑에 떨어집니다.
- **홀스터 잔상 수정:** 무기를 등·허리 홀스터에 넣거나 터렛에 탑승할 때 리시버·볼트·탄창·약실 탄 잔상이 공중에 남던 문제(MP5 확인)를 수정했습니다.
- **한손 정조준 및 정조준 중 질주:** 양손뿐 아니라 한손(왼손/오른손)으로도 정조준(ADS)이 인식되며, **정조준 중 질주**(`vr_adsSprint`)를 MWR에 이식했습니다.
- **바렛 (`원 샷, 원 킬`):** 플레이어 위치는 호텔 건물 창문에 유지한 채 스코프 렌즈 시점만 원거리 원본 저격 위치로 보내 조준선과 탄착점을 1:1로 맞췄습니다. 창문 난간의 중복 바렛을 숨기고, 바렛 구간에서 사라지던 팔·손을 복구했으며, 스코프 배율 상한을 **20배**까지 확장하고 탑승 직후 양손 자동 그립을 적용했습니다.
- **AK-47·드라구노프 장전 및 빠른 재장전:** AK-47과 드라구노프 탄창 걸림 허용 범위(`3.5 → 6 cm`, `15° → 25°`)를 넓혔고, MWR 권총 허리 빠른 재장전을 활성화했습니다.
- **클레이모어·항공 지원:** 클레이모어를 잡으면 노란색 설치 실루엣이 표시되며, 놓을 때 바닥이나 가리킨 지점에 설치됩니다(바닥 자동 설치 제거). 항공 지원 무전기 귀 판정 범위를 넓히고 *Heat*의 `airstrike_support`를 인식하도록 추가했습니다.

**이동, 컷신과 기관총**

- **이동 조이스틱 180도 반전 수정:** 헤드셋을 90° 이상 젖혔다 복귀하거나 리센터한 뒤 이동 스틱 방향이 시점과 반대로 180° 뒤집히던 문제를 수정했습니다.
- **컷신 머리 고정 및 시선 판정 수정:** 시야각이 제한된 스크립트 컷신(*쿠데타*, *승무원 사살* 도입부 등)에서 자유롭게 고개를 돌릴 수 있게 하고, `getplayerangles` 시선 판정에 조합된 VR 시선 방향을 전달합니다.
- **기관총 (미니건·Mk19):** 탑승 시 총좌 중앙·조준 범위 정면으로 정렬되며 절대 중립 손잡이를 사용합니다. *Heat* 미니건은 Trigger를 누르는 동안 스핀업(`BUTTON_ADS`)을 보조해 정상 발사되도록 했습니다.
- **환기구 레펠 수정 (`전쟁 상황실에서의 싸움은 금지`):** 바닥 로프 코일(`rope_coil_obj`)을 공중에 떠 있는 레펠 트리거의 시각 프록시로 연결해 로프를 잡으면 하강하도록 수정했습니다.
- **적 근접 전투 및 EXO 펀치:** MWR 적 근접·군견 스케일링과 EXO 펀치 기능을 활성화했습니다.

**런처와 설정**

- **월드 크기:** 런처 › 보정 › **월드 크기**(**50~200%**) 설정을 추가했습니다.
- **Steam 정품 필수:** 변조되지 않은 Steam 정품 설치와 MWR을 보유한 Steam 계정 로그인이 필요합니다(오프라인 모드 및 가족 공유 지원).
- **런처 치트 및 디버그 옵션:** MWR 치트(무적, 예비/무한 탄약 및 무한 탄약 전환 시 충돌 수정)와 재장전·성능 디버그 도구를 활성화했습니다.
- 런처와 실행 파일 표기를 **Beta 12**, 파일 버전을 **0.1.0.12**로 변경했습니다.

### 다운로드

| 파일 | 용도 |
| --- | --- |
| `MWR-VR-Beta-12-Setup.exe` | 원클릭 설치 (권장) |
| `MWR-VR-Beta-12.zip` | 수동 설치: `h1_sp64_ship.exe`가 있는 폴더에 풀기 |
| `MWR-VR-Beta-12-source.zip` | 외부 라이브러리를 포함한 전체 소스 스냅샷 (GPLv3) |

### 검증과 알려진 문제

- 모의 헤드셋(D3D11·DXVK), SteamVR null 드라이버 DXVK 실행(5,019프레임, 제출 실패 0회), 주요 C++ 단위 테스트(방향·리센터, 정조준, 거치 화기, 테셀레이션 시점 치환, 원격 스코프 시점, 8192유닛 스키닝 보정)로 확인했습니다.
- **실제 헤드셋 확인 필요:** 바렛 호텔 창문 원격 스코프 및 복구된 양팔, MP5 자동 홀스터 잔상 해소, Quest 3 실제 야외 우측 테셀레이션, 실제 OpenVR 헤드셋·AMD GPU에서의 DXVK, Pimax 컨트롤러 각도, *Heat* 공습 발사(무전기 선택까지 확인, 실제 공습 발사는 미해결).
- 드라이버 래핑 스왑체인(`NvPresent64.dll` / Smooth Motion) 복구와 Steam 가족 공유·변조 차단 경로는 실제 제보 환경에서 직접 검증하지 못했습니다.
- 미세한 무늬의 시간축 AA 반짝임은 남을 수 있으며, 재블린 조준·락온·발사 및 장시간 DXVK 안정성 등 이전 확인 대기 항목도 남아 있습니다.

### 문제 보고

**lesan00622@gmail.com**으로 보내 주세요. 문제가 발생한 상태에서 **Ctrl+Shift+F8**을 눌러 생성된 진단 ZIP을 첨부해 주세요.
