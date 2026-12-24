# Curve Plug-ins

Curve에는 다음 플러그인이 포함되어 있습니다. 프리셋에 플러그인을 추가하려면 편집기 배경을 오른쪽 클릭하고 Curve Plug-ins를 선택합니다. 메뉴에서는 제목별로 묶여 있으며, 도구가 맨 앞에 있습니다.

편집기가 열려 있든 없든, 플러그인 창의 컨트롤에 포인터를 올리면 그 기능이 표시됩니다.

Meter, Tuner, Audio Recorder, Looper, Player, Metronome, Music Remote의 창을 무대용 레이아웃에 맞추는 등의 이유로 작게 줄이면, 연주에 쓰는 컨트롤은 남기고 작아질수록 옵션을 생략합니다. 창을 키우면 다시 나타납니다.


Graphic EQ, Exciter, Gain, Volume, Compressor, Clipper, Pan, Stereo Utility, Widener, Sample Delay, Headphone Crossfeed, Headphone Speaker Emulation, IR Loader, NAM Loader, Noise Gate, A/B Switch와 이펙트(BBD Modulation, Digital Delay, Drive, Envelope Filter, Phaser, Pitch, Reverb, Resonator, Saturation, Tape Echo, Tremolo)의 창은 크기를 바꿀 수 있고, 컨트롤도 그에 맞춰 커지거나 작아집니다. 풋스위치가 있는 창은 충분히 작게 줄이면 풋스위치만 표시되므로, 예를 들어 무대용 레이아웃에서 켜고 끌 수 있습니다. 창의 제목 막대에는 Rodent 같은 모델 이름이 표시되며, 잠긴 창의 제목 막대가 아무것도 표시하지 않도록(Nothing) 설정된 경우에는 이름이 풋스위치 위나 Live Controls 또는 Custom Controls 위에 표시됩니다. Compressor, Graphic EQ, NAM Loader, Noise Gate, Volume과 이펙트는 그 전에 먼저 페달 본래의 노브처럼 연주에 쓰는 컨트롤만 표시합니다. A/B Switch, Sample Delay, Gain, Pan, Stereo Utility에는 풋스위치가 없으며, 컨트롤을 읽을 수 있는 크기까지만 작아집니다.

제목 막대의 초록색 버튼을 누르면 이 창들은 모든 컨트롤이 보이는 크기가 되고, 다시 누르면 이전 크기로 돌아갑니다.

창이 크기와 관계없이 항상 같은 것을 표시하게 하려면, 창의 배경이나 풋스위치를 오른쪽 클릭하거나 노드 메뉴의 Plug-in Window Shows를 사용해 Live Controls(연주에 쓰는 컨트롤과 풋스위치), Custom Controls(직접 고른 컨트롤) 또는 Footswitch Only를 선택합니다. Native UI를 선택하면 다시 창 크기에 따라 바뀝니다. Clipper, Exciter, Headphone Crossfeed, Headphone Speaker Emulation, IR Loader, Widener에는 Live Controls가 없습니다. Clipper, Headphone Crossfeed, Headphone Speaker Emulation에는 풋스위치 대신 전원 버튼이 있어, 메뉴에 Power Button Only가 표시됩니다. Gain, Pan, Stereo Utility, Sample Delay, A/B Switch에도 전원 버튼이 있으며, 어떤 크기에서도 모든 컨트롤을 표시합니다. A/B Switch는 작게 줄이면 선택을 차례로 넘기는 버튼 하나만 표시합니다. 초록색 버튼은 이때도 모든 컨트롤을 표시하고, 다시 누르면 창을 이전 상태로 되돌립니다. 이 선택은 창 레이아웃의 일부로 저장됩니다. Curve의 이펙트를 플러그인으로 쓰는 다른 앱에서는 창을 닫을 때까지 유지되며, Custom Controls는 없습니다.

Custom Controls는 직접 고른 컨트롤을 최대 8개까지 풋스위치 옆에 표시합니다. 처음에는 연주에 쓰는 컨트롤이 표시됩니다. 다른 컨트롤을 고르려면 뒤에 있는 +를 클릭하고, 옮기거나 제거하려면 [다른 플러그인](editor.md)처럼 컨트롤을 오른쪽 클릭합니다. 현재 모델이 사용하지 않는 컨트롤은 흐리게 표시되며 자리는 그대로입니다. IR Loader에서는 Next IR과 Previous IR을, NAM Loader에서는 Next Model과 Previous Model을 넣을 수 있습니다.

