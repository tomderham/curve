# 문제 해결

## 소리가 나지 않거나 일부 채널이 음소거됨

- 편집기 아래쪽 상태 막대에 주황색 메시지가 표시되면 클릭하십시오. 해결할 수 있는 곳이 열립니다. 예를 들어 Curve에 마이크 사용이나 시스템 오디오 녹음을 허용하는 시스템 설정 페이지입니다. 메뉴 막대 패널도 헤더 아래에 같은 경고를 표시합니다.
- 노드가 Audio Output까지 끝까지 연결되어 있는지 확인하십시오.
- 프리셋에 Interface Loopback (In) 노드가 있지만 사용하지 않는다면, 노드를 제거하거나 핀을 연결하지 않은 상태로 두십시오. [루프백](loopback.md)을 참조하십시오.
- 선택한 인터페이스를 분리했다면, Curve는 다른 출력을 사용하지 않고 인터페이스가 돌아올 때까지 무음 상태로 있습니다. 다른 인터페이스를 사용하려면 Audio Settings에서 선택하십시오.
- 무거운 프리셋에서 소리가 멈추면 몇 초 기다리십시오. macOS가 Curve에 오디오를 요청하지 않게 되면 Curve가 인터페이스를 다시 시작하고 상태 막대에 알립니다. 다시 발생하면 일부 플러그인을 바이패스하거나 Audio Settings에서 더 큰 버퍼를 선택하십시오.
- 바이패스되거나 뮤트된 노드가 없는지, [Audio Settings](audio-settings.md)에서 올바른 채널이 활성화되어 있는지 확인하십시오.

## Curve Help에 콘텐츠를 사용할 수 없다고 표시됨

Curve Help는 Curve가 응용 프로그램 폴더에 있을 때만 열립니다. Curve를 그곳으로 옮긴 다음 다시 시도하십시오.

## Curve를 연 뒤 찾을 수 없음

Curve는 메뉴 막대에서 실행되며 보통 창을 열지 않습니다. 메뉴 막대 아이콘을 클릭한 다음 패널 아래쪽의 Show Editor를 클릭하십시오. 기본적으로 Curve는 편집기나 플러그인 창이 열려 있는 동안에만 Dock에 나타납니다. Dock에 계속 두려면 Settings > Preferences...를 선택하고 Show Dock Icon을 Always로 설정하십시오.

## Curve의 메뉴 막대 아이콘을 클릭하면 다른 Space로 이동함

Show Dock Icon이 Never로 설정되어 있으면 Curve에는 자체 메뉴 막대가 없으므로, Curve가 활성 앱인 동안에도 메뉴 막대는 이전에 사용한 앱의 것입니다. 메뉴 막대를 클릭하면 그 앱이 다시 활성화되며, 시스템 설정 > 데스크탑 및 Dock에서 "응용 프로그램으로 전환할 때, 응용 프로그램에 대해 윈도우가 열려 있는 Space로 전환"이 켜져 있으면 macOS가 그 앱의 Space로 이동합니다. Settings > Preferences...에서 Show Dock Icon을 While a Window Is Open 또는 Always로 설정하십시오.

## 프리셋에 대한 변경 사항이 사라짐

Curve는 변경 사항을 프리셋에 자동으로 저장하지 않습니다. Save As Preset...을 사용하여 기존 프리셋을 덮어쓰십시오. Curve는 종료할 때 저장하지 않은 변경 사항을 보관하지만, 다른 프리셋을 불러오면 변경 사항은 버려집니다. [프리셋](presets.md)을 참조하십시오.

## 메뉴에 플러그인이 없음

Settings > Plug-in Manager를 선택하고 Scan for New Plug-ins를 클릭하십시오. [Curve 시작하기](getting-started.md)를 참조하십시오.

Plug-in Manager 목록 아래쪽에 Scan failed 카테고리로 빨간색으로 표시된다면, 플러그인이 충돌했거나 불러오는 데 30초 넘게 걸린 것이며 이후 스캔에서는 건너뜁니다. 오른쪽 클릭하고 Retry Scan을 선택하거나, Remove from List를 선택하여 목록에서 지우십시오. 실패한 모든 플러그인을 다시 시도하려면 More...를 클릭하고 Retry Failed Plug-ins를 선택합니다.

## 플러그인의 핀 수가 잘못됨

노드를 오른쪽 클릭하고 Configure Audio I/O를 선택하십시오.

## 샘플레이트가 계속 바뀜

다른 앱이 하드웨어의 샘플레이트를 바꾸고 있을 수 있습니다. Curve가 샘플레이트를 되돌리게 하려면 [Audio Settings](audio-settings.md)에서 Always enforce sample rate를 켜십시오.

## 상태 막대에 Released while idle이 표시됨

Release audio interface when idle이 켜져 있고, 재생 중인 소리가 없어 Curve가 인터페이스를 놓아 준 상태입니다. 소리가 시작되면 인터페이스를 다시 가져옵니다. [오디오 설정 및 기기](audio-settings.md)를 참조하십시오.

## 플러그인이 바이패스해도 계속 작동함

일부 플러그인은 노드의 바이패스 버튼이 사용하는 자체 바이패스가 있지만 이에 반응하지 않습니다. 그러면 버튼에는 플러그인이 바이패스된 것으로 표시되지만 처리는 계속됩니다. 노드를 오른쪽 클릭하고 Use Curve's Bypass를 선택하십시오. 그러면 Curve가 직접 플러그인을 바이패스합니다. [노드 메뉴](editor.md)를 참조하십시오.

