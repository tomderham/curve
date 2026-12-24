# 키보드 단축키

## 어디서나 메뉴 막대 패널 열기

전역 단축키는 다른 앱이 앞에 있을 때도 [메뉴 막대 패널](menu-bar-panel.md)을 엽니다. 이전 메뉴를 사용 중이라면 Curve의 메뉴를 엽니다. 설정하기 전까지는 꺼져 있습니다.

1. Settings > Preferences...를 선택한 다음 Keyboard 탭에서 Global Menu Shortcut 옆의 Change...를 클릭합니다.
2. Record Shortcut을 클릭한 다음 Command, Option 또는 Control이 포함된 키 조합을 누릅니다. 취소하려면 Esc 키를 누릅니다.
3. Save를 클릭합니다.

⌥⇧C를 사용하려면 Reset to Default를, 단축키를 끄려면 Disable을 클릭합니다.

## 어디서나 플러그인 창 보이기 또는 숨기기

Plug-in Windows Shortcut은 다른 앱이 앞에 있을 때도 현재 프리셋의 플러그인 창을 함께 보이거나 숨깁니다. 설정하기 전까지는 꺼져 있습니다. Keyboard 탭에서 Plug-in Windows Shortcut 옆의 Change...를 클릭한 다음, 위와 같이 단축키를 기록합니다. 기본값은 없습니다. [플러그인 창](editor.md)을 참조하십시오.

## 어디서나 창 레이아웃 복원

Window Layout Shortcut은 다른 앱이 앞에 있을 때도 현재 프리셋의 플러그인 창을 창 레이아웃대로 되돌립니다. 설정하기 전까지는 꺼져 있습니다. Keyboard 탭에서 Window Layout Shortcut 옆의 Change...를 클릭한 다음, 위와 같이 단축키를 기록합니다. 기본값은 없습니다. [플러그인 창](editor.md)을 참조하십시오.

## 음량 키로 Curve의 음량 조절

일부 오디오 인터페이스에는 macOS가 사용할 수 있는 음량 컨트롤이 없어서 키보드의 음량 키가 작동하지 않습니다. 이 경우 Curve가 음량 키로 자체 출력 음량을 조절할 수 있습니다.

1. Settings > Preferences...를 선택한 다음 Keyboard 탭을 엽니다. Volume Keys를 When macOS Can't Control the Interface's Volume으로 설정합니다.
2. macOS가 요청하면 시스템 설정 > 개인정보 보호 및 보안 > 손쉬운 사용에서 Curve에 손쉬운 사용 접근 권한을 줍니다. Curve가 키 입력을 받으려면 이 권한이 필요합니다.

그러면 Curve는 macOS처럼 메뉴 막대의 사운드 아이콘 아래에 자체 음량 오버레이를 표시합니다.

- 음량 키는 macOS처럼 16단계로 조절됩니다. 더 세밀하게 조절하려면 Shift와 Option을 누른 채 음량 키를 누릅니다.
- 음소거 키는 Curve의 출력을 끄고 켭니다.

Curve는 macOS의 출력이 Curve의 출력 인터페이스이고, macOS가 Curve가 재생하는 채널의 음량을 조절할 수 없을 때만 키를 가져옵니다. 여기에는 음량 컨트롤이 전혀 없는 인터페이스와, macOS 음량 컨트롤이 Curve가 재생하는 채널이 아닌 일부 채널에만 적용되는 인터페이스가 포함됩니다. 그 밖의 경우에는 키가 macOS에서 평소처럼 작동합니다. 키가 항상 Curve의 음량을 조절하도록 하려면 대신 Always를 선택합니다.

기본적으로 Curve의 음량은 플러그인을 거친 뒤 Curve가 출력하는 모든 소리에 적용됩니다. macOS와 다른 앱의 오디오 음량만 조절하려면 Volume Keys 아래의 메뉴에서 Control Interface Loopback Volume을 선택합니다. 그러면 키가 [Interface Loopback (In)](loopback.md) 노드만 줄이므로, Audio Input과 Curve 안의 악기 플러그인에서 나오는 오디오는 레벨이 유지됩니다. 프리셋에 연결된 Interface Loopback (In) 노드가 없으면 키는 macOS에서 평소처럼 작동합니다. 되돌리려면 Control Curve's Output Volume을 선택합니다.

Curve의 음량은 키로 조절할 때, 그리고 macOS가 조절할 수 있는 음량이 인터페이스에 없을 때 적용됩니다. 후자의 경우 [메뉴 막대 패널](menu-bar-panel.md)의 슬라이더가 이 음량을 조절합니다. 그 밖의 경우 Curve는 최대 레벨로 재생합니다. Curve는 종료할 때 음량을 기억합니다. 최대 음량에서는 오디오를 전혀 건드리지 않습니다.

오버레이를 숨기려면 Keyboard 탭에서 Show Volume Overlay를 끕니다.

## 키보드로 프리셋 전환

메뉴 막대 패널이나 Curve의 메뉴가 열려 있는 동안 키를 눌러 프리셋을 선택합니다. 키는 각 프리셋 옆에 표시됩니다.

| 프리셋 | 키 |
|---|---|
| 1~10 | 1부터 0까지 |
| 11~20 | Option과 1부터 0까지 |
| 21~30 | Shift와 1부터 0까지 |

예를 들어 어떤 앱에서든 전역 단축키를 누른 다음 2를 누르면 두 번째 프리셋으로 전환됩니다.

기본적으로 키는 패널이 프리셋을 표시하는 순서대로 배정되므로, 프리셋을 추가하거나 이름을 바꾸면 프리셋의 키가 바뀝니다. 프리셋에 고정 키를 주려면 메뉴 막대 패널이나 Save Preset 창에서 프리셋을 오른쪽 클릭하고 Key를 선택한 다음 키를 고릅니다. 다른 프리셋은 남은 키를 사용합니다. 되돌리려면 Automatic, from Its Place in the List를 선택합니다. 모든 프리셋의 키를 한 목록에서 보고 지정하려면 Settings > Preferences...를 선택한 다음 Keyboard 탭에서 Preset Keys 옆의 Keys...를 클릭합니다.

## 편집기에서

| 키 | 동작 |
|---|---|
| ⌘N | 새 프리셋, 또는 마스터를 편집하는 중에는 새 마스터 프리셋 |
| ⌘S | 프리셋 또는 마스터 프리셋을 같은 이름으로 저장 |
| ⇧⌘S | Save As Preset... 또는 Save Master Preset As... |
| Esc | 마스터에서 프리셋으로 돌아가기 |

## 편집기에서 MIDI Learn 또는 자르기 중

| 키 | 동작 |
|---|---|
| Esc | MIDI Learn 종료 또는 플러그인 창 자르기 종료 |
| Delete | MIDI Learn 중 선택한 컨트롤의 매핑 제거 |

플러그인이 키를 사용하지 않는 한, 플러그인 창 자체에서도 Esc 또는 Return 키로 자르기를 마칠 수 있습니다. [플러그인 창](editor.md)을 참조하십시오.
