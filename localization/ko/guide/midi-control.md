# MIDI 컨트롤

MIDI 컨트롤러나 키보드로 악기 플러그인을 연주하고, 플러그인 파라미터를 바꾸고, 노드를 바이패스하거나 뮤트하고, 프리셋을 전환할 수 있습니다. [Audio Settings](audio-settings.md)의 MIDI 입력에서 기기를 활성화하십시오.

## 플러그인 제어 방법 선택

컨트롤러로 플러그인을 제어하는 방법은 두 가지입니다.

- **플러그인에 MIDI 연결.** MIDI Input 노드가 플러그인의 호박색 입력 핀으로 MIDI를 바로 보내고, 플러그인이 이를 어떻게 처리할지 결정합니다. 악기를 연주하거나 플러그인에 내장된 MIDI 매핑을 사용할 때 이 방법을 씁니다.
- **Curve의 MIDI Learn 사용.** Curve가 컨트롤러를 직접 읽은 다음 플러그인의 파라미터, 바이패스 또는 뮤트를 대신 바꿉니다. MIDI Input 노드나 연결이 필요하지 않습니다. 호박색 입력 핀이 없는 플러그인이나 바이패스와 뮤트에 이 방법을 씁니다.

MIDI Learn은 플러그인이 호스트에 제공하는 파라미터에만 접근할 수 있습니다. 일부 플러그인, 특히 대형 악기는 컨트롤 중 일부만 제공합니다. MIDI Learn 중에 플러그인 창의 컨트롤을 움직여도 아무 반응이 없다면 Curve는 그 컨트롤을 매핑할 수 없습니다.

플러그인에 호박색 입력 핀과 자체 MIDI 학습 기능이 있다면, 대개 모든 컨트롤에 접근할 수 있으므로 그쪽이 더 쉬운 경우가 많습니다. MIDI Input 노드를 플러그인에 연결한 다음 플러그인 창에서 매핑을 설정합니다. 방법은 플러그인 설명서를 참조하십시오.

노브나 버튼마다 한 가지 방법만 사용하십시오. Curve의 MIDI Learn으로 매핑한 컨트롤은 MIDI Input 노드를 통해 플러그인에 전달되지 않으므로 플러그인이 반응하지 않습니다.

## 악기 플러그인 연주

1. 편집기 배경을 오른쪽 클릭하고 악기 플러그인을 추가합니다.
2. 편집기 배경을 오른쪽 클릭하고 MIDI I/O > MIDI Input을 선택합니다.
3. MIDI Input 노드의 호박색 핀에서 악기 상단의 호박색 핀으로 드래그합니다. MIDI 핀과 연결은 호박색이고, 오디오 핀과 연결은 회색입니다.
4. 악기의 회색 출력 핀에서 Audio Output 노드로 드래그합니다.
5. Save As Preset...을 선택하여 구성을 저장합니다.

MIDI에 반응하는 이펙트 플러그인도 같은 방식으로 연결합니다. 플러그인에서 외부 기기로 MIDI를 보내려면 Audio Settings에서 기기를 MIDI 출력으로 활성화한 다음, 플러그인의 호박색 출력 핀을 MIDI Output 노드에 연결합니다.

## MIDI Learn으로 컨트롤 매핑

1. 편집기 왼쪽 위의 메뉴 아이콘을 클릭하고 MIDI Learn을 선택합니다. 편집기에 강조 테두리가 생기고 상태 막대가 안내합니다.
2. 제어할 대상을 선택합니다.
   - 플러그인 파라미터의 경우 플러그인 창을 열고 컨트롤을 움직입니다. Looper 같은 Curve 자체 플러그인에서는 버튼을 클릭합니다.
   - 노드의 바이패스의 경우 전원 버튼을 클릭합니다.
   - 노드를 뮤트하려면 노드를 오른쪽 클릭하고 Mute를 선택합니다.
   - 템포, Tap 또는 Start/Stop의 경우 편집기 상단 막대나 Transport 도구 창에서 해당 항목을 클릭합니다.
3. 컨트롤러의 노브, 페이더 또는 버튼을 움직입니다. 매핑이 바로 만들어지며, 이어서 다른 컨트롤을 매핑할 수 있습니다.
4. 마치려면 Esc 키를 누르거나 MIDI Learn을 다시 선택합니다.

매핑은 프리셋과 함께 저장되므로 Save As Preset...을 사용하여 저장하십시오.

