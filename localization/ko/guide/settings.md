# 설정 참고 자료

Settings 메뉴는 [메뉴 막대 패널](menu-bar-panel.md) 오른쪽 위의 톱니바퀴와, 편집기 왼쪽 위에 있는 Curve 메뉴의 Settings 하위 메뉴에 있습니다.

| 항목 | 기능 |
|---|---|
| Audio Settings... | 오디오 및 MIDI 기기를 선택합니다. [오디오 설정 및 기기](audio-settings.md)를 참조하십시오. |
| Plug-in Manager | 플러그인을 스캔하고 관리합니다. [Curve 시작하기](getting-started.md)를 참조하십시오. |
| Preferences... | 아래의 Preferences 창을 엽니다. |
| Restore Window Layout | 패널의 메뉴에 있습니다. 프리셋의 플러그인 창을 창 레이아웃대로 되돌립니다. [창 레이아웃](editor.md)을 참조하십시오. |
| Lock Plug-in Windows for This Preset | 패널의 메뉴에 있습니다. 프리셋의 플러그인 창을 제자리에 잠급니다. [플러그인 창](editor.md)을 참조하십시오. |
| Curve Help | 이 도움말을 엽니다. |
| Curve Forum | 브라우저에서 Curve Forum을 엽니다. 도움을 요청하고, 프리셋을 공유하고, 아이디어를 제안할 수 있습니다. |
| About Curve | 버전 및 라이선스 정보를 표시합니다. |
| Quit Curve | Curve를 종료하고 오디오 처리를 멈춥니다. |

## 환경설정 (Preferences)

Preferences 창에는 다섯 개의 탭이 있습니다. Curve를 사용하는 동안 열어 둘 수 있습니다.

### 일반 (General)

| 항목 | 기능 | 기본값 |
|---|---|---|
| Open at Login | 로그인할 때 Curve를 시작합니다. | |
| Prevent macOS from automatically sleeping | Curve의 오디오가 작동하는 동안 Mac이 유휴 상태로 잠자기에 들어가지 않게 합니다. | 끔 |
| Release audio interface when idle | 5초 동안 소리가 없으면 인터페이스를 놓아 주어, 프리셋에서 가상 오디오 입력을 사용하더라도 AirPods가 자동으로 전환될 수 있게 합니다. [오디오 설정](audio-settings.md)을 참조하십시오. | 끔 |
| Protect against sudden loud output | 오디오가 끊긴 직후 Curve의 출력을 끊기기 전과 비슷한 음량으로 유지하고, 하울링처럼 훨씬 큰 소리가 계속되면 잠시 음소거합니다. 모든 소리를 즉시 막을 수는 없으므로, 특히 헤드폰을 쓸 때는 적절한 음량을 유지하세요. | 켬 |
| Show plug-in windows on all Spaces | 플러그인 창을 해당 Space뿐 아니라 모든 Space에 표시합니다. | 끔 |
| Show Dock Icon | Never, While a Window Is Open 또는 Always. While a Window Is Open은 숨겨진 창을 포함하여 편집기와 플러그인 창에 적용됩니다. Dock 아이콘이 있으면 Curve가 Command-Tab 전환기에도 나타나며, 아이콘을 클릭하면 플러그인 창이 앞으로 나오고(숨겨져 있으면 표시됨) 편집기가 열려 있으면 편집기도 앞으로 나옵니다. 열린 창이 없으면 편집기를 엽니다. 아이콘을 오른쪽 클릭하면 메뉴 막대 패널 하단에 있는 편집기 및 플러그인 창 버튼을 사용할 수 있습니다. | While a Window Is Open |
| Multi-Core Processing | Automatic 또는 Off. 프리셋이 무거우면 Automatic은 서로 다른 분기에 있는 플러그인(예: 자체 이펙트가 있는 악기)을 다른 코어에서 동시에 처리합니다. 체인에서 차례로 이어진 플러그인은 계속 한 코어에서 번갈아 처리됩니다. Off는 모든 것을 한 코어에서 처리합니다. [각 노드가 차지하는 부하 확인](editor.md)을 참조하십시오. | Automatic |
| When a preset's plug-in windows are locked: Title bars show | Only the Name: 잠긴 각 창의 제목 막대에 버튼 없이 이름을 표시하며, 창은 배치한 그대로 유지됩니다. Nothing: 잠긴 플러그인 창에 플러그인만 표시합니다. [플러그인 창](editor.md)을 참조하십시오. | Only the Name |
| When a preset's plug-in windows are locked: Show a backdrop behind them | 잠긴 플러그인 창 뒤의 데스크탑을 가립니다. | 켬 |
| Unsaved changes to current preset: Save when Curve quits and restore on re-open | 불러온 프리셋에서 저장하지 않은 변경 사항을 플러그인 설정까지 포함하여 보관하고, 다음에 Curve를 열 때 복원합니다. 저장하지 않는 한 프리셋 파일은 바뀌지 않으며, 다른 프리셋을 불러오면 변경 사항은 버려집니다. Curve가 정상적으로 종료되지 않았거나, 다른 프리셋을 열도록 요청받았거나, 사용 중인 인터페이스에 다른 기본 프리셋이 있으면 복원하기 전에 묻습니다. | 켬 |
| Unsaved changes to current preset: Save backup every 5 minutes and restore on re-open after unexpected quit | Curve가 작동하는 동안에도 변경 사항을 저장하여 충돌 후에도 복원할 수 있게 합니다. 일부 플러그인은 설정이 저장되는 동안 오디오가 잠깐 멈출 수 있습니다. | 끔 |
| Auto-Check for App Updates | 새 버전을 자동으로 확인합니다. | 켬 |
| Check for Updates... | 지금 새 버전을 확인합니다. | |
| Record audio diagnostics for 24 hours | 클릭음, 끊김 또는 레이턴시의 원인을 찾는 데 도움이 되도록 오디오 작동 상태를 로그로 기록합니다. 24시간이 지나면 자동으로 꺼집니다. Show Log in Finder를 클릭하면 파일이 표시됩니다. [문제 해결](troubleshooting.md)을 참조하십시오. | 꺼짐 |

