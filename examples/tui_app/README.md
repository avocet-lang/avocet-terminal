# avocet-terminal MVU TUI Example (Phase 4)

`avocet_terminal.tui.widget`과 `avocet_terminal.tui.app.Session`을 사용하여 선언적 MVU 패턴으로 작성한 고수준 TUI 작업 관리자 예제입니다.

## 시연 위젯 및 기능

- **레이아웃·컨테이너**: `Block`(Rounded/Plain 테두리 및 제목 정렬), `Column`/`Row`, `Padding`, `Modal`
- **표시 위젯**: `Tabs`(마우스 클릭/키보드 전환), `Paragraph`(줄바꿈), `List`(선택 이동), `Table`(컬럼 정렬 및 행 선택), `Gauge`(완료율 진행률 표시)
- **입력·상호작용 위젯**: `TextInput`(한글/UTF-8 편집, 하드웨어 커서 자동 배치, Bracketed Paste 지원), `Button`(클릭 메시지 라우팅), `Checkbox`
- **포커스 및 런타임**: `FocusOrder`(`Tab`/`Shift+Tab`), `app.begin` / `defer app.end` / `app.render_tree` / `app.next_event` / `app.dispatch_click`

## 실행 방법

```bash
# 단위 테스트 실행
avocet test --manifest-path examples/tui_app/Avocet.toml

# 대화형 TUI 실행
avocet run --manifest-path examples/tui_app/Avocet.toml
```

## 단축키

| 키 | 동작 |
| :--- | :--- |
| `Tab` / `Shift+Tab` | 포커스 이동 (`TextInput` ↔ `List` ↔ `Add Button`) |
| `Enter` | 작업 추가(`TextInput`/`Add` 포커스 시) 또는 완료 토글(`List` 포커스 시) |
| `Up` / `Down` | 목록 또는 테이블 선택 이동 |
| `1` / `2` | 탭 전환 (`Tasks` / `Overview Table`) — 탭 바 마우스 클릭 가능 |
| `m` | `Modal` 도움말 다이얼로그 토글 |
| `Esc` / `Ctrl+C` (또는 `q`, 입력창 비포커스 시) | 종료 |