마스터의 노드도 같은 방법으로 매핑할 수 있으며, 이 매핑은 마스터 프리셋과 함께 저장됩니다. [마스터](master.md)를 참고하십시오.

## 매핑 제거

- 선택한 파라미터, 바이패스 또는 뮤트의 매핑을 제거하려면 MIDI Learn 중에 Delete 키를 누릅니다.
- 노드의 모든 매핑을 제거하려면 노드를 오른쪽 클릭하고 Clear MIDI Mappings를 선택합니다.
- 컨트롤을 다른 대상으로 옮기려면 기존 매핑을 제거하십시오. 다시 매핑하면 대상이 추가되기 때문입니다.

## 매핑된 컨트롤의 동작

- 노브와 페이더(CC)는 파라미터의 전체 범위를 다룹니다. 아래의 MIDI Mappings...에서 범위를 좁힐 수 있습니다.
- 노트와 프로그램 체인지는 대상을 토글합니다.
- 바이패스와 뮤트, 그리고 Record 같은 켜기/끄기 파라미터의 경우, Curve는 CC 버튼이 누를 때마다 토글되는 모멘터리 방식인지, 버튼 상태를 따르는 래칭 방식인지 알아냅니다.
- 하나의 컨트롤로 여러 대상을 제어할 수 있습니다. MIDI Learn으로 다시 매핑하면 대상이 추가됩니다. 대상이 여러 개인 컨트롤은 뮤트된 노드의 파라미터는 건드리지 않으므로, [장면](presets.md)에서 노브 하나로 장면이 사용하는 악기를 제어할 수 있습니다.
- 템포에 매핑한 노브나 페이더는 40~240 BPM을 오가며, MIDI Mappings...에서 범위를 좁힐 수 있습니다. Tap에 매핑한 버튼은 템포를 탭하고, Start/Stop에 매핑한 버튼은 트랜스포트를 시작하고 멈춥니다.

매핑이 있는 노드에는 작은 MIDI 소켓 아이콘이 표시됩니다. 노드에 포인터를 올리면 상태 막대에서 매핑을 볼 수 있습니다.

매핑된 MIDI 메시지는 MIDI Input 노드를 통해 플러그인에 전달되지 않습니다. 그 밖의 모든 MIDI는 전달됩니다.

## 매핑 조정

편집기 창 왼쪽 위의 메뉴 아이콘을 클릭하고 MIDI Mappings...을 선택하면 불러온 프리셋과 마스터의 매핑을 볼 수 있습니다. MIDI Learn을 사용하거나 프리셋을 전환하는 동안에도 창을 열어 둘 수 있습니다. 매핑마다 다음을 설정할 수 있습니다.

- **Mode:** 노브나 페이더가 값을 설정하는 Range, 누를 때마다 두 값 사이를 전환하는 Toggle, 또는 버튼을 누르고 있거나 래치된 동안 대상이 켜지는 Follow.
- **Input:** 노브, 페이더 또는 페달이 움직임의 한쪽 끝에서 다른 쪽 끝까지 보내는 값으로, 바꾸지 않으면 0–127입니다. 익스프레션 페달이 0이나 127에 닿지 않아 파라미터가 From이나 To에 끝까지 닿지 않는다면, Learn을 클릭하고 페달을 한쪽 끝에서 다른 쪽 끝까지 움직인 다음 Done을 클릭하십시오. 또는 5–120처럼 두 값을 입력하십시오. Input은 Range 모드에서만 쓰입니다.
- **From 및 To:** 노브나 페이더가 오가는 값입니다. 범위를 좁히면 더 세밀하게 조절할 수 있습니다. 예를 들어 Gain 노드에서 -20 dB~+6 dB. Toggle과 Follow에서는 끄기 값과 켜기 값입니다. 파라미터 단위의 값이나 25% 같은 백분율을 입력합니다.
- **Invert:** 컨트롤을 반대로 합니다.

바이패스와 뮤트 매핑에는 From과 To가 없습니다. 매핑을 제거하려면 ×를 클릭합니다. 매핑은 프리셋과 함께 저장되므로 Save As Preset...을 사용하여 변경 사항을 저장하십시오.

## 컨트롤러로 프리셋 전환

Settings > Preferences...를 선택한 다음 MIDI 탭을 엽니다. 다음 설정은 모든 프리셋에 적용됩니다.