대부분의 이펙트 창은 장비의 앞면처럼 배치되어 있습니다. 주요 컨트롤은 패널 위에, 세부 컨트롤과 Curve에서 추가한 컨트롤은 그 아래에 있습니다. 패널의 창은 현재 설정에서 이펙트가 하는 일을 보여 주며, 이펙트가 직접 계산하고 설정을 바꾸면 다시 그려지지만 연주에 따라 움직이지는 않습니다. BBD Modulation과 Phaser는 스윕(Analog Delay는 반복음)을, Envelope Filter는 필터가 두 번 퉁긴 음을 어떻게 따라가는지를, Compressor는 그 두 음의 입력과 출력을, Tremolo는 시간에 따른 레벨을, Saturation과 Drive는 사인파의 입력과 출력을, Tape Echo는 테이프와 Mode가 고른 헤드를, Reverb와 Digital Delay는 짧은 노이즈 버스트 뒤에 이어지는 소리를, Exciter는 Tune 주파수의 음과 거기에 더하는 배음을, Resonator는 핑크 노이즈 속에서 울리는 화음을, Graphic EQ는 주파수 응답을, Headphone Crossfeed는 한쪽 소리가 각 귀에 얼마나 도달하는지를, Headphone Speaker Emulation은 스피커 소리 뒤에 이어지는 방의 울림을, Widener는 Double의 음이나 Micro-Pitch의 복사본이 드라이 소리에 대해 어디에 놓이는지(빠르거나 늦게, 높거나 낮게, 소리가 클수록 크게)를, Spread와 Width에서는 중앙과 양옆의 레벨을, IR Loader는 시간에 따른 IR의 레벨 또는 캐비닛의 주파수 응답을, Pitch는 연주한 음 옆에 각 보이스의 음높이와 레벨을 보여 줍니다(Bend에서는 페달을 뒤꿈치에서 발끝까지 갔다가 되돌릴 때, 또는 Hold를 눌렀다 놓을 때 시간에 따른 음높이). Noise Gate의 창은 실시간 미터이며, Tremolo의 현재 속도 같은 실시간 표시도 창 안에 나옵니다.

이 창들 대부분은 위쪽에 막대가 있습니다. 오른쪽 끝의 ? 를 클릭하면 이 가이드에서 해당 플러그인을 다루는 부분이 열립니다. 프리셋이 있는 이펙트(BBD Modulation, Compressor, Digital Delay, Drive, Envelope Filter, Exciter, Graphic EQ, Noise Gate, Phaser, Pitch, Resonator, Reverb, Saturation, Tape Echo, Tremolo, Volume, Widener)는 그곳에 현재 프리셋 이름도 표시합니다. 이름을 클릭해 Factory Presets 중 하나나 User Presets 중 하나를 불러오거나, ‹ 또는 › 를 클릭해 차례로 넘길 수 있습니다. 이름 뒤의 * 는 프리셋을 불러온 뒤 설정이 바뀌었다는 뜻입니다.

같은 메뉴에서 Save As... 는 현재 설정을 나만의 프리셋으로 저장하고, Save, Rename..., Delete 는 불러온 프리셋을 바꿉니다. 내 프리셋은 ~/Library/Audio/Presets/Curve 안의 이펙트별 폴더에 보관되며, Show User Presets in Finder 로 그 폴더를 열 수 있습니다. 프리셋을 불러와도 Bypass 는 그대로이고, 설정하기보다 연주 중에 조작하는 컨트롤(예: Reverb 의 Freeze)도 그대로입니다. Curve 프리셋은 각 플러그인의 설정을, 그 설정을 가져온 프리셋의 이름과 함께 저장합니다. 창을 충분히 작게 줄이면 막대가 사라집니다.

## 플러그인 찾기

- [도구 및 재생](tools-and-playback.md): Transport, Score Viewer, Music Remote, Audio Recorder, Looper, Player, Loop Player, Metronome
- [EQ 및 다이내믹스](eq-and-dynamics.md): Parametric EQ, Graphic EQ, Exciter, Gain, Volume, Noise Gate, Compressor, Clipper, Meter
- [앰프, 헤드폰 및 스테레오](amps-headphones-stereo.md): IR Loader, NAM Loader, Headphone Crossfeed, Headphone Speaker Emulation, Pan, Stereo Utility, Widener, Mid/Side Encoder, Mid/Side Decoder, Sample Delay, Invert Phase, A/B Switch
- [튜닝 및 Pitch](tuning-and-pitch.md): Tuner, Chords, Pitch, Resonator
- [Drive 및 Saturation](drive-and-saturation.md): Drive, Saturation
- [Modulation 및 필터](modulation-and-filters.md): BBD Modulation, Phaser, Tremolo, Envelope Filter
- [Delay 및 Reverb](delay-and-reverb.md): Digital Delay, Tape Echo, Reverb

## MIDI Learn으로 제어할 수 있는 컨트롤

각 플러그인이 제공하는 항목은 [MIDI 컨트롤](midi-control.md)을 참조하십시오.
