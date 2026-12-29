# 메뉴 막대 패널

메뉴 막대에서 Curve의 아이콘을 클릭하면 패널이 열립니다. 편집기를 열지 않고도 여기에서 프리셋을 전환하고, 플러그인을 켜고 끄고, Curve의 출력을 설정합니다. 패널 바깥 아무 곳이나 클릭하거나 Esc 키를 누르면 닫힙니다.

![프리셋, 마스터 프리셋, 플러그인, 출력이 있는 메뉴 막대 패널](images/menu-bar-panel@2x.png)

이전 버전의 Curve가 아이콘에서 열던 간단한 메뉴가 더 좋다면, Settings > Preferences...를 선택하고 Menu Bar 탭에서 Use legacy menu를 켜십시오.

## 헤더

헤더에는 출력 인터페이스와 그 샘플레이트가 표시됩니다. 포인터를 올리면 버퍼 크기와 플러그인 레이턴시를 볼 수 있습니다. 재생 중인 소리가 없어 Curve가 인터페이스를 놓아 주었다면 Released while idle이 표시됩니다. [AirPods 및 자동 전환](audio-settings.md)을 참조하십시오. macOS가 마이크를 허용하지 않는 등 Curve가 입력이나 루프백을 듣지 못하게 하는 문제가 있으면, 헤더 아래에 경고가 표시되고 해결할 수 있는 곳을 여는 버튼이 함께 나타납니다.

톱니바퀴를 클릭하면 Settings 메뉴가 열립니다: Audio Settings..., Plug-in Manager, Preferences..., Restore Window Layout, Lock Plug-in Windows for This Preset, Curve Help, Curve Forum, About Curve, Quit Curve.

## 프리셋 (Presets)

프리셋은 알파벳순으로 표시되며, 각 [장면](presets.md) 그룹은 하나의 카드에 함께 묶이고 가장자리에 그룹의 색이 표시됩니다. 현재 프리셋에는 체크 표시가 있습니다. 프리셋을 클릭하면 해당 프리셋으로 전환됩니다.

패널이 열려 있는 동안 각 프리셋 옆의 키를 누르면 해당 프리셋이 선택됩니다. 프리셋에 고정 키를 주려면 프리셋을 오른쪽 클릭하고 Key를 선택합니다. [키보드로 프리셋 전환](keyboard-shortcuts.md)을 참조하십시오.

현재 프리셋에 저장하지 않은 변경 사항이 있으면 제목에 Presets • modified가 표시됩니다. Save...를 클릭하여 저장합니다. [프리셋](presets.md)을 참조하십시오.

## 마스터 (Master)

현재 프리셋에 Master 노드가 있는 동안에는 프리셋 옆의 Master 열에 마스터 프리셋이 나열됩니다. 현재 프리셋에는 체크 표시가 있습니다. 하나를 클릭하면 마스터가 그 프리셋으로 전환됩니다. 제목 옆의 주황색 점은 마스터 프리셋에 저장하지 않은 변경 사항이 있다는 뜻입니다. [마스터](master.md)를 참고하십시오.

## 도구 (Tools)

기본적으로 꺼져 있습니다. Preferences의 Menu Bar 탭에서 켭니다. 프리셋에 Transport나 Score Viewer 같은 도구가 있으면 도구마다 버튼이 있습니다. 도구의 창이 열려 있는 동안 버튼이 켜져 있습니다. 클릭하면 창이 열리거나 닫힙니다. 특정 도구를 빼려면 편집기에서 칩을 오른쪽 클릭하고 Show in Menu Bar Panel을 끕니다. [Curve Plug-ins](curve-plugins.md)를 참조하십시오.

## 플러그인 (Plug-ins)

현재 프리셋의 플러그인이 각각을 켜고 끄는 스위치, 창을 열고 닫는 버튼과 함께 표시됩니다. 바이패스되거나 뮤트된 플러그인은 흐리게 표시되며, 뮤트된 플러그인에는 그렇다고 표시됩니다. Meter 플러그인은 레벨을 보여 줍니다. 옆의 화살표를 클릭하면 창에서처럼 측정값을 볼 수 있습니다. Tuner는 들리는 음 이름과 얼마나 벗어났는지 나타내는 점을 보여 줍니다. 옆의 화살표를 클릭하면 바늘과 줄이 나타나며, 스위치로 튜닝하는 동안 출력을 뮤트할 수 있습니다.

