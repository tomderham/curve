# DAW에서 Curve 플러그인 사용하기

Curve의 플러그인 중 다수는 Logic Pro, Ableton Live, Cubase 같은 DAW에서 쓸 수 있도록 Audio Units 및 VST3로도 제공됩니다. 무료이며, 소리와 컨트롤과 프리셋이 모두 같은 동일한 플러그인입니다. Curve에는 이미 내장되어 있으므로 Curve에서 쓰기 위해 이 버전을 설치할 필요는 없으며, Curve의 메뉴에도 표시되지 않습니다.

## 설치하기

Apple Silicon 또는 Intel 프로세서가 탑재된 Mac과 macOS 14.2 이상이 필요합니다.

1. [Curve_FX_Installer.pkg](https://github.com/tomderham/curve/releases/latest/download/Curve_FX_Installer.pkg) 파일을 다운로드하여 엽니다. 모든 플러그인이 두 가지 포맷으로 설치됩니다. 일부를 제외하려면 설치 유형 페이지에서 사용자화 버튼을 클릭하십시오.
2. DAW를 엽니다. 이미 열려 있으면 종료한 다음 다시 엽니다. 플러그인 이름은 모두 Curve로 시작하며, 제조사는 Curve FX입니다.

Curve의 릴리스마다 같은 버전 번호의 설치 프로그램이 있습니다. 업데이트하려면 새 설치 프로그램을 실행하십시오.

제거하려면 DAW를 종료한 다음 `/Library/Audio/Plug-Ins/Components` 및 `/Library/Audio/Plug-Ins/VST3`에서 Curve로 시작하는 항목을 삭제하십시오.

## 제공되는 플러그인

- [앰프 및 캐비닛](amps-and-cabinets.md): Guitar Amp, Bass Amp, IR Loader
- [Drive 및 Saturation](drive-and-saturation.md): Drive, Saturation
- [EQ 및 다이내믹스](eq-and-dynamics.md): Graphic EQ, Exciter, Noise Gate, Compressor, De-Esser
- [Modulation 및 필터](modulation-and-filters.md): BBD Modulation, Phaser, Tremolo, Rotary, Envelope Filter
- [Delay 및 Reverb](delay-and-reverb.md): Digital Delay, Tape Echo, Granular, Reverb
- [튜닝 및 Pitch](tuning-and-pitch.md): Chords, Harmony Ideas, Pitch, Resonator
- [스테레오 (Stereo)](stereo.md): Widener
- [헤드폰 EQ 및 보정](eq-and-autoeq.md): Headphone Speaker Emulation
- [루프](loops.md): Looper

## DAW에서 다른 점

- **창**에는 항상 모든 컨트롤이 표시됩니다. 오른쪽 아래 모서리를 드래그하면 크기를 조절할 수 있습니다. 크기는 프로젝트와 함께 저장됩니다.
- **오토메이션**은 노브와 스위치에 사용할 수 있지만, 모델, 회로, 모드, 장르 선택이나 Reverb의 캐릭터에는 사용할 수 없습니다. 이 설정도 프로젝트에는 저장됩니다.
- **MIDI Learn**, 씬, 풋스위치는 Curve 고유의 기능입니다. DAW에서는 대신 DAW의 오토메이션과 컨트롤러 할당을 사용하십시오. Looper의 버튼은 오토메이션할 수 있으므로 풋 컨트롤러에 할당할 수 있습니다.
- **프리셋**은 플러그인별로 저장한 것이 Curve와 DAW에서 공유됩니다.
- **Chords**는 Curve에서처럼 소리를 몇 초 늦추며, DAW는 이에 맞춰 다른 트랙을 지연시킵니다. 녹음하거나 라이브로 연주하는 동안에는 끄십시오.
- **Harmony Ideas**는 루프를 재생하는 트랙에 넣습니다. MIDI 키보드로 코드를 전달하려면 DAW가 오디오 이펙트로 MIDI를 보낼 수 있어야 합니다.
- **Looper**는 루프를 프로젝트와 함께 저장하지 않습니다. 루프를 보관하려면 **Save as File...**을 클릭하십시오.