### 메뉴 막대 (Menu Bar)

| 항목 | 기능 | 기본값 |
|---|---|---|
| Use legacy menu | 메뉴 막대 아이콘을 클릭하면 패널 대신 Curve의 메뉴가 열립니다. | 끔 |
| Menu Bar Panel Shows | 패널에 표시할 섹션: Tools, Plug-ins, Output controls, Output volume, Output level meter, Tempo and transport. | Tools, Tempo and transport를 제외한 모두 |
| Panel Background | Frosted (same as macOS menus), 시스템 설정 > 화면 모드의 Liquid Glass 설정을 따르는 Liquid Glass, 또는 Solid. | Frosted |
| Panel Appearance | Follow System, Light 또는 Dark. | Follow System |

[메뉴 막대 패널](menu-bar-panel.md)을 참조하십시오.

### 파일 (Files)

| 항목 | 기능 | 기본값 |
|---|---|---|
| Recordings | Audio Recorder가 녹음을 저장하고, Looper가 루프를 저장할 때 처음 제안하는 위치입니다. | 데스크탑 |
| Scores | 악보를 열 때 Score Viewer가 처음 찾는 위치입니다. | 문서 |
| Backing Tracks | 트랙을 추가할 때 Player가 처음 찾는 위치입니다. | 음악 |
| Impulse Responses | IR을 열 때 IR Loader가 처음 찾는 위치이자, 아무것도 열려 있지 않을 때 넘겨 보는 IR이 있는 위치입니다. | 문서 |
| NAM Models | 모델을 열 때 NAM Loader가 처음 찾는 위치이자, 아무것도 열려 있지 않을 때 넘겨 보는 모델이 있는 위치입니다. | 문서 |

폴더를 고르려면 Choose...를 클릭합니다. 선택한 폴더가 더 이상 없으면 Curve는 기본 폴더를 사용합니다. [Curve Plug-ins](curve-plugins.md)를 참조하십시오.

### 키보드 (Keyboard)

| 항목 | 기능 | 기본값 |
|---|---|---|
| Volume Keys | 자체 음량 컨트롤이 없는 인터페이스에서 키보드의 음량 키로 Curve의 출력 음량, 또는 Interface Loopback (In)의 음량만 조절하게 합니다. [키보드 단축키](keyboard-shortcuts.md)를 참조하십시오. | 끔 |
| Show Volume Overlay | 음량 키로 Curve의 음량을 바꿀 때 메뉴 막대의 사운드 아이콘 아래에 음량을 표시합니다. | 켬 |
| Global Menu Shortcut | 어디서나 메뉴 막대 패널을 여는 키 조합을 설정합니다. [키보드 단축키](keyboard-shortcuts.md)를 참조하십시오. | 끔 |
| Plug-in Windows Shortcut | 어디서나 프리셋의 플러그인 창을 보이거나 숨기는 키 조합을 설정합니다. | 끔 |
| Window Layout Shortcut | 어디서나 프리셋의 플러그인 창을 창 레이아웃대로 되돌리는 키 조합을 설정합니다. | 끔 |
| Preset Keys | Keys...를 클릭하면 패널이나 Curve 메뉴가 열려 있을 때 각 프리셋을 선택하는 키를 보고, 프리셋에 고유한 키를 지정할 수 있습니다. [키보드 단축키](keyboard-shortcuts.md)를 참조하십시오. | 자동 |

### MIDI

| 항목 | 기능 | 기본값 |
|---|---|---|
| Program Change Selects Preset | 컨트롤러의 프로그램 체인지로 프리셋을 불러옵니다. [MIDI 컨트롤](midi-control.md)을 참조하십시오. | 끔 |
| Program Numbers... | 프리셋에 고정 프로그램 번호를 줍니다. | 자동 |
| Next Preset Control, Previous Preset Control | 프리셋을 차례로 넘기는 컨트롤러의 버튼입니다. | |
| Clear Preset Controls | 두 버튼 할당을 모두 제거합니다. | |
| Show/Hide Windows, Restore Layout, Mono, Dim, Mute Output | 플러그인 창을 보이거나 숨기거나, 창 레이아웃대로 되돌리거나, Curve의 출력 스위치를 전환하는 컨트롤러의 버튼입니다. [앱 전체 컨트롤](midi-control.md)을 참조하십시오. | |
| Next Master, Previous Master | 다음 또는 이전 [마스터 프리셋](master.md)으로 전환하는 컨트롤러의 버튼입니다. | |

불러온 프리셋 자체의 MIDI 매핑은 편집기 메뉴의 MIDI Mappings...에 있습니다. [MIDI 제어](midi-control.md)를 참고하십시오.