프리셋에 Master 노드가 있는 동안에는 [마스터](master.md)의 플러그인도 프리셋의 플러그인 뒤에 Master 제목 아래 표시할 수 있습니다. 직접 지정하지 않으면 표시되지 않습니다: 마스터 편집기에서 플러그인의 노드를 오른쪽 클릭하고 Show in Menu Bar Panel을 선택하십시오. Bypass Effects는 이 플러그인들을 바이패스하지 않습니다.

플러그인을 오른쪽 클릭하면 창 열기 또는 닫기, Keep Window on Top([플러그인 창](editor.md) 참고), Bypass, Mute, Hide from Menu Bar Panel 등의 옵션이 나옵니다. 숨긴 플러그인을 다시 표시하려면 편집기에서 노드를 오른쪽 클릭하고 Show in Menu Bar Panel을 선택합니다.

Bypass Effects를 클릭하면 프리셋의 모든 효과를 한 번에 바이패스하여 효과가 있을 때와 없을 때를 비교할 수 있습니다. 악기, Player, Looper 같은 오디오 소스와 Meter, Tuner, Chords는 계속 작동합니다. 다시 켜려면 Turn Effects On을 클릭합니다. 프리셋은 바뀌지 않습니다.

## 템포 (Tempo)

기본적으로 꺼져 있습니다. Preferences의 Menu Bar 탭에서 켭니다. 클릭하여 입력할 수 있는 프리셋의 템포, 박자, Tap, 트랜스포트의 Play/Stop이 표시됩니다. [템포와 트랜스포트](editor.md)를 참조하십시오.

## 출력 (Output)

다음 항목은 모든 프리셋에서 Curve가 재생하는 모든 소리에 적용됩니다.

- **Mono:** 각 출력 쌍을 모노로 믹스합니다.
- **Dim:** Curve의 출력을 20 dB 줄입니다.
- **Mute:** Curve의 출력을 음소거합니다.

이 항목들은 끌 때까지 켜져 있으며, 켜져 있으면 편집기의 상태 막대에 표시됩니다. MIDI 컨트롤러에 매핑할 수도 있습니다. [MIDI 제어](midi-control.md)를 참고하십시오.

슬라이더는 macOS의 음량 메뉴처럼 출력 인터페이스 자체의 음량을 조절합니다. 인터페이스에 macOS가 조절할 수 있는 음량이 없으면 슬라이더는 대신 Curve 자체의 음량을 조절합니다. 키보드의 음량 키로도 Curve의 음량을 조절하려면 Settings > Preferences...의 Keyboard 탭에 있는 Volume Keys에서 켜십시오. [음량 키로 Curve의 음량 조절](keyboard-shortcuts.md)을 참조하십시오. 조절할 수 있는 음량이 없으면 슬라이더는 표시되지 않습니다. 오른쪽의 미터는 Curve의 출력 레벨을 보여 줍니다.

## 하단

- **Show Editor:** 편집기를 엽니다. 편집기가 열려 있으면 이 버튼으로 편집기를 숨기거나, 다른 창 뒤에 있거나 다른 Space에 있을 때 앞으로 가져옵니다.
- **Hide Plug-in Windows:** 프리셋의 열려 있는 플러그인 창을 함께 숨기며, Show Plug-in Windows로 다시 보이게 합니다. [플러그인 창](editor.md)을 참조하십시오.

Curve가 Dock에 있으면 Dock의 아이콘을 오른쪽 클릭해도 같은 두 명령을 쓸 수 있습니다.

## 패널 사용자화

Settings > Preferences...를 선택한 다음 Menu Bar 탭을 엽니다.

| 항목 | 기능 | 기본값 |
|---|---|---|
| Use legacy menu | 메뉴 막대 아이콘을 클릭하면 패널 대신 Curve의 메뉴가 열립니다. | 끔 |
| Menu Bar Panel Shows | 표시할 섹션을 선택합니다: Tools, Plug-ins, Output controls, Output volume, Output level meter, Tempo and transport. | Tools, Tempo and transport를 제외한 모두 |
| Panel Background | Frosted (same as macOS menus), 시스템 설정 > 화면 모드의 Liquid Glass 설정을 따르는 Liquid Glass, 또는 Solid. | Frosted |
| Panel Appearance | Follow System, Light 또는 Dark. | Follow System |
