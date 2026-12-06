# RenNode Studio 플러그인 헤더 가이드라인 (`# @rennode-*`)

RenNode Studio에 로컬 플러그인(`변수 및 설정 → 로컬 플러그인`)을 등록할 때, 코드 **최상단 주석 영역**에 `# @rennode-*` 지시어를 작성하면 앱이 자동으로 해석하여 다음 항목을 즉시 등록합니다.

1. **노드 목록(좌측 팔레트)**에 플러그인 전용 커스텀 노드 자동 추가 (+ 속성 편집기 입력칸 + Ren'Py 코드 자동 생성)
2. **GUI 프리셋 에디터**에 플러그인 화면 탭 및 **GUI 레이어(버튼·플러그인 화면·텍스트·이미지)** 자동 생성

모든 지시어는 `#`으로 시작하는 표준 Ren'Py 주석이므로, Ren'Py 엔진 실행 시 문법 오류를 일으키지 않습니다.

---

## 1. 빠른 시작 (최소 작성 규칙)

### A. 노드 목록에 표시되는 플러그인 (최소 1줄)
```renpy
# @rennode-node "내 플러그인 노드" emit="$ my_plugin_func()"
```

### B. 입력 필드가 있는 노드 플러그인
```renpy
# @rennode-plugin "알림 플러그인" desc="커스텀 토스트 출력"
# @rennode-node id="custom_toast" label="커스텀 알림" desc="상단 알림 문구 출력" tone="accent"
# @rennode-field key="msg" label="알림 문구" type="text" default="안녕하세요!"
# @rennode-emit $ rn_custom_toast({msg})

init python:
    def rn_custom_toast(msg):
        renpy.notify(msg)
```

### C. GUI 레이어를 자동 생성하는 플러그인
```renpy
# @rennode-plugin "호감도 HUD" desc="대화 화면 우상단에 호감도 표시"
# @rennode-gui-screen name="affection_hud" label="호감도 HUD"
# @rennode-gui-layer screen="say" name="호감도 HUD" plugin_screen="affection_hud" x="0.78" y="0.04" w="0.18" h="0.09"

screen affection_hud():
    frame:
        background "#151922CC"
        padding (12, 8)
        text "호감도: 50" size 18 color "#F3F4F6"
```

---

## 2. 상단 헤더 지시어 상세 명세

지시어는 플러그인 코드의 **가장 위쪽(첫 코드 줄 위)**에 배치하는 것을 권장합니다.  
속성은 `key="value"` 또는 `key='value'` 형식을 사용합니다.

### 2-1. `# @rennode-plugin` (플러그인 메타데이터 — 선택)
플러그인 등록 시 이름·설명을 비워두어도 헤더에서 자동으로 채워집니다.

```renpy
# @rennode-plugin "<플러그인 이름>" desc="<설명>" author="<작성자>"
```

| 속성 | 필수 | 설명 |
| :--- | :---: | :--- |
| 첫 번째 문자열 또는 `name` | 권장 | 플러그인 표시 이름 |
| `desc` (또는 `description`) | 선택 | 플러그인 한 줄 설명 |
| `author` | 선택 | 작성자 이름 (기본값 `Local`) |

---

### 2-2. `# @rennode-node` (노드 목록 자동 등록 — 노드 제공 시 필수)
이 지시어가 있으면 플러그인이 활성화된 동안 **노드 에디터 좌측 `노드 추가` 목록**에 해당 노드가 자동으로 등록됩니다. 하나의 플러그인에 여러 개의 `# @rennode-node`를 선언할 수 있습니다.

```renpy
# @rennode-node id="<고유ID>" label="<노드 목록 표시명>" desc="<부제목>" tone="<색상>" category="<그룹명>"
```
* **단축형**: `# @rennode-node "표시명" emit="$ my_func()"`

| 속성 | 필수 | 기본값 | 설명 |
| :--- | :---: | :--- | :--- |
| `id` | 권장 | `node_1`, ... | 플러그인 내 고유 노드 ID (영문/숫자/`_`) |
| `label` (또는 첫 문자열) | **필수** | 플러그인 명 | 노드 목록과 카드 제목에 표시될 이름 |
| `desc` | 선택 | 플러그인 명 | 노드 목록 항목의 보조 설명 |
| `tone` | 선택 | `accent` | 카드/아이콘 색상: `accent`(세이지), `apricot`(살구), `sky`(하늘), `rose`(로즈), `neutral`(중립) |
| `category` | 선택 | `플러그인 노드` | 노드 목록에서 묶일 카테고리 제목 |
| `emit` | 선택 | — | 1줄짜리 코드일 때 `# @rennode-emit` 대신 인라인 작성 가능 |

---

### 2-3. `# @rennode-field` (노드 속성 편집기 입력칸 정의 — 선택)
직전에 선언한 `# @rennode-node`에 사용자 입력 필드를 추가합니다. 노드를 클릭하면 우측 **노드 속성 편집** 패널에 해당 입력 UI가 자동 생성됩니다.

```renpy
# @rennode-field key="<필드키>" label="<라벨>" type="<형식>" default="<기본값>" [options="a,b,c"]
```

| `type` 값 | UI 컨트롤 | `{key}` 치환 결과 (Ren'Py 코드) |
| :--- | :--- | :--- |
| `text` *(기본)* | 한 줄 텍스트 입력 | Python 문자열 리터럴 (`"값"`, 따옴표 자동 이스케이프) |
| `number` | 숫자 입력 | 숫자 리터럴 (`10`, `0.5`) |
| `bool` | 체크박스 | `True` 또는 `False` |
| `select` | 드롭다운 (`options="a,b,c"`) | Python 문자열 리터럴 (`"a"`) |
| `code` | 고정폭 코드 입력 | 입력한 식을 그대로 삽입 (`player_hp + 10`) |

---

### 2-4. `# @rennode-emit` (노드 실행 시 생성될 Ren'Py 코드 — 노드 제공 시 권장)
노드가 배치된 순서에 도달했을 때 챕터 `.rpy` 스크립트에 삽입될 Ren'Py 코드 템플릿입니다. 여러 줄이 필요하면 `# @rennode-emit` 줄을 연속해서 작성합니다.

```renpy
# @rennode-emit call screen my_popup(message={message}, called=True)
```

**플레이스홀더 규칙:**
* `{key}` : 필드 `type`에 맞춰 자동 포맷팅 (`text`→`"..."`, `number`→숫자, `bool`→`True`/`False`, `code`→원문)
* `{key:str}` : 타입과 무관하게 항상 `"문자열"` 형태로 따옴표 처리
* `{key:raw}` : 따옴표 없이 원문 그대로 삽입 (라벨명·변수명·스크린명 등에 유용)

---

### 2-5. `# @rennode-gui-screen` (GUI 프리셋 화면 탭 등록 — 선택)
플러그인 코드 안의 `screen <이름>():`을 `GUI 프리셋` 상단 화면 탭에 원하는 한글 이름으로 등록합니다.  
(지시어를 생략해도 `screen 이름():` 구문은 자동 감지되지만, 한글 탭 이름을 지정하려면 이 지시어를 사용하세요.)

```renpy
# @rennode-gui-screen name="<Ren'Py screen 이름>" label="<GUI 탭 표시명>"
```

---

### 2-6. `# @rennode-gui-layer` (GUI 레이어 자동 생성 — GUI 배치 제공 시 필수)
플러그인을 등록(또는 재활성화)하는 순간, 프로젝트의 모든 `GUI 프리셋`의 지정 화면에 레이어를 자동으로 생성합니다.  
* 이미 생성된 레이어는 중복 추가되지 않으며, 사용자가 GUI 프리셋에서 옮긴 위치/크기를 덮어쓰지 않습니다.
* 플러그인을 삭제하면 자동 생성된 레이어도 함께 정리됩니다.

```renpy
# @rennode-gui-layer screen="<대상화면>" name="<레이어 이름>" kind="<종류>" x="0.82" y="0.04" w="0.14" h="0.06" ...
```

| 속성 | 필수 | 기본값 | 설명 |
| :--- | :---: | :--- | :--- |
| `screen` | 권장 | `say` | 배치될 화면 ID: `title`(타이틀), `say`(대화), `history`(기록), `save`(저장), `load`(불러오기), `preferences`(설정), `plugin:<스크린명>` |
| `name` (또는 첫 문자열) | **필수** | `플러그인 레이어` | GUI 프리셋 `GUI 에셋` 목록에 표시될 이름 |
| `kind` | 권장 | `plugin` 또는 `button`/`text` | `button`(클릭 버튼), `plugin`(커스텀 screen 끼워넣기), `text`(텍스트), `image`(이미지) |
| `x`, `y`, `w`, `h` | 선택 | `0.05, 0.05, 0.24, 0.12` | 화면 비율 정규화 좌표 (`0.0` ~ `1.0`) |
| `visible` | 선택 | `true` | 초기 표시 여부 (`true` / `false`) |
| `plugin_screen` | `kind="plugin"` 시 필수 | — | 끼워 넣을 Ren'Py `screen` 이름 (`use <이름>`) |
| `text` | `button`/`text` 시 권장 | `name`과 동일 | 버튼 또는 텍스트에 표시할 문구 |
| `action` | `button` 시 권장 | `show_screen` | 버튼 동작 (`show_screen`, `jump`, `url`, `start`, `save`, `load`, `preferences`, `history`, `return` 등) |
| `action_arg` | `show_screen`/`jump`/`url` 시 필수 | `plugin_screen` | 열고자 하는 `screen` 이름, 이동할 라벨, 또는 URL |
| `color`, `hover_color`, `text_size` | 선택 | `#ffffff`, `#ffffff`, `22` | 텍스트/버튼 글자 색상·호버 색상·크기(px) |

---

## 3. 실전 통합 예시: GUI 버튼 + 팝업 화면 + 노드 동시 제공 플러그인

* **GUI 편집(`GUI 프리셋 → 대화`)**: 우측 상단에 **`테스트 팝업 버튼`** 레이어가 자동 생성됩니다. 클릭하면 **`테스트용 플러그인입니다`** 문구와 **`닫기`** 버튼이 있는 팝업이 열립니다.
* **노드 에디터(`노드 추가 → 플러그인 노드`)**: **`테스트 플러그인 팝업`** 노드가 자동 등록됩니다. 시나리오 흐름에 배치하면 해당 노드 순서에서 동일한 팝업이 열리고, `닫기`를 누르면 다음 노드로 진행됩니다.

*(이 파일은 `examples/test_popup_plugin.rpy`에도 저장되어 있으며, 앱 내 `변수 및 설정 → 로컬 플러그인 → 예시 플러그인 불러오기` 버튼으로 바로 넣을 수 있습니다.)*

```renpy
# @rennode-plugin "테스트 팝업 플러그인" desc="GUI 버튼 또는 노드 실행 시 테스트 팝업을 표시합니다"
# @rennode-node id="test_popup" label="테스트 플러그인 팝업" desc="테스트용 팝업 화면 표시" tone="accent"
# @rennode-field key="message" label="표시 문구" type="text" default="테스트용 플러그인입니다"
# @rennode-emit call screen rn_test_plugin_popup(message={message}, called=True)
# @rennode-gui-screen name="rn_test_plugin_popup" label="테스트 팝업 화면"
# @rennode-gui-layer screen="say" name="테스트 팝업 버튼" kind="button" text="테스트 팝업" action="show_screen" action_arg="rn_test_plugin_popup" x="0.82" y="0.04" w="0.14" h="0.06" color="#E5E7EB" hover_color="#87C8A7" text_size="22"

screen rn_test_plugin_popup(message="테스트용 플러그인입니다", called=False):
    modal True
    zorder 200

    add Solid("#00000088")

    frame:
        align (0.5, 0.5)
        xsize 520
        padding (32, 28)
        background "#151922F2"

        vbox:
            spacing 22
            xalign 0.5

            text message:
                xalign 0.5
                size 26
                color "#F3F4F6"

            textbutton "닫기":
                xalign 0.5
                padding (28, 10)
                background "#87C8A7"
                hover_background "#9ED7BA"
                text_color "#090C10"
                text_size 20
                action (Return() if called else Hide("rn_test_plugin_popup"))
```

### 팝업 `닫기` 버튼 구현 팁 (`called` 플래그)
* GUI 버튼(`action="show_screen"`)으로 열었을 때는 `Show("...")`로 표시되므로 **`Hide("스크린명")`**으로 닫아야 현재 대사가 실수로 넘어가지 않습니다.
* 노드(`call screen ...`)로 열었을 때는 **`Return()`**으로 닫아야 다음 노드로 자연스럽게 이어집니다.
* 위 예시처럼 `called=False` 인자를 두고 `action (Return() if called else Hide("rn_test_plugin_popup"))`로 분기하면 두 방식 모두 완벽하게 동작합니다.

---

## 4. 앱 내 실시간 미리보기 / 플레이테스트 지원 `screen` 문법

RenNode Studio는 내장 Direct2D 렌더러로 플러그인의 `screen`을 **GUI 프리셋 / 스테이지 미리보기 / 플레이테스트**에서 바로 렌더링합니다. 아래 표준 문법을 사용하면 빌드 전에도 실제 게임과 거의 동일한 화면과 버튼 클릭 동작을 바로 확인할 수 있습니다.

* **지원 위젯**: `modal True`, `add Solid("#RRGGBBAA")` / `add "이미지경로"`, `frame`, `window`, `fixed`, `vbox`, `hbox`, `text`, `textbutton`
* **지원 속성**: `align`, `xalign`, `yalign`, `pos`, `xsize`, `ysize`, `xysize`, `padding`, `xpadding`, `ypadding`, `spacing`, `background`, `hover_background`, `size` / `text_size`, `color` / `text_color`, `hover_color` / `text_hover_color`, `action`
* **플레이테스트 연동 실행문**: `call screen <이름>(...)` (닫을 때까지 대기), `show screen <이름>(...)` (오버레이 유지)
* **지원 버튼 액션**: `Return()`, `Hide("...")`, `Show("...")`, `Notify("...")`, `Jump("...")`, 조건식 `A if called else B`

---

## 5. 체크리스트
- [ ] 모든 지시어가 `# @rennode-...` 형식으로 작성되었는가?
- [ ] 노드 제공 시 `# @rennode-node`와 `# @rennode-emit`이 짝을 이루는가?
- [ ] `# @rennode-field`의 `key`가 `# @rennode-emit` 안의 `{key}`와 정확히 일치하는가?
- [ ] GUI 레이어의 `action_arg` / `plugin_screen` 이름이 실제 `screen <이름>():` 정의와 일치하는가?
- [ ] `변수 및 설정 → 로컬 플러그인` 입력창 하단에 **`헤더 자동 인식됨: 노드 N개 · GUI 레이어 M개`** 안내가 정상 표시되는가?
