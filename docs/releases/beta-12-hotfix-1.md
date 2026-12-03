## MWR VR — Beta 12 Hotfix 1

Unofficial VR mod for the *Call of Duty: Modern Warfare Remastered* campaign, based on [Overlord](https://github.com/Aeka0/Overlord) by Aeka0.

> **Test build.** Expect crashes and rough edges.

This is a hotfix on top of [Beta 12](https://github.com/lesan0622/MWR-VR/releases/tag/v0.1-beta12); it contains only the fix below.

### Fixes since Beta 12

- **Aiming no longer blurs the view.** The native depth-of-field focus blur was still active in VR and blurred the whole stereo image while aiming down sights. Depth of field is now off by default and gated on a dedicated **Depth of field** toggle (Launcher › Comfort › `vr_depthOfField`, off by default); turn it on if you want the native focus blur back.
- Launcher and executable now display **Beta 12 Hotfix 1** (file version **0.1.0.13**).

### Downloads

| File | Use |
| --- | --- |
| `MWR-VR-Beta-12-Hotfix-1-Setup.exe` | One-click installer (recommended) |
| `MWR-VR-Beta-12-Hotfix-1.zip` | Manual install: extract next to `h1_sp64_ship.exe` |
| `MWR-VR-Beta-12-Hotfix-1-source.zip` | Full source snapshot with dependencies (GPLv3) |

### Validation and known issues

- The depth-of-field fix was verified in a simulated-headset run (`bog_a`): with the default setting the native DOF enables (`r_dof_enable`, `r_dof_physical_enable`) read `0`, and enabling `vr_depthOfField` restores them to `1`.
- **Real-headset check remains:** that aiming down sights no longer blurs the image on an actual headset.
- All Beta 12 known issues and pending real-headset checks still apply; see the [Beta 12 notes](https://github.com/lesan0622/MWR-VR/releases/tag/v0.1-beta12).

### Reporting problems

Email **lesan00622@gmail.com**, attaching the ZIP made by **Ctrl+Shift+F8** in-game while the problem is occurring.

---

## MWR VR — Beta 12 Hotfix 1 (한국어)

> **시험판입니다.** 충돌이나 미완성 기능이 있을 수 있습니다.

이 릴리스는 [Beta 12](https://github.com/lesan0622/MWR-VR/releases/tag/v0.1-beta12) 위에 적용되는 핫픽스이며, 아래 수정만 포함합니다.

### Beta 12 이후 수정 사항

- **조준 시 화면이 더 이상 흐려지지 않습니다.** VR에서 네이티브 피사계 심도(DOF) 포커스 블러가 계속 켜져 있어 정조준할 때 스테레오 화면 전체가 흐려졌습니다. 이제 피사계 심도는 기본적으로 꺼지며, 전용 **피사계 심도** 토글(런처 › 편의 › `vr_depthOfField`, 기본 꺼짐)로 제어합니다. 네이티브 포커스 블러를 원하면 이 옵션을 켜세요.
- 런처와 실행 파일 표기를 **Beta 12 Hotfix 1**, 파일 버전을 **0.1.0.13**으로 변경했습니다.

### 다운로드

| 파일 | 용도 |
| --- | --- |
| `MWR-VR-Beta-12-Hotfix-1-Setup.exe` | 원클릭 설치 (권장) |
| `MWR-VR-Beta-12-Hotfix-1.zip` | 수동 설치: `h1_sp64_ship.exe`가 있는 폴더에 풀기 |
| `MWR-VR-Beta-12-Hotfix-1-source.zip` | 외부 라이브러리를 포함한 전체 소스 스냅샷 (GPLv3) |

### 검증과 알려진 문제

- 피사계 심도 수정은 모의 헤드셋 실행(`bog_a`)으로 확인했습니다. 기본 설정에서 네이티브 DOF 활성화 dvar(`r_dof_enable`, `r_dof_physical_enable`)가 `0`으로 읽히고, `vr_depthOfField`를 켜면 다시 `1`로 복원됩니다.
- **실제 헤드셋 확인 필요:** 실제 헤드셋에서 정조준 시 화면이 더 이상 흐려지지 않는지 확인이 필요합니다.
- Beta 12의 알려진 문제와 실제 헤드셋 확인 대기 항목은 모두 그대로 적용됩니다. [Beta 12 노트](https://github.com/lesan0622/MWR-VR/releases/tag/v0.1-beta12)를 참고하세요.

### 문제 보고

**lesan00622@gmail.com**으로 보내 주세요. 문제가 발생한 상태에서 **Ctrl+Shift+F8**을 눌러 생성된 진단 ZIP을 첨부해 주세요.
