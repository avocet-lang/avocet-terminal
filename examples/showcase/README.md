# avocet-terminal Showcase (Phase 1–3)

`avocet-terminal`의 현재까지 구현된 기능(Phase 1~3)을 한 번에 시연하고 테스트할 수 있는 대화형 터미널 예제 프로젝트입니다.

## 시연 기능

- **Tab 1 — Styles & Unicode (Phase 1, 3)**: ANSI 16색, 256색, 24-bit TrueColor 그라데이션, Hex 색상 변환, 텍스트 스타일(Bold/Dim/Italic/Underline/Reverse/Strikethrough), 한글·CJK·이모지·결합 문자 표시 폭(`display_width`), 자르기(`truncate_to_width`), 폭 기반 줄바꿈(`wrap_text`)
- **Tab 2 — Input & Mouse Lab (Phase 2)**: 키보드/특수 키/한글 UTF-8 입력, 좌/우 수식 키(`LeftCtrl`/`RightShift`/`LeftAlt` 등) 추적, 마우스 클릭·드래그·더블클릭·스크롤 캔버스, 창 리사이즈(`SIGWINCH`/Win32), 포커스 및 Bracketed Paste 실시간 로그
- **Tab 3 — Clipboard & OSC 52 (Phase 2)**: 시스템 클립보드 기능 조회(`Win32`/`Wayland`/`X11`/`Osc52`), 복사(`set_text`)·붙여넣기(`get_text`), OSC 52 쓰기(`set_text_osc52`)·읽기(`get_text_osc52`)
- **Tab 4 — Layout & Diff (Phase 3)**: `Fixed`/`Percentage`/`Ratio`/`Fill`·`Margin`·`spacing`·`center` 영역 분할 실시간 시각화 및 프레임당 변경 셀 수(`diff`) 표시

## 실행 방법

먼저 저장소 루트에서 네이티브 C 심을 빌드한 뒤 예제를 실행합니다.

```bash
# 1. 저장소 루트에서 네이티브 라이브러리 빌드 (Linux)
./native/build.sh
# Windows: native\build.bat

# 2. 예제 단위 테스트 실행
avocet test --manifest-path examples/showcase/Avocet.toml

# 3. 대화형 시연 실행
avocet run --manifest-path examples/showcase/Avocet.toml
```

## 단축키

| 키 | 동작 |
| :--- | :--- |
| `1` ~ `4` / `Tab` / `Shift+Tab` | 시연 탭 전환 (상단 탭 바 마우스 클릭도 가능) |
| `k` | 확장 키보드 프로토콜(Kitty 좌/우 수식 키) 토글 |
| `s` | 커서 모양 순환 (Block / Underline / Bar / Default) |
| `c` (Tab 2) | 마우스 페인트 캔버스 지우기 |
| `y` / `p` / `o` / `r` (Tab 3) | 시스템 복사 / 읽기 / OSC 52 쓰기 / OSC 52 읽기 |
| `q` / `Esc` / `Ctrl+C` | 종료 (터미널 상태 자동 복원) |
