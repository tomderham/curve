# 헤드폰 EQ 및 AutoEQ

Curve는 측정된 헤드폰 프로필로 Parametric EQ를 설정할 수 있으므로, Mac의 모든 오디오에 걸쳐 헤드폰의 주파수 응답을 보정할 수 있습니다.

## AutoEQ 헤드폰 프로필 사용

인터넷 연결이 필요합니다.

1. 편집기 배경을 오른쪽 클릭하고 Curve Plug-ins > Parametric EQ (import from AutoEQ...)를 선택합니다.
2. 검색 상자에 HD 650이나 AirPods 같은 헤드폰 모델을 입력합니다.
3. 결과를 선택하면 응답 곡선과 필터를 볼 수 있습니다.
4. Use this EQ를 클릭합니다. Curve가 해당 설정으로 Parametric EQ 노드를 만듭니다.
5. 노드를 체인에 [연결합니다](editor.md).
6. Save As Preset...을 선택하여 저장합니다.

기존 Parametric EQ 노드를 업데이트하려면 노드를 오른쪽 클릭하고 Import EQ from AutoEQ...를 선택합니다.

헤드폰 모델이 없으면 Sync Index를 클릭하여 AutoEQ 데이터베이스에 최근 추가된 항목을 확인합니다.

## 미세 조정 또는 다른 프로필 찾기

- 타깃 곡선과 사운드 특성을 조정하려면 [autoeq.app](https://autoeq.app)을 사용하여 EQ 곡선을 내보냅니다.
- 헤드폰이 목록에 없으면 크라우드소싱된 헤드폰 및 IEM 측정값이 있는 [squig.link](https://squig.link)도 이용해 볼 수 있습니다.

## EQ 파일 가져오기

Curve는 AutoEQ, Squig.link, REW의 EQ 곡선을 `.txt`, `.csv`, `.tsv`, `.eq` 파일에서 가져옵니다.

- 새 노드를 만들려면 편집기 배경을 오른쪽 클릭하고 Curve Plug-ins > Parametric EQ (import from file...)를 선택하거나, 파일을 편집기 창으로 드래그합니다.
- 기존 Parametric EQ 노드를 업데이트하려면 노드를 오른쪽 클릭하고 Import EQ from file...을 선택합니다. 파일을 해당 창으로 드래그해도 됩니다.

## EQ 직접 조정

Parametric EQ 노드를 더블 클릭하여 창을 엽니다. EQ가 그래프로 표시됩니다. 대신 Apple 자체의 창을 보려면 노드를 오른쪽 클릭하고 Plug-in Window Shows, Native UI를 차례로 선택합니다.

- 그래프는 Apple의 EQ가 계산한 EQ의 응답을 보여 주며, 켜져 있는 밴드마다 번호가 붙은 점이 있습니다.
- 점을 드래그하면 그 밴드의 주파수와 게인이 바뀝니다. 더 세밀하게 바꾸려면 Shift 키를 누른 채로 드래그합니다.
- 점 위에서 위로 스크롤하거나 스와이프하면 밴드가 좁아지고, 아래로 하면 넓어집니다. 핀치로도 바꿀 수 있습니다.
- 빈 곳을 더블 클릭하면 그곳에서 밴드가 켜집니다. 점을 더블 클릭하면 그 밴드가 꺼집니다.
- 점을 오른쪽 클릭하면 그 밴드의 필터 유형을 바꿀 수 있습니다.
- 응답 뒤에는 EQ로 들어가는 소리의 스펙트럼이 실시간으로 표시되며, 오른쪽에 dBFS 눈금이 있습니다. EQ에서 나오는 소리나 둘 다를 보거나 스펙트럼을 끄려면 그래프를 오른쪽 클릭하고 Spectrum을 선택한 다음 Output, Input and Output 또는 Off를 선택합니다. 이 선택은 프리셋과 함께 저장됩니다.
- 그래프 아래의 목록은 모든 밴드를 보여 주며, 폭을 Q와 옥타브로 함께 표시합니다. 값을 위아래로 드래그하여 바꾸거나, 더블 클릭하여 새 값을 입력합니다.

Apple의 창을 다시 보려면 창의 제목 표시줄에 있는 초록색 버튼을 클릭하거나, 그래프를 오른쪽 클릭하고 Show Native UI를 선택합니다. 초록색 버튼을 다시 클릭하면 그래프로 돌아갑니다.