## 무거운 프리셋에서 오디오가 끊김

편집기의 배경을 오른쪽 클릭하고 Show Processing Load를 선택하여 어떤 플러그인이 가장 많은 부하를 차지하는지 확인하십시오. Preferences에서 Multi-Core Processing이 Automatic으로 설정되어 있는지 확인하십시오. 이 기능은 서로 다른 분기에 있는 플러그인을 여러 코어에 나누지만, 체인에서 차례로 이어진 플러그인은 계속 한 코어에서 번갈아 처리되므로 무거운 플러그인이 길게 이어진 체인은 여전히 부담이 클 수 있습니다. [Audio Settings](audio-settings.md)에서 버퍼 크기를 늘리면 각 플러그인에 더 많은 시간이 주어지지만 레이턴시가 늘어납니다. [각 노드가 차지하는 부하 확인](editor.md)을 참조하십시오.

## Multi-Core Processing에서만 플러그인이 끊기거나 충돌함

일부 오래된 플러그인은 두 개의 사본이 동시에 실행되면 제대로 동작하지 않습니다. 플러그인의 노드를 오른쪽 클릭하고 Exclude from Multi-Core Processing을 선택하면 해당 플러그인의 모든 사본이 한 코어에서 처리됩니다. 그래도 해결되지 않으면 Preferences에서 Multi-Core Processing을 Off로 설정하십시오.

## 클릭음, 끊김 또는 레이턴시의 원인을 알 수 없음

Preferences에서 Record audio diagnostics for 24 hours를 켜고 문제가 발생할 때까지 Curve를 사용한 다음 시각을 적어 두십시오. 로그를 보려면 Show Log in Finder를 클릭하십시오. 로그에는 Curve가 제시간에 끝내지 못한 블록과 가장 오래 걸린 플러그인, macOS가 Curve를 늦게 호출한 때, [루프백](loopback.md)의 데이터가 부족해진 때, 인터페이스와 각 플러그인의 레이턴시, 작업이 코어에 나뉜 방식이 기록됩니다. 그 시각에 아무것도 없다면 Curve는 제때 처리한 것이므로 플러그인 자체, 인터페이스와 케이블, 다른 앱을 확인하십시오.

로그는 다른 사람에게 보내지 않는 한 Mac에만 남습니다. 오디오 기기, 프리셋, 플러그인의 이름은 들어 있지만 오디오는 들어 있지 않습니다. 문제를 신고할 때는 로그를 첨부하고 문제가 발생한 시각을 알려 주십시오.

## Bypass Effects로 플러그인이 꺼지지 않음

Bypass Effects는 이펙트만 바이패스합니다. 악기, Player, Looper 같은 오디오 소스와 Meter는 바이패스해 봤자 소리가 나지 않게 될 뿐이므로 계속 작동합니다. 이런 플러그인을 끄려면 각자의 스위치를 사용하십시오.

## AirPods가 자동으로 전환되지 않음

프리셋에서 Audio Input 노드에 연결된 것이 있는지 확인하십시오. Curve가 오디오 입력을 열어 두고 있는 동안에는 macOS가 AirPods를 전환하지 않으므로, 필요하지 않다면 연결을 해제하십시오. Mac에서 재생하는 소리를 들으려면 대신 Interface Loopback (In) 노드를 사용하십시오. BlackHole 같은 가상 기기와 함께 Audio Input이 필요하다면 Settings > Preferences...를 선택하고 Release audio interface when idle을 켜십시오. [오디오 설정 및 기기](audio-settings.md)를 참조하십시오.

## 음량 키로 Curve의 음량이 바뀌지 않음

- Settings > Preferences...의 Keyboard 탭에서 Volume Keys가 Off로 설정되어 있지 않은지 확인하십시오.
- Keyboard 탭에 Allow Accessibility Access...가 표시되면 클릭하고 손쉬운 사용에서 Curve를 켜십시오. Curve가 이미 켜져 있다면 껐다가 다시 켜십시오.
- When macOS Can't Control the Interface's Volume에서는 macOS가 Curve가 재생하는 채널의 음량을 조절할 수 있거나 macOS의 출력이 Curve의 출력 인터페이스가 아니면 macOS가 키를 유지합니다. Audio Settings에서 Force macOS system output to this interface를 켜거나 Always를 선택하십시오. [키보드 단축키](keyboard-shortcuts.md)를 참조하십시오.
- Control Interface Loopback Volume에서는 프리셋에 연결된 Interface Loopback (In) 노드가 있을 때만 Curve가 키를 가져옵니다. [루프백](loopback.md)을 참조하십시오.

## Curve가 MIDI 컨트롤러에 반응하지 않음

Audio Settings의 MIDI 입력에서 컨트롤러가 활성화되어 있는지, 매핑이 프리셋과 함께 저장되었는지 확인하십시오. [MIDI 제어](midi-control.md)를 참고하십시오.

## 여기 있는 방법으로 해결되지 않음

[Curve Forum](https://tomderham.github.io/curve/forum/)에 질문하십시오. Settings 메뉴의 Curve Forum에서도 열 수 있습니다. 어떤 일이 있었는지, Curve와 macOS의 버전, 사용하는 오디오 인터페이스와 플러그인을 알려 주십시오. 포럼은 누구나 읽을 수 있습니다. 글을 쓰려면 무료 계정이 필요합니다.