- **Program Change Selects Preset:** 기본적으로 꺼져 있습니다. 프로그램 체인지가 알파벳순으로 프리셋을 선택합니다. 프로그램 1은 첫 번째 프리셋을, 2는 두 번째 프리셋을 불러오는 식입니다. 번호는 대부분의 컨트롤러가 표시하는 대로 1부터 시작합니다. MIDI 자체는 하나 작은 값을 보내므로, 0~127로 표시하는 컨트롤러는 0으로 첫 번째 프리셋을 선택합니다.
- **Program Numbers...:** 프리셋에 고정 번호를 주어, 프리셋을 추가하거나 이름을 바꿔도 번호가 바뀌지 않게 합니다. 다른 프리셋은 남은 번호를 사용합니다.
- **Next Preset Control** 및 **Previous Preset Control:** 옆의 MIDI Learn...을 클릭한 다음 컨트롤러에서 사용할 버튼을 누릅니다. 프리셋은 [메뉴 막대 패널](menu-bar-panel.md)에 표시되는 순서대로, 장면 그룹별로 모아서 전환됩니다.
- **Clear Preset Controls:** 두 버튼 할당을 모두 제거합니다.

불러온 프리셋이나 마스터가 같은 컨트롤을 자체적으로 매핑하고 있으면 그 매핑이 대신 사용됩니다. Save As Preset...이나 Audio Settings 같은 창이 열려 있는 동안에는 MIDI로 프리셋이 바뀌지 않습니다.

## 앱 전체 컨트롤

같은 탭의 Plug-in Windows, Output 및 Master 아래에서 모든 프리셋에서 작동하는 버튼을 매핑할 수 있습니다.

- **Show/Hide Windows:** 프리셋의 플러그인 창을 함께 보이거나 숨깁니다. [플러그인 창](editor.md)을 참조하십시오.
- **Restore Layout:** 프리셋의 플러그인 창을 창 레이아웃대로 되돌립니다.
- **Mono**, **Dim** 및 **Mute Output:** [메뉴 막대 패널](menu-bar-panel.md)의 출력 스위치입니다.
- **Next Master** 및 **Previous Master:** 다음 또는 이전 [마스터 프리셋](master.md)으로 전환합니다.

옆의 MIDI Learn...을 클릭한 다음 컨트롤러의 버튼을 누릅니다. 누를 때마다 켜지거나 꺼지며, Next Master와 Previous Master는 마스터 프리셋을 전환합니다. 제거하려면 Clear를 클릭합니다.

## Curve 자체 플러그인의 컨트롤

| 플러그인 | 컨트롤 |
|---|---|
| Gain | 게인 및 뮤트 |
| Volume | Mode, Curve, Restart, Position, Min Volume, Rise, Sensitivity |
| Pan | 팬 |
| Clipper | Ceiling |
| Tuner | Mute, Reference, Tone |
| Chords | Delay, Capo, Spelling |
| Harmony Ideas | Genre, Ideas, Section, Level, After My Loop, Mute Input, Chords, Bass, Drums |
| Stereo Utility | 모드 및 폭 |
| Widener | Model, 버튼, 노브 |
| Headphone Crossfeed | Model, Amount, Angle |
| Headphone Speaker Emulation | Model, Finish, Monitors, Console, Hold Level, 노브 |
| A/B Switch | Select |
| Audio Recorder | 녹음 시작 및 정지, Auto(소리가 나면 시작) |
| Looper | Loop, Stop/Play, Undo/Redo, Clear, Play Once, Loop Volume, Older Layers, Reverse, Half Speed |
| Player | Play/Pause, Stop, Next Track, Previous, Level |
| Loop Player | Play/Pause, Stop/Play, Play Slot 1–8, Next Slot, Previous Slot, Launch, Pitch, Speed, Sync, Time, Level |
| Metronome | Volume, Accent, Clicks |
| Music Remote | Play/Pause, Next Track, Previous Track, Volume |
| Score Viewer | Next Page, Previous Page |
| IR Loader | Next IR, Previous IR, 노브 |
| NAM Loader | Next Model, Previous Model, Output Mode, 노브 |
| Compressor, Drive, Phaser, Reverb 등 나머지 이펙트 | Model(선택할 수 있는 경우), 버튼, 노브 |

Invert Phase, Mid/Side Encoder 및 Decoder에는 설정이 없으므로 대신 바이패스를 매핑하십시오. Sample Delay는 매핑할 수 없습니다.
