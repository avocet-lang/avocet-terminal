# avocet-terminal

Avocet 언어 환경에서 Windows와 Linux를 모두 지원하는 크로스 플랫폼 고급 터미널 입출력(Terminal I/O) 및 고수준 TUI(Terminal User Interface) 프레임워크 라이브러리

[![License: Apache 2.0](https://img.shields.io/badge/License-Apache_2.0-blue.svg)](https://www.apache.org/licenses/LICENSE-2.0)

> 본 프로젝트는 [Avocet 언어 명세](docs/avocet-spec.md)를 기반으로 설계·개발됩니다.  
> 전체 API 사용법과 레퍼런스는 [API 사용자 설명서](docs/api-guide.md)를 참고하세요.

---

## 1. 프로젝트 목적 (Purpose)

Avocet 표준 라이브러리(`std.io`)는 기본적인 표준 입출력(`print`, `println`, `eprint`, `read_line`) 기능을 제공합니다. 그러나 대화형 CLI 도구, 터미널 대시보드, 텍스트 편집기, 시스템 모니터와 같은 풍부한 콘솔 애플리케이션을 개발하려면 원시(Raw) 터미널 제어, 정밀한 커서·화면 조작, 색상과 텍스트 스타일, 키보드·마우스 이벤트 처리, 클립보드 연동, 그리고 이를 조합할 수 있는 고수준 UI 프레임워크가 필요합니다.

`avocet-terminal`은 다음 목표를 달성하기 위해 개발됩니다.

1. **크로스 플랫폼 일관성**: Windows와 Linux의 서로 다른 콘솔/터미널 인터페이스를 추상화하여, 동일한 Avocet 코드로 양쪽 운영체제에서 일관되게 동작하는 API를 제공합니다.
2. **저수준 제어부터 고수준 TUI까지 계층적 지원**: 단일 명령으로 터미널 색상이나 커서를 제어하는 경량 사용 사례부터, 더블 버퍼링·레이아웃·위젯·상태 관리를 갖춘 완성형 TUI 애플리케이션까지 단계적으로 확장 가능한 구조를 제공합니다.
3. **Avocet 네이티브 설계**: 가비지 컬렉터나 명시적 라이프타임 없이도 안전한 Avocet의 **MVS(Mutable Value Semantics) + Perceus** 메모리 모델, **`defer` 기반 결정적 리소스 복원**, **`Result`/`?` 기반 명시적 에러 처리**, **계약(`requires`/`invariant`)**, **Zero-Cost C FFI**, **구조적 동시성(`task.scope`)** 을 적극 활용합니다.

---

## 2. 지원 환경 (Supported Platforms)

| 플랫폼 | 기반 기술 및 백엔드 전략 |
| :--- | :--- |
| **Linux** | POSIX `termios`(Raw/Cooked 모드), `ioctl`(`TIOCGWINSZ`), `SIGWINCH` 리사이즈 감지, ANSI/VT100 · xterm-256color · 24-bit TrueColor 이스케이프 시퀀스, SGR 마우스 프로토콜, Bracketed Paste, 클립보드(OSC 52 및 Wayland/X11 연동) |
| **Windows** | Win32 Console API(`GetStdHandle`, `SetConsoleMode`, `ENABLE_VIRTUAL_TERMINAL_PROCESSING`, `ReadConsoleInputW`, `GetConsoleScreenBufferInfo`), UTF-16 ↔ UTF-8 변환, Windows Terminal 및 레거시 콘솔 호스트 지원, Win32 Clipboard API 및 OSC 52 |

- 플랫폼별 네이티브 바인딩은 `Avocet.toml`의 `[native]` 타겟 설정과 Avocet의 C FFI(`use c`, `ffi { ... }`)를 통해 외부 `ncurses` 런타임 의존성 없이 경량으로 구성하는 것을 지향합니다.

---

## 3. 프로젝트 범위 (Scope)

`avocet-terminal`은 저수준 터미널 추상화 계층에서 고수준 TUI 프레임워크 계층까지 다음 4개 영역을 포함합니다.

### 3.1. 저수준 터미널 제어 및 세션 관리 (Terminal Core)

- **터미널 모드 전환**: Raw 모드 / Cooked 모드 전환 및 비정상 종료·조기 반환 시에도 `defer`를 통한 자동 상태 복원
- **화면 버퍼 전환**: 대체 화면 버퍼(Alternate Screen Buffer) 진입 및 복귀
- **터미널 크기 및 기능 조회**: 현재 열·행 크기(`cols`, `rows`) 조회, TTY 여부 판별, 지원 색상 깊이(16색 / 256색 / TrueColor) 탐지
- **출력 버퍼링**: 프레임 단위 배치 출력 및 명시적 `flush()` 제어

### 3.2. 텍스트 입출력, 커서, 화면 및 스타일 제어 (Output, Cursor & Styling)

- **텍스트 입출력**: UTF-8 안전 출력, 유니코드 문자 표시 폭(CJK 전각/반각, 결합 문자 등) 계산, 영역 클리핑 및 줄바꿈
- **커서 제어**:
  - 절대 좌표 이동(`move_to`) 및 상대 이동(상·하·좌·우)
  - 현재 커서 위치 조회, 위치 저장/복원
  - 커서 표시(`show`) 및 숨기기(`hide`)
  - 커서 모양 설정(Block, Bar, Underline, 깜빡임 여부)
- **화면 지우기 및 스크롤**:
  - 전체 화면 지우기, 커서 이전/이후 지우기, 현재 줄(전체/좌/우) 지우기
  - 스크롤 영역 지정 및 상·하 스크롤
- **색상 및 텍스트 스타일**:
  - **글자색(Foreground) / 배경색(Background)**: 기본 16색(ANSI), 256색 팔레트 인덱스, 24-bit TrueColor RGB, 터미널 기본색 복원
  - **텍스트 스타일(Attributes)**: Bold(굵게), Dim(흐리게), Italic(기울임), Underline(밑줄), Blink(깜빡임), Reverse(반전), Hidden(숨김), Strikethrough(취소선) 및 스타일 조합/초기화

### 3.3. 입력 이벤트 및 클립보드 제어 (Events & Clipboard)

- **키보드 이벤트**:
  - 일반 문자 입력(UTF-8, IME 조합 문자 포함)
  - 특수 키(`Enter`, `Tab`, `BackTab`, `Esc`, `Backspace`, `Delete`, `Insert`, `Home`, `End`, `PageUp`, `PageDown`, 방향키, `F1`~`F12`, Lock/시스템 키)
  - 수식 키 조합(`Ctrl`, `Alt`, `Shift`, `Meta`), 좌/우 수식 키 구분(`ModifierSide` / 단독 `ModifierKey` 이벤트 — Windows `ReadConsoleInputW` 및 Linux Kitty Keyboard Protocol 지원 터미널에서 제공, 미지원 터미널은 `Unknown` 폴백) 및 키 반복/릴리스 구분
- **마우스 이벤트**:
  - 버튼 누름/뗌(좌·중·우), 드래그, 커서 이동(Hover), 휠 스크롤(상·하·좌·우)
  - 이벤트 발생 셀 좌표(`col`, `row`) 및 동시 입력된 수식 키 정보
- **터미널 시스템 이벤트**:
  - 창 크기 변경(`Resize(cols, rows)`)
  - 터미널 포커스 획득/상실(`FocusGained` / `FocusLost`)
  - Bracketed Paste(`Paste(str)`)
- **동기·비동기 이벤트 루프**:
  - 블로킹 읽기(`read_event`), 타임아웃 기반 폴링(`poll_event(timeout)`)
  - Avocet `async` / `task.scope`와 통합되는 비동기 이벤트 수신 및 취소(cancellation) 지원
- **클립보드 제어**:
  - 시스템 클립보드 텍스트 읽기(`get_text`) 및 쓰기(`set_text`)
  - Windows(Win32 Clipboard API), Linux(Wayland/X11 백엔드), 원격/SSH 터미널(OSC 52) 지원

### 3.4. 고수준 TUI 프레임워크 (High-level TUI Framework)

- **더블 버퍼링 및 차분 렌더링(Cell Buffer & Diff Renderer)**:
  - 셀 단위 가상 화면 버퍼 관리
  - 이전 프레임과 현재 프레임의 차이(diff)만 출력하여 깜빡임 방지 및 I/O 최소화
- **레이아웃 엔진(Layout Engine)**:
  - `Rect` 영역 기반의 수직(`Column`) / 수평(`Row`) 분할
  - 고정 길이, 비율(%), 최소/최대 제약, 가변 영역(Fill), 여백(Margin) 및 안쪽 여백(Padding) 계산
- **애플리케이션 런타임 및 상태 관리**:
  - Avocet의 MVS(복사-온-라이트 값 의미론)와 일급 함수(`fn(State, Msg) -> State`)를 활용한 **단방향 상태 갱신(MVU / Elm 스타일)** 아키텍처
  - 필요 시 직접 프레임 버퍼를 그리는 **즉시 모드(Immediate Mode)** 렌더링 병행 지원
- **기본 위젯(Widgets) 세트**:
  - 컨테이너: `Block`(테두리, 제목, 패딩), `Modal` / `Popup`
  - 표시 위젯: `Text`, `Paragraph`(정렬, 줄바꿈, 스크롤), `List`, `Table`, `Tabs`, `Gauge` / `ProgressBar`
  - 입력 위젯: `TextInput`(편집, 커서 이동, 선택, 클립보드 복사/붙여넣기), `Button`, `Checkbox`
- **포커스 및 이벤트 라우팅**:
  - 위젯 간 포커스 탐색(`Tab` / `Shift+Tab`), 마우스 좌표 히트 테스트 및 이벤트 전달

---

## 4. 범위 외 항목 (Out of Scope)

프로젝트의 초점을 명확히 유지하기 위해 다음 항목은 핵심 범위에서 제외합니다.

- **네이티브 GUI 창 렌더링**: Win32 GUI, GTK, Qt, Vulkan/DirectX 등 터미널 외부 그래픽 윈도우 생성
- **터미널 에뮬레이터 자체 구현**: PTY 호스팅이나 터미널 에뮬레이터 앱 개발이 아닌, 터미널 위에서 동작하는 클라이언트 라이브러리 제공
- **픽셀 기반 그래픽 프로토콜(초기 범위 외)**: Sixel, Kitty Graphics Protocol, iTerm2 인라인 이미지 등은 초기 핵심 마일스톤에서 제외하며, 향후 선택적 확장으로 검토
- **WebAssembly(`wasm32-wasip2`) 네이티브 TTY 제어**: OS 네이티브 터미널(Linux/Windows)을 주 대상으로 하며, WASI 타겟은 네이티브 콘솔 제어 범위 외

---

## 5. Avocet 언어 설계 원칙 반영

`avocet-terminal`은 [Avocet 언어 명세](docs/avocet-spec.md)의 관용구와 제약 사항을 준수하여 설계합니다.

- **안전한 터미널 복원 (`defer`)**: 예외가 없는 언어 환경에서 `?` 에러 전파나 조기 `return`이 발생하더라도 `defer`를 통해 Raw 모드 해제, 대체 화면 종료, 마우스 캡처 해제, 커서 표시 복원이 항상 보장되도록 설계합니다.
- **명시적 에러 모델 (`Result<T, TerminalError>`)**: TTY 부재, 권한 부족, 인코딩 오류, 클립보드 접근 실패 등 모든 실패 가능 연산은 `Result`와 소진형 `match`로 처리합니다.
- **계약 기반 불변식 (`requires`, `invariant`)**: `Rect`, `Size`, 셀 버퍼 인덱스, 색상 값 등 핵심 타입에 불변식과 사전 조건을 명시하여 잘못된 화면 좌표 접근을 방지합니다.
- **Zero-Cost C FFI 및 경량 플랫폼 심(Shim)**: C 헤더 직접 투영(`use c`)과 `ffi { ... }` 블록을 사용하되, 현재 Avocet C FFI 코드젠 제약(가변 인자 함수, 값 전달 C 구조체, Avocet 리스트 직접 전달 미지원)에 해당하는 OS API(`ioctl`, Win32 `COORD` 등)는 최소한의 플랫폼 C 심으로 안전하게 감쌉니다.
- **구조적 동시성 (`task.scope`)**: 입력 대기, 타이머 틱(Tick), 백그라운드 비동기 작업을 `task.scope` 내에서 실행하여 고아 태스크 없이 깔끔한 종료와 취소를 보장합니다.

---

## 6. 목표 API 미리보기 (Planned API Preview)

> 아래 코드는 설계 방향을 설명하기 위한 **목표 API 초안**이며, 구현 과정에서 세부 시그니처가 변경될 수 있습니다.

### 6.1. 저수준 터미널 제어

```avocet
use avocet_terminal.cursor as cursor
use avocet_terminal.error as error
use avocet_terminal.event as event
use avocet_terminal.style as style
use avocet_terminal.terminal as terminal

fn run_demo() -> Result<(), error.TerminalError> {
    let mut term = terminal.enter_raw()?
    defer terminal.restore(term)

    terminal.enter_alternate_screen(term)?
    cursor.hide(term)?
    terminal.enable_mouse(term)?

    let sz = terminal.size(term)?
    terminal.clear(term, terminal.ClearMode.All)?
    cursor.move_to(term, 2, 1)?
    terminal.write_styled(
        term,
        "avocet-terminal ({sz.cols}x{sz.rows}) — 'q' 또는 Esc로 종료",
        style.bold(style.bg(style.fg(style.default_style(), style.Color.Rgb(80, 220, 160)), style.Color.Black))
    )?
    terminal.flush(term)?

    let mut running = true
    while running {
        match event.read(term)? {
            event.Event.Key(key) => {
                match key.code {
                    event.KeyCode.Char("q") => running = false
                    event.KeyCode.Esc => running = false
                    _ => {}
                }
            }
            event.Event.Mouse(mouse) => {
                cursor.move_to_pos(term, mouse.position)?
                terminal.write_text(term, "*")?
                terminal.flush(term)?
            }
            event.Event.Resize(sz) => {
                cursor.move_to(term, 0, 0)?
                terminal.write_text(term, "Resized: {sz.cols}x{sz.rows}")?
                terminal.flush(term)?
            }
            _ => {}
        }
    }

    return Ok(())
}

pub fn main() -> i32 {
    match run_demo() {
        Ok(_) => return 0
        Err(err) => {
            std.io.eprintln("terminal error: {err}")
            return 1
        }
    }
}
```

### 6.2. 고수준 TUI 프레임워크 (MVU 스타일)

```avocet
use avocet_terminal.tui.app as app
use avocet_terminal.tui.widget as ui

struct State {
    count: i64 = 0
}

enum Msg {
    Inc
    Dec
    Quit
}

fn update(state: State, msg: Msg) -> app.Transition<State> {
    match msg {
        Msg.Inc => return app.Transition.Continue(State { count: state.count + 1 })
        Msg.Dec => return app.Transition.Continue(State { count: state.count - 1 })
        Msg.Quit => return app.Transition.Exit(state)
    }
}

fn view(state: State) -> ui.Node<Msg> {
    return ui.block(
        "Counter",
        ui.column([
            ui.text("Count: {state.count}"),
            ui.row([
                ui.button(" - ", Msg.Dec),
                ui.button(" + ", Msg.Inc),
                ui.button(" Quit ", Msg.Quit)
            ])
        ])
    )
}
```

---

## 7. 예정 모듈 구조 (Planned Architecture)

공개 서브모듈은 `Avocet.toml`의 `[package].exports`를 통해 노출할 예정입니다.

```text
avocet-terminal/
├── Avocet.toml              # 패키지 매니페스트 및 [native] 플랫폼 C 설정
├── LICENSE                  # Apache License 2.0 전문
├── README.md                # 프로젝트 목적 및 범위 문서
├── docs/
│   └── avocet-spec.md       # Avocet 언어 명세
├── native/
│   ├── avocet_terminal_native.h  # 크로스 플랫폼 C 심 헤더
│   ├── avocet_terminal_native.c  # Linux(POSIX) / Windows(Win32) 네이티브 구현
│   ├── build.sh             # Linux 공유 라이브러리 빌드 스크립트
│   └── build.bat            # Windows DLL 빌드 스크립트
└── src/
    ├── lib.avo              # 패키지 진입점 및 핵심 타입 재노출
    ├── error.avo            # TerminalError 및 결과 타입 정의
    ├── geometry.avo         # Position, Size, Rect, Padding, Margin, Alignment
    ├── style.avo            # Color, Modifiers, Style, StyledText
    ├── cursor.avo           # 커서 제어 및 모양 정의
    ├── terminal.avo         # Terminal 세션, 화면 제어, 크기 조회
    ├── event.avo            # KeyEvent, MouseEvent, Resize/Paste 이벤트 모델
    ├── clipboard.avo        # 크로스 플랫폼 클립보드 인터페이스
    ├── backend/
    │   ├── native.avo       # C FFI 래퍼 계층
    │   ├── linux.avo        # POSIX termios / ioctl / ANSI / X11·Wayland·OSC 52
    │   └── windows.avo      # Win32 Console API / VT 처리 / Win32 Clipboard
    └── tui/
        ├── buffer.avo       # Cell, Buffer, Diff Renderer
        ├── layout.avo       # Direction, Constraint, Layout 솔버
        ├── widget.avo       # 기본 위젯 모델 및 Node<Msg> 빌더
        └── app.avo          # 고수준 TUI 이벤트 루프 및 MVU 런타임
```

---

## 8. 개발 로드맵 (Roadmap)

- **Phase 1 — 플랫폼 추상화 및 기본 터미널 I/O**
  - Linux/Windows 네이티브 백엔드 계층 및 C 심 구성
  - Raw 모드 전환, 자동 복원(`defer`), 대체 화면, 커서 제어, 화면 지우기, 터미널 크기 조회
  - 16색 / 256색 / TrueColor 및 텍스트 스타일 출력
- **Phase 2 — 입력 이벤트 및 클립보드**
  - 키보드·마우스·리사이즈·포커스·Bracketed Paste 이벤트 파싱 및 통합 모델
  - 동기 폴링 및 `async` / `task.scope` 비동기 이벤트 스트림
  - Windows / Linux / OSC 52 클립보드 읽기·쓰기
- **Phase 3 — 버퍼링 및 레이아웃 엔진**
  - 유니코드 표시 폭 계산(CJK/결합 문자 포함)
  - 셀 기반 더블 버퍼링 및 차분 렌더러
  - 제약 조건 기반 `Rect` 레이아웃 엔진
- **Phase 4 — 고수준 TUI 프레임워크 및 위젯**
  - MVU 런타임 및 포커스/이벤트 라우팅
  - 기본 위젯 세트(`Block`, `Paragraph`, `List`, `Table`, `TextInput`, `Gauge`, `Tabs`, `Modal`)
  - Linux 및 Windows 크로스 플랫폼 검증 테스트 및 예제 애플리케이션

---

## 9. 빌드 및 테스트 (Development)

먼저 플랫폼에 맞는 네이티브 C 심 라이브러리를 빌드한 뒤 Avocet CLI를 실행합니다.

```bash
# Linux
./native/build.sh

# Windows (MSVC 또는 MinGW)
native\build.bat
```

```bash
avocet check          # 타입 및 계약 검사
avocet test           # 인라인 단위 테스트 실행
avocet build          # 디버그 빌드 (Cranelift AOT)
avocet build --release # 릴리즈 빌드 (MLIR + LLVM -O3)
avocet fmt src        # 코드 포매팅
avocet doc            # 공개 API 문서 생성
```

---

## 10. 라이선스 (License)

이 프로젝트는 **Apache License, Version 2.0**을 따릅니다.

```text
Copyright 2026 avocet-terminal contributors

Licensed under the Apache License, Version 2.0 (the "License");
you may not use this file except in compliance with the License.
You may obtain a copy of the License at

    http://www.apache.org/licenses/LICENSE-2.0

Unless required by applicable law or agreed to in writing, software
distributed under the License is distributed on an "AS IS" BASIS,
WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
See the License for the specific language governing permissions and
limitations under the License.
```

---

## 11. 현재 제약 사항 및 미구현·미검증 항목 (Known Limitations & Unverified Scope)

### 11.1. Avocet 컴파일러 제약으로 미구현(`extern` 유지)된 항목

임시 플레이스홀더 구현을 도입하지 않고, 현재 Avocet 네이티브 컴파일러(`E4017`) 제약에 걸리는 API는 `pub extern` 선언으로 유지했습니다.

- **비동기 이벤트 및 비동기 앱 러너** (`event.poll_async`, `event.read_async`, `tui.app.run_async`, `tui.app.run_immediate_async`)
  - **원인**: 현재 Avocet 네이티브 async poll frame 로워링이 `mut` 파라미터, `Result<Option<T>, E>` 반환형, 패키지 모듈 내 FFI/헬퍼 함수 호출을 지원하지 않습니다(`E4017`).
  - **현재 사용 방식**: `task.scope` 내에서는 논블로킹 `event.try_read` 또는 짧은 타임아웃 `event.poll`을 `task.sleep_ms`, `task.is_cancelled`와 조합하여 사용합니다.
- **고차 함수 기반 동기 앱 러너** (`tui.app.run`, `tui.app.run_immediate`)
  - **원인**: 현재 Avocet 네이티브 백엔드가 복합 힙 타입(`Buffer`, `Frame`, `Node<Msg>`)을 인자·반환값으로 갖는 함수값(`fn(...) -> ...`) 전달을 지원하지 않습니다(`E4017`).
  - **현재 사용 방식**: 네이티브 컴파일에서 완전히 동작하는 세션 기반 MVU·즉시 모드 API(`tui.app.begin`, `defer tui.app.end`, `render_tree`, `render_frame`, `next_event`, `dispatch_click`)를 사용합니다([examples/tui_app](examples/tui_app/src/main.avo) 참고).
- **내부 플랫폼별 백엔드 파일** (`src/backend/linux.avo`, `src/backend/windows.avo`)
  - **원인**: Avocet C FFI 제약(가변 인자, 값 전달 C 구조체, `[u8]` 직접 전달 미지원)으로 인해 실제 OS 바인딩은 [native/avocet_terminal_native.c](native/avocet_terminal_native.c)와 [src/backend/native.avo](src/backend/native.avo)로 단일 통합 구현되었으며, `linux.avo`·`windows.avo`는 내부 골격(`extern`)으로 유지됩니다.

### 11.2. 환경 제약으로 미검증된 항목

- **Windows 네이티브 빌드 및 런타임 실행**: Linux 호스트 환경 제약으로 `native\build.bat` 빌드 및 `#ifdef _WIN32` 경로(Win32 Console API, `ReadConsoleInputW` 좌/우 수식 키·마우스·리사이즈, Win32 `CF_UNICODETEXT` 클립보드)는 실제 Windows 환경에서 컴파일·실행 검증되지 않았습니다.
- **Linux Wayland/X11 데스크톱 클립보드 세션**: 헤드리스 테스트 환경 제약으로 `wl-copy`/`wl-paste`, `xclip`/`xsel`의 실제 디스플레이 서버 연동은 미검증 상태입니다(Base64 및 OSC 52 읽기/쓰기는 단위 테스트와 Linux PTY에서 검증 완료).

### 11.3. 기능 범위 참고

- **유니코드 표시 폭 (`tui.buffer.display_width`)**: ASCII, 한글 음절·자모, CJK 통합/호환/전각, 주요 이모지 블록, 결합·제어 문자를 지원하며, 복합 ZWJ(Zero-Width Joiner) 이모지 시퀀스 클러스터링은 현재 지원하지 않습니다.
