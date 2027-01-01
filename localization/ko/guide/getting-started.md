# Curve 시작하기

Curve는 Apple silicon 또는 Intel Mac에서 macOS Sonoma 14.2 이상이 필요합니다.

## Curve 설치

1. [최신 릴리스](https://github.com/tomderham/curve/releases/latest/download/Curve_Installer.dmg)에서 Curve를 다운로드합니다.
2. 디스크 이미지를 열고 `Curve.app`을 옆에 있는 응용 프로그램 폴더로 드래그합니다.
3. 응용 프로그램 폴더에서 Curve를 엽니다. 디스크 이미지에서 열면 Curve가 응용 프로그램 폴더로 옮기도록 제안하므로 Move to Applications를 클릭합니다.

Curve는 메뉴 막대에서 실행됩니다. 처음 사용할 때는 편집기 창이 열립니다. 그 이후에는 창이 열리지 않은 상태로 시작하며, 편집기나 플러그인 창이 열려 있는 동안에만 Dock에 나타납니다.

Curve의 메뉴 막대 아이콘을 클릭하면 [메뉴 막대 패널](menu-bar-panel.md)이 열리며, 여기에서 프리셋을 전환하고 편집기를 엽니다. Curve의 메뉴는 편집기 창 왼쪽 위의 메뉴 아이콘입니다. Audio Settings...와 Preferences... 같은 Settings 항목은 이 메뉴의 Settings 하위 메뉴와 패널 오른쪽 위의 톱니바퀴 메뉴에 있습니다.

## 플러그인 스캔

AUNBandEQ 같은 macOS 내장 플러그인이나 [Curve 자체 플러그인](curve-plugins.md)만 사용하려면 이 단계를 건너뛰십시오.

Curve를 처음 열면 Mac에 이미 있는 플러그인을 스캔하도록 제안합니다. Scan Now를 클릭하십시오. 나중에 스캔하거나 다시 스캔하려면:

1. Settings > Plug-in Manager를 선택합니다.
2. Scan for New Plug-ins를 클릭합니다. AU, VST3, LV2 플러그인을 스캔하며, 설치된 플러그인이 없는 포맷은 건너뜁니다. 시간이 걸릴 수 있으며, macOS가 플러그인이 사용하는 폴더에 Curve가 접근하도록 허용할지 물을 수 있습니다.
3. 창을 닫습니다.

옆에 있는 More...에는 목록 지우기 같은 다른 옵션이 있습니다. Plug-in Formats에서 사용하지 않는 포맷의 선택을 해제하십시오. 예를 들어 AU 플러그인만 사용한다면 VST3입니다. 해당 포맷의 플러그인은 목록에서 제거되고 스캔에서도 제외됩니다. 그 플러그인을 사용하는 프리셋은 계속 불러올 수 있으며, macOS 내장 AU는 항상 남아 있습니다. 다시 선택하면 해당 포맷을 스캔합니다.

Curve가 실행 중일 때를 포함해 플러그인이 설치, 업데이트 또는 제거되면, 목록이 오래되지 않도록 Curve가 목록을 업데이트할지 묻습니다. 변경된 플러그인만 스캔하려면 Update List를 클릭합니다. 그중에 Curve를 시작한 후 사용한 플러그인이 있으면, Curve가 이어서 재시작을 제안합니다. macOS는 Curve를 종료할 때까지 처음 불러온 버전을 계속 실행하기 때문입니다. 더 이상 묻지 않게 하려면 More...에서 Ask When Plug-ins Change의 선택을 해제합니다.

## 오디오 기기 선택

1. Settings > Audio Settings...를 선택합니다.
2. 출력 인터페이스를 선택하고, [루프백](loopback.md)을 사용하지 않는다면 입력 인터페이스도 선택합니다. 출력 인터페이스가 없는 동안에는 편집기 아래쪽 상태 막대에 No audio interface가 표시됩니다. 클릭하면 Audio Settings가 열립니다.
3. 원하는 채널과 샘플레이트, 버퍼 크기를 선택합니다.
4. MIDI를 사용한다면 MIDI 인터페이스를 선택합니다.
5. 창을 닫습니다.

## 첫 프리셋 만들기

프리셋은 편집기에서 연결된 노드의 체인입니다. 편집기가 열려 있지 않으면 메뉴 막대 패널 아래쪽의 Show Editor를 클릭합니다.

1. Audio Input, Interface Loopback (In), Audio Output 노드가 보이며, 활성화한 채널마다 회색 핀이 있습니다.
2. 편집기 배경을 오른쪽 클릭하고 플러그인을 선택합니다. 위쪽에 입력, 아래쪽에 출력이 있는 노드가 나타납니다. 또는 편집기 왼쪽 위의 +를 클릭하고 플러그인을 검색합니다.
3. 입력 노드의 회색 핀에서 플러그인의 입력 핀으로 드래그합니다.
4. 플러그인의 출력 핀에서 Audio Output 노드로 드래그합니다.
5. 플러그인 노드를 더블 클릭하여 창을 열고 조정합니다.
6. Curve의 메뉴에서 Save As Preset...을 선택하고 프리셋 이름을 입력합니다.

프리셋에 필요한 것은 이것이 전부입니다. 모든 프리셋 뒤에 같은 헤드폰 또는 스피커 보정이나 다른 플러그인을 두고 싶다면, 나중에 프리셋을 Audio Output에 바로 연결하는 대신 Master 노드에 연결할 수 있습니다. [마스터](master.md)를 참고하십시오.

프리셋에서 Interface Loopback (In) 노드를 사용하지 않는다면 노드를 제거하거나, 적어도 핀을 연결하지 않은 상태로 두십시오. 그렇지 않으면 오디오가 음소거될 수 있습니다.

특이한 라우팅에는 주의하십시오. Curve에는 피드백 루프에 대한 보호 기능이 어느 정도 있지만, 잘못된 구성은 여전히 장비나 청력을 손상시킬 수 있습니다.

## 설정 마무리

- Curve를 처음 열면 로그인할 때 열지 묻습니다. 나중에 바꾸려면 Settings > Preferences...를 선택하고 Open at Login을 켜거나 끕니다.
- 자동 업데이트 확인은 기본적으로 켜져 있습니다. 끄려면 Settings > Preferences...를 선택하고 Auto-Check for App Updates를 끕니다.

## 다음 단계

- [메뉴 막대 패널](menu-bar-panel.md)
- [프리셋](presets.md)
- [마스터](master.md)
- [헤드폰 EQ 및 보정](eq-and-autoeq.md)
- [루프백 및 시스템 오디오](loopback.md)
