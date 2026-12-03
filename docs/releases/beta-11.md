## MWR VR — Beta 11

Unofficial VR mod for the *Call of Duty: Modern Warfare Remastered* campaign, based on [Overlord](https://github.com/Aeka0/Overlord) by Aeka0.

> **Test build.** Expect crashes and rough edges.

### Changes since Beta 10

**Performance and rendering**

- **AA stability:** saved SMAA T2x / Filmic settings survive hardware optimization in D3D11 and DXVK. AA changes recover missing resources, and projection samples stay aligned with each eye's temporal history.
- **Loading fixes:** shader preloading is disabled to avoid a reproduced D3D11 loading/device-removal fault. Fixed the hardware-survey memory overflow after accepting optimization in DXVK.
- **OpenXR timeout recovery:** an image-wait timeout defers the frame and retries while preserving image ownership, instead of immediately restarting the session.
- **Menu and FOV compatibility:** removed arbitrary menu-size and optical-range restrictions while retaining actual device limits. Unported H2-specific host components are excluded from the MWR build.

**Weapons**

- **Automatic reload (optional):** Weapon interaction › Automatic reload uses the game's reload action and gun-part animation. Off by default; rocket loading stays physical. Hands remain controller-driven.
- **Hand and weapon size:** Launcher › Calibration › First-person size scales hands, weapons and reload items together from **20–100%**. Default 100%; **restart required**.
- **Tracer styles:** choose Native, Blaze, Cerulean, Royal, Anime, 1776 or Rainbow.
- **Disappearing reload parts:** corrected pose/input-gap handling that could hide a receiver or return a held magazine. Expanded the scene buffer **256 → 512 KiB** with matching address calculations to address recorded magazine, chamber-round and M4 receiver allocation failures in busy War Pig exteriors.
- **M203 and W1200:** Trigger can pinch the M203 tube independently of the support grip; loaded rounds follow the tube and unsupported cases drop once. W1200 cases eject on manual pump extraction.
- **Original Overlord AK magazine attachment (optional):** selects the upstream insertion path instead of the MWR hook-and-rock gesture. Off by default; **restart required**.
- **Pickup, release and C4 fixes:** fixed the training-table G36C becoming ungrabbable, retry blocked gun releases until regripped, and keep the left-hand C4 detonator usable after selecting a rifle.

**Movement and mounted guns**

- **Room-scale walking:** physical horizontal movement can move the player body through the game's movement/collision system. Stick input takes priority; obstacles can prevent body follow.
- **Helicopter cameras:** improved vehicle-following cameras in Shock and Awe and Charlie Don't Surf, including carrier heading.
- **Mk19 / minigun controls:** corrected horizontal Mk19 aim, centres the entering head at the gun seat, and places neutral handles relative to that head position. Subsequent head movement stays independent of gun aim.
- **Mounted hands:** restored Heat minigun grip hands and removed the extra independent VR hand pair from Shock and Awe's Mk19. Heat's camera no longer follows the gun's aim-driven player-origin movement.
- **Cargoship prompts:** selected crouch, stand, grenade and mantle hints use VR instructions.

**Launcher and setup**

- Separate left/right controller angles, plus a small readiness vibration when a hand enters a usable back holster slot.
- Hold/toggle weapon grip option; reload-item controls remain physical.
- Clearer T-pose height/arm measurement: hold both triggers for two seconds; releasing or leaving the pose resets progress.
- VR settings and progress now use `overlord-mwr/profile/players2`, seeded from the original profile on first use. Existing VR progress takes priority.
- Launcher and executable now display **Beta 11** (file version **0.1.0.11**).

### Downloads

| File | Use |
| --- | --- |
| `MWR-VR-Beta-11-Setup.exe` | One-click installer (recommended) |
| `MWR-VR-Beta-11.zip` | Manual install: extract next to `h1_sp64_ship.exe` |
| `MWR-VR-Beta-11-source.zip` | Full source snapshot with dependencies (GPLv3) |

### Validation and known issues

- Checked with a simulated headset, focused CPU/GPU tests and D3D11/DXVK campaign runs. The scene-buffer fix completed **50,147 replacement model builds with zero failures** above the old limit. The packaged Beta 11 executable also passed a fresh checkpoint load and chamber-only firing check.
- **Real-headset checks remain:** busy-exterior visibility, long-session stability, room-scale collision feel, mounted-camera comfort, hand/weapon fit, haptics and T-pose measurements.
- DXVK has not been validated across real Meta/SteamVR/Virtual Desktop runtimes or AMD hardware. OpenVR does not support DXVK.
- Temporal AA can still shimmer on fine detail. The reported 5–10 minute loading delay was not reproduced.
- Earlier pending checks remain, including Steam Family Sharing startup and Javelin sight/lock/fire.

### Reporting problems

Email **lesan00622@gmail.com**, attaching the ZIP made by **Ctrl+Shift+F8** in-game while the problem is occurring.

---

## MWR VR — Beta 11 (한국어)

> **시험판입니다.** 충돌이나 미완성 기능이 있을 수 있습니다.

### Beta 10 이후 변경 사항

**성능과 렌더링**

- **AA 안정화:** D3D11·DXVK에서 하드웨어 최적화 후에도 저장된 T2x / Filmic 설정을 유지합니다. AA 변경 시 필요한 자원을 복구하고, 양쪽 눈의 샘플과 히스토리 타이밍을 맞춥니다.
- **로딩 오류 수정:** 재현된 D3D11 로딩·장치 제거 오류를 피하도록 셰이더 사전 로딩을 껐습니다. DXVK에서 최적화를 수락한 뒤 발생하던 하드웨어 조사 메모리 부족도 수정했습니다.
- **OpenXR 시간 초과 복구:** 이미지 대기가 늦어지면 소유권을 유지하고 다음 프레임에서 재시도합니다. 시간 초과만으로 세션을 즉시 재시작하지 않습니다.
- **메뉴·시야 호환성:** 메뉴 크기와 시야 범위의 임의 제한을 정리하고 실제 장치 한도를 적용합니다. 미이식 H2 전용 구성 요소를 MWR 빌드에서 제외했습니다.

**총기**

- **자동 재장전 (선택):** 무기 상호작용 설정에서 게임의 재장전 동작과 총기 부품 애니메이션을 사용할 수 있습니다. 기본 꺼짐이며, 로켓은 계속 수동 장전합니다. 손은 컨트롤러를 따라갑니다.
- **손·무기 크기:** 런처 › 보정 › 1인칭 크기에서 손·무기·재장전 부품을 함께 **20~100%**로 조절합니다. 기본 100%, **변경 후 재시작이 필요**합니다.
- **예광탄 스타일:** Native, Blaze, Cerulean, Royal, Anime, 1776, Rainbow 중 선택할 수 있습니다.
- **재장전 부품 사라짐 수정:** 포즈·입력 지연 중 총몸이 사라지거나 쥔 탄창이 반환되는 경로를 수정했습니다. 워 피그 도심에서 기록된 탄창·약실 탄·M4 총몸 생성 실패에 대응해 장면 버퍼를 **256 → 512KB**로 확장하고 주소 계산도 함께 수정했습니다.
- **M203·W1200:** 보조 손잡이와 별개로 Trigger로 M203 튜브를 집을 수 있습니다. 탄은 튜브를 따라 움직이고 지지를 잃은 탄피가 한 번만 떨어집니다. W1200은 수동 펌프 추출 시 탄피를 배출합니다.
- **원본 Overlord AK 탄창 결합 (선택):** MWR의 걸고 젖히는 동작 대신 원본 삽입 경로를 사용합니다. 기본 꺼짐, **변경 후 재시작이 필요**합니다.
- **줍기·놓기·C4 수정:** 훈련장 G36C를 잡지 못하는 문제를 수정했습니다. 장애물 때문에 놓지 못한 총기는 다시 잡을 때까지 놓기를 재시도하며, 소총 선택 후에도 왼손 C4 기폭기를 사용할 수 있습니다.

**이동과 기관총**

- **룸스케일 이동:** 실제 수평 이동에 맞춰 게임의 이동·충돌 처리를 통해 몸이 따라옵니다. 스틱 입력이 우선하며, 장애물이 몸의 이동을 막을 수 있습니다.
- **헬기 카메라:** Shock and Awe와 Charlie Don't Surf에서 카메라가 차량의 이동과 방향을 따라가는 처리를 개선했습니다.
- **Mk19·미니건 조작:** Mk19 좌우 조준 방향을 수정하고, 탑승 시 머리를 총좌 위치에 맞추며 그 위치를 기준으로 중립 손잡이를 배치합니다. 이후 머리 움직임은 조준과 독립적입니다.
- **기관총 손 표시:** Heat 미니건의 손을 복원하고 Shock and Awe Mk19의 추가 VR 손 겹침을 제거했습니다. Heat의 카메라가 조준에 따른 플레이어 위치 변화에 끌려가는 문제도 수정했습니다.
- **Cargoship 안내:** 일부 앉기·서기·수류탄·넘기 안내를 VR 조작으로 바꿨습니다.

**런처와 설정**

- 왼손·오른손 컨트롤러 각도를 따로 조절하고, 사용할 수 있는 등 홀스터 슬롯에 손을 넣으면 짧은 준비 진동을 줍니다.
- 총기를 Grip 유지 또는 토글 방식으로 잡을 수 있습니다. 재장전 물품은 계속 물리 조작합니다.
- T 포즈 키·팔 길이 측정을 개선했습니다. 양쪽 Trigger를 2초 유지하며, 놓거나 자세를 벗어나면 진행이 초기화됩니다.
- VR 설정과 진행 상황을 `overlord-mwr/profile/players2`에 따로 저장합니다. 최초 사용 시 원래 프로필에서 복사하고, 기존 VR 진행 상황을 우선합니다.
- 런처와 실행 파일 표기를 **Beta 11**, 파일 버전을 **0.1.0.11**로 변경했습니다.

### 다운로드

| 파일 | 용도 |
| --- | --- |
| `MWR-VR-Beta-11-Setup.exe` | 원클릭 설치 (권장) |
| `MWR-VR-Beta-11.zip` | 수동 설치: `h1_sp64_ship.exe`가 있는 폴더에 풀기 |
| `MWR-VR-Beta-11-source.zip` | 외부 라이브러리를 포함한 전체 소스 스냅샷 (GPLv3) |

### 검증과 알려진 문제

- 모의 헤드셋, CPU·GPU 테스트와 D3D11·DXVK 캠페인 실행으로 확인했습니다. 버퍼 수정은 기존 한도를 넘긴 상태에서 모델 생성 **50,147회 중 실패 0회**였습니다. 배포된 Beta 11 실행 파일도 새 실행에서 체크포인트 불러오기와 약실 1발 발사 점검을 통과했습니다.
- **실제 헤드셋 확인 필요:** 도심의 대체 모델 표시, 장시간 안정성, 룸스케일 충돌감, 기관총 탑승감, 손·무기 맞춤, 진동과 T 포즈 측정 결과.
- 실제 Meta/SteamVR/Virtual Desktop 런타임과 AMD 하드웨어 전반의 DXVK 호환성은 확인하지 못했습니다. OpenVR은 DXVK를 지원하지 않습니다.
- 미세한 무늬의 시간축 AA 반짝임은 남을 수 있습니다. 제보된 5~10분 로딩 지연은 재현하지 못했습니다.
- Steam 가족 공유 실행, 재블린 조준·락온·발사 등 이전 확인 대기 항목도 남아 있습니다.

### 문제 보고

**lesan00622@gmail.com**으로 보내 주세요. 문제가 발생한 상태에서 **Ctrl+Shift+F8**을 눌러 생성된 진단 ZIP을 첨부해 주세요.
