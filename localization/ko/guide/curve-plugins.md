# Curve Plug-ins

Curve에는 자체 플러그인이 들어 있습니다. 프리셋에 추가하려면 편집기 배경을 오른쪽 클릭하고 Curve Plug-ins를 선택하십시오.

그중 다수는 Audio Units 및 VST3로도 제공되어 [DAW에서](plug-ins-in-a-daw.md) 사용할 수 있습니다.

컨트롤에 포인터를 올리면 그 기능이 표시되며, 대부분의 창에서는 위쪽의 ? 를 클릭하면 이 설명서에서 해당 플러그인을 다루는 부분이 열립니다.

## 플러그인 찾기

- [EQ 및 다이내믹스](eq-and-dynamics.md): Parametric EQ, Graphic EQ, Exciter, Noise Gate, Compressor, De-Esser, Clipper, Volume
- [헤드폰 EQ 및 보정](eq-and-autoeq.md): AutoEQ 헤드폰 프로파일, EQ 파일, Headphone Crossfeed, Headphone Speaker Emulation
- [앰프 및 캐비닛](amps-and-cabinets.md): Guitar Amp, Bass Amp, NAM Loader, IR Loader
- [Drive 및 Saturation](drive-and-saturation.md): Drive, Saturation
- [Modulation 및 필터](modulation-and-filters.md): BBD Modulation, Phaser, Tremolo, Rotary, Envelope Filter
- [Delay 및 Reverb](delay-and-reverb.md): Digital Delay, Tape Echo, Granular, Reverb
- [튜닝 및 Pitch](tuning-and-pitch.md): Tuner, Chords, Harmony Ideas, Pitch, Resonator
- [스테레오](stereo.md): Widener, Stereo Utility, Pan
- [루프](loops.md): Looper, Loop Player
- [도구 및 재생](tools-and-playback.md): Transport, Score Viewer, Music Remote, Audio Recorder, Player, Metronome
- [유틸리티](utilities.md): Gain, Meter, A/B Switch, Matrix Convolver, IR Capture, NAM Capture, Sample Delay, Invert Phase, Mid/Side Encoder, Mid/Side Decoder

## 창

대부분의 플러그인 창은 크기를 조절할 수 있고, 작아질수록 적게 표시됩니다. 예를 들어 무대용 레이아웃에 맞출 때 쓸 수 있습니다. 많은 창이 모든 컨트롤에서, 연주할 때 쓰는 컨트롤만, 이펙트를 켜고 끄는 풋스위치만 남는 순서로 바뀝니다. 제목 막대의 초록색 버튼을 클릭하면 모두 보이는 크기가 되고, 다시 클릭하면 돌아갑니다.

![모든 컨트롤, 연주할 때 쓰는 컨트롤만, 풋스위치만 보이는 Drive 창](images/window-sizes@2x.png)

노브가 있는 창은 드래그해도 가로세로 비율이 유지됩니다. Transport, Chords, Harmony Ideas, Matrix Convolver는 한쪽 변을 드래그해 너비나 높이만 바꿀 수도 있어, 주변 창과 나란히 맞출 수 있습니다.

풋스위치(일부 플러그인에서는 전원 버튼)는 플러그인 노드의 바이패스 버튼과 같은 일을 합니다. 이펙트가 켜져 있으면 표시등이 켜집니다.

창이 어떤 크기에서든 같은 내용을 보여 주게 하려면 배경을 오른쪽 클릭하고 다음 중 하나를 고르십시오. 일부 플러그인에는 모든 항목이 있지는 않습니다.

- **Live Controls:** 연주할 때 쓰는 컨트롤과 풋스위치.
- **Custom Controls:** 직접 고른 컨트롤을 최대 여덟 개까지 풋스위치 옆에 표시합니다. 그 뒤의 + 를 클릭하면 다른 컨트롤을 고를 수 있고, 컨트롤을 오른쪽 클릭하면 옮기거나 제거할 수 있습니다.
- **Footswitch Only:** 풋스위치만.
- **Native UI:** 창 크기에 따라 바뀌는 상태로 돌아갑니다.

선택한 내용은 프리셋의 [창 레이아웃](editor.md#창-레이아웃)에 포함되어 저장됩니다.

## 개별 플러그인의 프리셋

많은 이펙트에는 Curve의 프리셋과 별개로 자체 프리셋이 있습니다. 창 위쪽의 막대에 현재 프리셋이 표시되며, 그 뒤로 설정을 바꿨으면 이름 뒤에 * 가 붙습니다.

- 이름을 클릭해 Factory Presets나 User Presets 중 하나를 고르거나, ‹ 또는 › 를 클릭해 차례로 넘기십시오.
- 같은 메뉴의 Save As...는 현재 설정을 나만의 프리셋으로 저장합니다. Save, Rename..., Delete는 불러온 프리셋을 변경합니다.
- Show User Presets in Finder는 프리셋이 보관된 폴더를 엽니다.

프리셋을 불러와도 이펙트가 켜지거나 꺼지지 않습니다. Curve 자체의 프리셋이 모든 플러그인의 설정을 저장하므로, 설정을 유지하려고 이펙트 프리셋을 저장할 필요는 없습니다.

## MIDI Learn으로 제어할 수 있는 컨트롤

각 플러그인이 제공하는 항목은 [MIDI 컨트롤](midi-control.md)을 참조하십시오.

## 제품 이름

이 가이드에 나오는 제품 이름과 회사 이름은 각 소유자의 상표입니다. Curve의 플러그인이 회로나 소리를 모델링했거나 본뜬 장비를 알려 주기 위해서만 사용합니다. Curve는 이 회사들과 제휴 관계가 없고 후원이나 보증을 받지 않으며, 어느 회사도 이 플러그인을 제공하거나 시험하거나 승인하지 않았습니다. 모델은 Curve가 직접 만든 것으로, 원래 장비와 다를 수 있습니다.
