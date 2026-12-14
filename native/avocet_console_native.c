#include "avocet_console_native.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#define AC_EXPORT __declspec(dllexport)
#define AC_THREAD_LOCAL __declspec(thread)
#else
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>
#define AC_EXPORT __attribute__((visibility("default")))
#define AC_THREAD_LOCAL _Thread_local
#endif

// Error kind constants matching src/error.avo ConsoleErrorKind
enum {
    AC_ERR_NONE = 0,
    AC_ERR_IO = 1,
    AC_ERR_NOT_A_TTY = 2,
    AC_ERR_UNSUPPORTED = 3,
    AC_ERR_INVALID_ARGUMENT = 4,
    AC_ERR_INVALID_ENCODING = 5,
    AC_ERR_PLATFORM = 7,
    AC_ERR_INTERRUPTED = 8,
    AC_ERR_TIMED_OUT = 9
};

#define AC_MAX_HANDLES 64
#define AC_INIT_BUF_CAP 4096

typedef struct {
    int32_t in_use;
    int32_t raw_enabled;
    int32_t alternate_screen;
    int32_t cursor_hidden;
    int32_t cursor_shape;
    int32_t mouse_enabled;
    int32_t bracketed_paste;
    int32_t focus_events;
    int32_t enhanced_keyboard;

    uint8_t *out_buf;
    size_t out_len;
    size_t out_cap;

#ifdef _WIN32
    HANDLE h_in;
    HANDLE h_out;
    DWORD orig_in_mode;
    DWORD orig_out_mode;
    int32_t has_orig_in;
    int32_t has_orig_out;
    UINT orig_out_cp;
    int32_t has_orig_cp;
#else
    int stdin_fd;
    int stdout_fd;
    struct termios orig_termios;
    int32_t has_orig_termios;
#endif
} AcSession;

static AcSession g_sessions[AC_MAX_HANDLES];

static AC_THREAD_LOCAL int32_t g_last_err_kind = AC_ERR_NONE;
static AC_THREAD_LOCAL char g_last_err_msg[512];
static AC_THREAD_LOCAL char *g_read_buf = NULL;
static AC_THREAD_LOCAL size_t g_read_cap = 0;

static void ac_set_error(int32_t kind, const char *msg) {
    g_last_err_kind = kind;
    if (msg != NULL) {
        snprintf(g_last_err_msg, sizeof(g_last_err_msg), "%s", msg);
    } else {
        g_last_err_msg[0] = '\0';
    }
}

static void ac_clear_error(void) {
    g_last_err_kind = AC_ERR_NONE;
    g_last_err_msg[0] = '\0';
}

static int32_t ac_ensure_read_buf(size_t needed) {
    if (needed <= g_read_cap && g_read_buf != NULL) {
        return 0;
    }
    size_t next_cap = g_read_cap == 0 ? 256 : g_read_cap;
    while (next_cap < needed) {
        next_cap *= 2;
    }
    char *grown = (char *)realloc(g_read_buf, next_cap);
    if (grown == NULL) {
        ac_set_error(AC_ERR_IO, "out of memory growing read buffer");
        return -AC_ERR_IO;
    }
    g_read_buf = grown;
    g_read_cap = next_cap;
    return 0;
}

static AcSession *ac_get_session(int64_t handle) {
    if (handle < 1 || handle > AC_MAX_HANDLES) {
        ac_set_error(AC_ERR_INVALID_ARGUMENT, "invalid terminal handle");
        return NULL;
    }
    AcSession *s = &g_sessions[handle - 1];
    if (!s->in_use) {
        ac_set_error(AC_ERR_INVALID_ARGUMENT, "terminal handle is closed");
        return NULL;
    }
    return s;
}

static int32_t ac_write_raw_now(AcSession *s, const uint8_t *data, size_t len) {
    if (len == 0) {
        return 0;
    }
#ifdef _WIN32
    size_t written_total = 0;
    while (written_total < len) {
        DWORD chunk = (DWORD)((len - written_total) > 65536 ? 65536 : (len - written_total));
        DWORD written = 0;
        if (!WriteFile(s->h_out, data + written_total, chunk, &written, NULL)) {
            ac_set_error(AC_ERR_IO, "WriteFile failed on console stdout");
            return -AC_ERR_IO;
        }
        if (written == 0) {
            ac_set_error(AC_ERR_IO, "WriteFile wrote 0 bytes");
            return -AC_ERR_IO;
        }
        written_total += (size_t)written;
    }
    return 0;
#else
    size_t written_total = 0;
    while (written_total < len) {
        ssize_t n = write(s->stdout_fd, data + written_total, len - written_total);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            ac_set_error(AC_ERR_IO, strerror(errno));
            return -AC_ERR_IO;
        }
        written_total += (size_t)n;
    }
    return 0;
#endif
}

static int32_t ac_buf_reserve(AcSession *s, size_t extra) {
    size_t needed = s->out_len + extra;
    if (needed <= s->out_cap && s->out_buf != NULL) {
        return 0;
    }
    size_t next_cap = s->out_cap == 0 ? AC_INIT_BUF_CAP : s->out_cap;
    while (next_cap < needed) {
        next_cap *= 2;
    }
    uint8_t *grown = (uint8_t *)realloc(s->out_buf, next_cap);
    if (grown == NULL) {
        ac_set_error(AC_ERR_IO, "out of memory growing terminal output buffer");
        return -AC_ERR_IO;
    }
    s->out_buf = grown;
    s->out_cap = next_cap;
    return 0;
}

static int32_t ac_str_contains_ci(const char *haystack, const char *needle) {
    if (haystack == NULL || needle == NULL) {
        return 0;
    }
    size_t nlen = strlen(needle);
    if (nlen == 0) {
        return 1;
    }
    for (const char *p = haystack; *p != '\0'; p++) {
        size_t i = 0;
        while (i < nlen && p[i] != '\0') {
            char a = p[i];
            char b = needle[i];
            if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
            if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
            if (a != b) break;
            i++;
        }
        if (i == nlen) {
            return 1;
        }
    }
    return 0;
}

AC_EXPORT int32_t ac_platform(void) {
#ifdef _WIN32
    return 2;
#elif defined(__linux__)
    return 1;
#else
    return 0;
#endif
}

AC_EXPORT int32_t ac_is_stdin_tty(void) {
#ifdef _WIN32
    HANDLE h = GetStdHandle(STD_INPUT_HANDLE);
    if (h == INVALID_HANDLE_VALUE || h == NULL) return 0;
    DWORD mode = 0;
    return GetConsoleMode(h, &mode) ? 1 : 0;
#else
    return isatty(STDIN_FILENO) ? 1 : 0;
#endif
}

AC_EXPORT int32_t ac_is_stdout_tty(void) {
#ifdef _WIN32
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    if (h == INVALID_HANDLE_VALUE || h == NULL) return 0;
    DWORD mode = 0;
    return GetConsoleMode(h, &mode) ? 1 : 0;
#else
    return isatty(STDOUT_FILENO) ? 1 : 0;
#endif
}

AC_EXPORT int32_t ac_is_stderr_tty(void) {
#ifdef _WIN32
    HANDLE h = GetStdHandle(STD_ERROR_HANDLE);
    if (h == INVALID_HANDLE_VALUE || h == NULL) return 0;
    DWORD mode = 0;
    return GetConsoleMode(h, &mode) ? 1 : 0;
#else
    return isatty(STDERR_FILENO) ? 1 : 0;
#endif
}

AC_EXPORT int32_t ac_detect_color_support(void) {
    const char *no_color = getenv("NO_COLOR");
    if (no_color != NULL && no_color[0] != '\0') {
        return 0;
    }
    if (!ac_is_stdout_tty()) {
        const char *force_color = getenv("FORCE_COLOR");
        if (force_color == NULL || force_color[0] == '\0' || strcmp(force_color, "0") == 0) {
            return 0;
        }
    }
    const char *colorterm = getenv("COLORTERM");
    if (ac_str_contains_ci(colorterm, "truecolor") || ac_str_contains_ci(colorterm, "24bit")) {
        return 3;
    }
    if (getenv("WT_SESSION") != NULL) {
        return 3;
    }
    const char *term_prog = getenv("TERM_PROGRAM");
    if (ac_str_contains_ci(term_prog, "wezterm") ||
        ac_str_contains_ci(term_prog, "ghostty") ||
        ac_str_contains_ci(term_prog, "vscode") ||
        ac_str_contains_ci(term_prog, "iterm")) {
        return 3;
    }
    const char *term = getenv("TERM");
    if (term != NULL) {
        if (strcmp(term, "dumb") == 0) {
            return 0;
        }
        if (ac_str_contains_ci(term, "direct") ||
            ac_str_contains_ci(term, "kitty") ||
            ac_str_contains_ci(term, "alacritty") ||
            ac_str_contains_ci(term, "foot")) {
            return 3;
        }
        if (ac_str_contains_ci(term, "256color")) {
            return 2;
        }
        return 1;
    }
#ifdef _WIN32
    return 3;
#else
    return 1;
#endif
}

AC_EXPORT int32_t ac_detect_enhanced_keyboard_support(void) {
#ifdef _WIN32
    return ac_is_stdin_tty();
#else
    if (!ac_is_stdin_tty()) return 0;
    const char *term = getenv("TERM");
    const char *term_prog = getenv("TERM_PROGRAM");
    if (ac_str_contains_ci(term, "kitty") ||
        ac_str_contains_ci(term, "ghostty") ||
        ac_str_contains_ci(term, "foot") ||
        ac_str_contains_ci(term, "alacritty") ||
        ac_str_contains_ci(term_prog, "wezterm") ||
        ac_str_contains_ci(term_prog, "ghostty") ||
        getenv("KITTY_WINDOW_ID") != NULL) {
        return 1;
    }
    return 0;
#endif
}

AC_EXPORT int32_t ac_detect_sync_output_support(void) {
    if (!ac_is_stdout_tty()) return 0;
    const char *term = getenv("TERM");
    const char *term_prog = getenv("TERM_PROGRAM");
    if (getenv("WT_SESSION") != NULL ||
        getenv("KITTY_WINDOW_ID") != NULL ||
        ac_str_contains_ci(term, "kitty") ||
        ac_str_contains_ci(term, "ghostty") ||
        ac_str_contains_ci(term, "foot") ||
        ac_str_contains_ci(term, "alacritty") ||
        ac_str_contains_ci(term_prog, "wezterm") ||
        ac_str_contains_ci(term_prog, "ghostty") ||
        ac_str_contains_ci(term_prog, "vscode")) {
        return 1;
    }
    return 0;
}

AC_EXPORT int32_t ac_detect_osc52_support(void) {
    if (!ac_is_stdout_tty()) return 0;
    const char *term = getenv("TERM");
    if (term != NULL && strcmp(term, "dumb") == 0) {
        return 0;
    }
    return 1;
}

static int32_t ac_apply_mode(AcSession *s, int32_t raw_mode) {
#ifdef _WIN32
    if (!s->has_orig_in) {
        if (!GetConsoleMode(s->h_in, &s->orig_in_mode)) {
            ac_set_error(AC_ERR_NOT_A_TTY, "stdin is not a Windows console");
            return -AC_ERR_NOT_A_TTY;
        }
        s->has_orig_in = 1;
    }
    if (!s->has_orig_out) {
        if (!GetConsoleMode(s->h_out, &s->orig_out_mode)) {
            ac_set_error(AC_ERR_NOT_A_TTY, "stdout is not a Windows console");
            return -AC_ERR_NOT_A_TTY;
        }
        s->has_orig_out = 1;
    }
    if (!s->has_orig_cp) {
        s->orig_out_cp = GetConsoleOutputCP();
        s->has_orig_cp = 1;
        SetConsoleOutputCP(CP_UTF8);
    }

    DWORD out_mode = s->orig_out_mode | ENABLE_PROCESSED_OUTPUT | ENABLE_VIRTUAL_TERMINAL_PROCESSING;
    SetConsoleMode(s->h_out, out_mode);

    DWORD in_mode = s->orig_in_mode;
    if (raw_mode) {
        in_mode &= ~(ENABLE_LINE_INPUT | ENABLE_ECHO_INPUT | ENABLE_PROCESSED_INPUT);
        in_mode |= ENABLE_WINDOW_INPUT | ENABLE_EXTENDED_FLAGS;
        in_mode &= ~ENABLE_QUICK_EDIT_MODE;
    }
    if (!SetConsoleMode(s->h_in, in_mode)) {
        ac_set_error(AC_ERR_PLATFORM, "SetConsoleMode failed on console stdin");
        return -AC_ERR_PLATFORM;
    }
    s->raw_enabled = raw_mode ? 1 : 0;
    return 0;
#else
    if (!isatty(s->stdin_fd)) {
        ac_set_error(AC_ERR_NOT_A_TTY, "stdin is not a TTY");
        return -AC_ERR_NOT_A_TTY;
    }
    if (!s->has_orig_termios) {
        if (tcgetattr(s->stdin_fd, &s->orig_termios) != 0) {
            ac_set_error(AC_ERR_IO, strerror(errno));
            return -AC_ERR_IO;
        }
        s->has_orig_termios = 1;
    }
    if (raw_mode) {
        struct termios raw = s->orig_termios;
        raw.c_iflag &= (tcflag_t)~(IGNBRK | BRKINT | PARMRK | ISTRIP | INLCR | IGNCR | ICRNL | IXON);
        raw.c_oflag &= (tcflag_t)~(OPOST);
        raw.c_lflag &= (tcflag_t)~(ECHO | ECHONL | ICANON | ISIG | IEXTEN);
        raw.c_cflag &= (tcflag_t)~(CSIZE | PARENB);
        raw.c_cflag |= CS8;
        raw.c_cc[VMIN] = 1;
        raw.c_cc[VTIME] = 0;
        if (tcsetattr(s->stdin_fd, TCSAFLUSH, &raw) != 0) {
            ac_set_error(AC_ERR_IO, strerror(errno));
            return -AC_ERR_IO;
        }
        s->raw_enabled = 1;
    } else {
        if (tcsetattr(s->stdin_fd, TCSAFLUSH, &s->orig_termios) != 0) {
            ac_set_error(AC_ERR_IO, strerror(errno));
            return -AC_ERR_IO;
        }
        s->raw_enabled = 0;
    }
    return 0;
#endif
}

AC_EXPORT int64_t ac_session_begin(int32_t raw_mode) {
    ac_clear_error();
    int slot = -1;
    for (int i = 0; i < AC_MAX_HANDLES; i++) {
        if (!g_sessions[i].in_use) {
            slot = i;
            break;
        }
    }
    if (slot < 0) {
        ac_set_error(AC_ERR_IO, "maximum number of open terminal handles exceeded");
        return -AC_ERR_IO;
    }

    AcSession *s = &g_sessions[slot];
    memset(s, 0, sizeof(*s));

#ifdef _WIN32
    s->h_in = GetStdHandle(STD_INPUT_HANDLE);
    s->h_out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (s->h_out == INVALID_HANDLE_VALUE || s->h_out == NULL) {
        ac_set_error(AC_ERR_IO, "failed to acquire Windows stdout handle");
        return -AC_ERR_IO;
    }
    DWORD out_mode = 0;
    if (GetConsoleMode(s->h_out, &out_mode)) {
        s->orig_out_mode = out_mode;
        s->has_orig_out = 1;
        SetConsoleMode(s->h_out, out_mode | ENABLE_PROCESSED_OUTPUT | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    }
#else
    s->stdin_fd = STDIN_FILENO;
    s->stdout_fd = STDOUT_FILENO;
#endif

    s->in_use = 1;
    if (raw_mode) {
        int32_t rc = ac_apply_mode(s, 1);
        if (rc != 0) {
            s->in_use = 0;
            return (int64_t)rc;
        }
    }
    return (int64_t)(slot + 1);
}

AC_EXPORT int32_t ac_set_mode(int64_t handle, int32_t raw_mode) {
    ac_clear_error();
    AcSession *s = ac_get_session(handle);
    if (s == NULL) {
        return -AC_ERR_INVALID_ARGUMENT;
    }
    return ac_apply_mode(s, raw_mode);
}

AC_EXPORT void ac_restore(int64_t handle) {
    if (handle < 1 || handle > AC_MAX_HANDLES) {
        return;
    }
    AcSession *s = &g_sessions[handle - 1];
    if (!s->in_use) {
        return;
    }

    // Flush any pending bytes first, then emit best-effort terminal state restoration sequences.
    if (s->out_len > 0) {
        (void)ac_write_raw_now(s, s->out_buf, s->out_len);
        s->out_len = 0;
    }

    if (s->enhanced_keyboard) {
        const char *seq = "\x1b[<u";
        (void)ac_write_raw_now(s, (const uint8_t *)seq, strlen(seq));
        s->enhanced_keyboard = 0;
    }
    if (s->focus_events) {
        const char *seq = "\x1b[?1004l";
        (void)ac_write_raw_now(s, (const uint8_t *)seq, strlen(seq));
        s->focus_events = 0;
    }
    if (s->bracketed_paste) {
        const char *seq = "\x1b[?2004l";
        (void)ac_write_raw_now(s, (const uint8_t *)seq, strlen(seq));
        s->bracketed_paste = 0;
    }
    if (s->mouse_enabled) {
        const char *seq = "\x1b[?1015l\x1b[?1006l\x1b[?1003l\x1b[?1002l\x1b[?1000l";
        (void)ac_write_raw_now(s, (const uint8_t *)seq, strlen(seq));
        s->mouse_enabled = 0;
    }
    if (s->cursor_hidden) {
        const char *seq = "\x1b[?25h";
        (void)ac_write_raw_now(s, (const uint8_t *)seq, strlen(seq));
        s->cursor_hidden = 0;
    }
    if (s->alternate_screen) {
        const char *seq = "\x1b[?1049l";
        (void)ac_write_raw_now(s, (const uint8_t *)seq, strlen(seq));
        s->alternate_screen = 0;
    }

    // Always reset SGR attributes if stdout is a TTY and raw mode was active.
    if (s->raw_enabled) {
        const char *reset = "\x1b[0m";
        (void)ac_write_raw_now(s, (const uint8_t *)reset, strlen(reset));
    }

#ifdef _WIN32
    if (s->has_orig_in) {
        SetConsoleMode(s->h_in, s->orig_in_mode);
        s->has_orig_in = 0;
    }
    if (s->has_orig_out) {
        SetConsoleMode(s->h_out, s->orig_out_mode);
        s->has_orig_out = 0;
    }
    if (s->has_orig_cp) {
        SetConsoleOutputCP(s->orig_out_cp);
        s->has_orig_cp = 0;
    }
#else
    if (s->has_orig_termios) {
        (void)tcsetattr(s->stdin_fd, TCSAFLUSH, &s->orig_termios);
        s->has_orig_termios = 0;
    }
#endif

    free(s->out_buf);
    s->out_buf = NULL;
    s->out_len = 0;
    s->out_cap = 0;
    s->raw_enabled = 0;
    s->in_use = 0;
}

AC_EXPORT void ac_mark_alternate_screen(int64_t handle, int32_t enabled) {
    AcSession *s = ac_get_session(handle);
    if (s != NULL) s->alternate_screen = enabled ? 1 : 0;
}

AC_EXPORT void ac_mark_cursor_hidden(int64_t handle, int32_t hidden) {
    AcSession *s = ac_get_session(handle);
    if (s != NULL) s->cursor_hidden = hidden ? 1 : 0;
}

AC_EXPORT int32_t ac_is_cursor_hidden(int64_t handle) {
    AcSession *s = ac_get_session(handle);
    return s != NULL ? s->cursor_hidden : 0;
}

AC_EXPORT void ac_mark_cursor_shape(int64_t handle, int32_t shape) {
    AcSession *s = ac_get_session(handle);
    if (s != NULL) s->cursor_shape = shape;
}

AC_EXPORT int32_t ac_get_cursor_shape(int64_t handle) {
    AcSession *s = ac_get_session(handle);
    return s != NULL ? s->cursor_shape : 0;
}

AC_EXPORT void ac_mark_mouse_enabled(int64_t handle, int32_t enabled) {
    AcSession *s = ac_get_session(handle);
    if (s != NULL) s->mouse_enabled = enabled ? 1 : 0;
}

AC_EXPORT void ac_mark_bracketed_paste(int64_t handle, int32_t enabled) {
    AcSession *s = ac_get_session(handle);
    if (s != NULL) s->bracketed_paste = enabled ? 1 : 0;
}

AC_EXPORT void ac_mark_focus_events(int64_t handle, int32_t enabled) {
    AcSession *s = ac_get_session(handle);
    if (s != NULL) s->focus_events = enabled ? 1 : 0;
}

AC_EXPORT void ac_mark_enhanced_keyboard(int64_t handle, int32_t enabled) {
    AcSession *s = ac_get_session(handle);
    if (s != NULL) s->enhanced_keyboard = enabled ? 1 : 0;
}

AC_EXPORT int32_t ac_query_size(int64_t handle, int32_t *out_cols, int32_t *out_rows) {
    ac_clear_error();
    if (out_cols == NULL || out_rows == NULL) {
        ac_set_error(AC_ERR_INVALID_ARGUMENT, "null size output pointer");
        return -AC_ERR_INVALID_ARGUMENT;
    }
    AcSession *s = ac_get_session(handle);
    if (s == NULL) {
        return -AC_ERR_INVALID_ARGUMENT;
    }

#ifdef _WIN32
    CONSOLE_SCREEN_BUFFER_INFO csbi;
    if (!GetConsoleScreenBufferInfo(s->h_out, &csbi)) {
        ac_set_error(AC_ERR_NOT_A_TTY, "GetConsoleScreenBufferInfo failed");
        return -AC_ERR_NOT_A_TTY;
    }
    int32_t cols = (int32_t)(csbi.srWindow.Right - csbi.srWindow.Left + 1);
    int32_t rows = (int32_t)(csbi.srWindow.Bottom - csbi.srWindow.Top + 1);
    *out_cols = cols > 0 ? cols : 0;
    *out_rows = rows > 0 ? rows : 0;
    return 0;
#else
    struct winsize ws;
    memset(&ws, 0, sizeof(ws));
    if (ioctl(s->stdout_fd, TIOCGWINSZ, &ws) != 0) {
        if (errno == ENOTTY || errno == EINVAL) {
            ac_set_error(AC_ERR_NOT_A_TTY, "stdout is not a TTY");
            return -AC_ERR_NOT_A_TTY;
        }
        ac_set_error(AC_ERR_IO, strerror(errno));
        return -AC_ERR_IO;
    }
    *out_cols = (int32_t)ws.ws_col;
    *out_rows = (int32_t)ws.ws_row;
    return 0;
#endif
}

AC_EXPORT int32_t ac_query_cursor_position(int64_t handle, int32_t *out_col, int32_t *out_row) {
    ac_clear_error();
    if (out_col == NULL || out_row == NULL) {
        ac_set_error(AC_ERR_INVALID_ARGUMENT, "null cursor output pointer");
        return -AC_ERR_INVALID_ARGUMENT;
    }
    AcSession *s = ac_get_session(handle);
    if (s == NULL) {
        return -AC_ERR_INVALID_ARGUMENT;
    }

#ifdef _WIN32
    CONSOLE_SCREEN_BUFFER_INFO csbi;
    if (!GetConsoleScreenBufferInfo(s->h_out, &csbi)) {
        ac_set_error(AC_ERR_NOT_A_TTY, "GetConsoleScreenBufferInfo failed");
        return -AC_ERR_NOT_A_TTY;
    }
    int32_t col = (int32_t)(csbi.dwCursorPosition.X - csbi.srWindow.Left);
    int32_t row = (int32_t)(csbi.dwCursorPosition.Y - csbi.srWindow.Top);
    *out_col = col > 0 ? col : 0;
    *out_row = row > 0 ? row : 0;
    return 0;
#else
    if (!isatty(s->stdin_fd) || !isatty(s->stdout_fd)) {
        ac_set_error(AC_ERR_NOT_A_TTY, "cursor position query requires a TTY");
        return -AC_ERR_NOT_A_TTY;
    }

    int32_t temp_raw = 0;
    if (!s->raw_enabled) {
        int32_t rc = ac_apply_mode(s, 1);
        if (rc != 0) {
            return rc;
        }
        temp_raw = 1;
    }

    if (s->out_len > 0) {
        int32_t frc = ac_write_raw_now(s, s->out_buf, s->out_len);
        s->out_len = 0;
        if (frc != 0) {
            if (temp_raw) (void)ac_apply_mode(s, 0);
            return frc;
        }
    }

    const char *dsr = "\x1b[6n";
    int32_t wrc = ac_write_raw_now(s, (const uint8_t *)dsr, 4);
    if (wrc != 0) {
        if (temp_raw) (void)ac_apply_mode(s, 0);
        return wrc;
    }

    char resp[64];
    size_t rlen = 0;
    int32_t found = 0;
    while (rlen + 1 < sizeof(resp)) {
        struct pollfd pfd;
        pfd.fd = s->stdin_fd;
        pfd.events = POLLIN;
        pfd.revents = 0;
        int prc = poll(&pfd, 1, 200);
        if (prc == 0) {
            if (temp_raw) (void)ac_apply_mode(s, 0);
            ac_set_error(AC_ERR_TIMED_OUT, "timed out waiting for cursor position report");
            return -AC_ERR_TIMED_OUT;
        }
        if (prc < 0) {
            if (errno == EINTR) continue;
            if (temp_raw) (void)ac_apply_mode(s, 0);
            ac_set_error(AC_ERR_IO, strerror(errno));
            return -AC_ERR_IO;
        }
        char ch = 0;
        ssize_t n = read(s->stdin_fd, &ch, 1);
        if (n <= 0) {
            break;
        }
        resp[rlen++] = ch;
        if (ch == 'R') {
            found = 1;
            break;
        }
    }
    resp[rlen] = '\0';
    if (temp_raw) {
        (void)ac_apply_mode(s, 0);
    }

    if (!found) {
        ac_set_error(AC_ERR_IO, "incomplete cursor position response");
        return -AC_ERR_IO;
    }
    const char *csi = strstr(resp, "\x1b[");
    int row1 = 0;
    int col1 = 0;
    if (csi == NULL || sscanf(csi, "\x1b[%d;%dR", &row1, &col1) != 2) {
        ac_set_error(AC_ERR_INVALID_ENCODING, "malformed cursor position response");
        return -AC_ERR_INVALID_ENCODING;
    }
    *out_col = col1 > 0 ? (int32_t)(col1 - 1) : 0;
    *out_row = row1 > 0 ? (int32_t)(row1 - 1) : 0;
    return 0;
#endif
}

AC_EXPORT int32_t ac_buf_append_str(int64_t handle, const char *data, int64_t len) {
    ac_clear_error();
    if (len < 0) {
        ac_set_error(AC_ERR_INVALID_ARGUMENT, "negative string length");
        return -AC_ERR_INVALID_ARGUMENT;
    }
    if (len == 0) {
        return 0;
    }
    if (data == NULL) {
        ac_set_error(AC_ERR_INVALID_ARGUMENT, "null string pointer");
        return -AC_ERR_INVALID_ARGUMENT;
    }
    AcSession *s = ac_get_session(handle);
    if (s == NULL) {
        return -AC_ERR_INVALID_ARGUMENT;
    }
    int32_t rc = ac_buf_reserve(s, (size_t)len);
    if (rc != 0) {
        return rc;
    }
    memcpy(s->out_buf + s->out_len, data, (size_t)len);
    s->out_len += (size_t)len;
    return 0;
}

AC_EXPORT int32_t ac_buf_append_byte(int64_t handle, uint8_t byte) {
    ac_clear_error();
    AcSession *s = ac_get_session(handle);
    if (s == NULL) {
        return -AC_ERR_INVALID_ARGUMENT;
    }
    int32_t rc = ac_buf_reserve(s, 1);
    if (rc != 0) {
        return rc;
    }
    s->out_buf[s->out_len++] = byte;
    return 0;
}

AC_EXPORT int32_t ac_flush(int64_t handle) {
    ac_clear_error();
    AcSession *s = ac_get_session(handle);
    if (s == NULL) {
        return -AC_ERR_INVALID_ARGUMENT;
    }
    int32_t rc = ac_write_raw_now(s, s->out_buf, s->out_len);
    if (rc == 0) {
        s->out_len = 0;
    }
    return rc;
}

static size_t ac_utf8_expected_len(uint8_t first) {
    if ((first & 0x80) == 0) return 1;
    if ((first & 0xE0) == 0xC0) return 2;
    if ((first & 0xF0) == 0xE0) return 3;
    if ((first & 0xF8) == 0xF0) return 4;
    return 1;
}

AC_EXPORT int32_t ac_read_char(int64_t handle) {
    ac_clear_error();
    AcSession *s = ac_get_session(handle);
    if (s == NULL) {
        return -AC_ERR_INVALID_ARGUMENT;
    }
    if (ac_ensure_read_buf(16) != 0) {
        return -AC_ERR_IO;
    }

#ifdef _WIN32
    uint8_t b0 = 0;
    DWORD got = 0;
    if (!ReadFile(s->h_in, &b0, 1, &got, NULL)) {
        ac_set_error(AC_ERR_IO, "ReadFile failed on console stdin");
        return -AC_ERR_IO;
    }
    if (got == 0) {
        g_read_buf[0] = '\0';
        return 0;
    }
    size_t expected = ac_utf8_expected_len(b0);
    g_read_buf[0] = (char)b0;
    for (size_t i = 1; i < expected; i++) {
        uint8_t bi = 0;
        DWORD gi = 0;
        if (!ReadFile(s->h_in, &bi, 1, &gi, NULL) || gi == 0) {
            break;
        }
        g_read_buf[i] = (char)bi;
    }
    g_read_buf[expected] = '\0';
    return (int32_t)expected;
#else
    uint8_t b0 = 0;
    ssize_t n = 0;
    do {
        n = read(s->stdin_fd, &b0, 1);
    } while (n < 0 && errno == EINTR);
    if (n < 0) {
        ac_set_error(AC_ERR_IO, strerror(errno));
        return -AC_ERR_IO;
    }
    if (n == 0) {
        g_read_buf[0] = '\0';
        return 0;
    }
    size_t expected = ac_utf8_expected_len(b0);
    g_read_buf[0] = (char)b0;
    size_t got = 1;
    while (got < expected) {
        uint8_t bi = 0;
        ssize_t ni = 0;
        do {
            ni = read(s->stdin_fd, &bi, 1);
        } while (ni < 0 && errno == EINTR);
        if (ni <= 0) {
            break;
        }
        g_read_buf[got++] = (char)bi;
    }
    g_read_buf[got] = '\0';
    return (int32_t)got;
#endif
}

AC_EXPORT int32_t ac_read_line(int64_t handle, int32_t echo_input) {
    ac_clear_error();
    AcSession *s = ac_get_session(handle);
    if (s == NULL) {
        return -AC_ERR_INVALID_ARGUMENT;
    }
    if (ac_ensure_read_buf(256) != 0) {
        return -AC_ERR_IO;
    }

#ifdef _WIN32
    DWORD saved_mode = 0;
    int32_t restore_echo = 0;
    if (!echo_input && GetConsoleMode(s->h_in, &saved_mode)) {
        SetConsoleMode(s->h_in, saved_mode & ~ENABLE_ECHO_INPUT);
        restore_echo = 1;
    }
    size_t len = 0;
    int32_t got_any = 0;
    for (;;) {
        uint8_t ch = 0;
        DWORD got = 0;
        if (!ReadFile(s->h_in, &ch, 1, &got, NULL)) {
            if (restore_echo) SetConsoleMode(s->h_in, saved_mode);
            ac_set_error(AC_ERR_IO, "ReadFile failed reading line");
            return -AC_ERR_IO;
        }
        if (got == 0) {
            break;
        }
        got_any = 1;
        if (ch == '\n') {
            break;
        }
        if (ch == '\r') {
            if (s->raw_enabled) {
                break;
            }
            continue;
        }
        if (ac_ensure_read_buf(len + 2) != 0) {
            if (restore_echo) SetConsoleMode(s->h_in, saved_mode);
            return -AC_ERR_IO;
        }
        g_read_buf[len++] = (char)ch;
    }
    if (restore_echo) {
        SetConsoleMode(s->h_in, saved_mode);
        const char *nl = "\r\n";
        (void)ac_write_raw_now(s, (const uint8_t *)nl, 2);
    }
    g_read_buf[len] = '\0';
    if (!got_any && len == 0) {
        return 0;
    }
    return (int32_t)(len + 1);
#else
    struct termios saved_t;
    int32_t restore_echo = 0;
    if (!echo_input && !s->raw_enabled && isatty(s->stdin_fd)) {
        if (tcgetattr(s->stdin_fd, &saved_t) == 0) {
            struct termios noecho = saved_t;
            noecho.c_lflag &= (tcflag_t)~(ECHO);
            if (tcsetattr(s->stdin_fd, TCSAFLUSH, &noecho) == 0) {
                restore_echo = 1;
            }
        }
    }

    size_t len = 0;
    int32_t got_any = 0;
    for (;;) {
        uint8_t ch = 0;
        ssize_t n = 0;
        do {
            n = read(s->stdin_fd, &ch, 1);
        } while (n < 0 && errno == EINTR);
        if (n < 0) {
            if (restore_echo) (void)tcsetattr(s->stdin_fd, TCSAFLUSH, &saved_t);
            ac_set_error(AC_ERR_IO, strerror(errno));
            return -AC_ERR_IO;
        }
        if (n == 0) {
            break;
        }
        got_any = 1;
        if (ch == '\n') {
            break;
        }
        if (ch == '\r') {
            if (s->raw_enabled) {
                break;
            }
            continue;
        }
        if (s->raw_enabled && (ch == 0x7f || ch == 0x08)) {
            if (len > 0) {
                len--;
                if (echo_input) {
                    const char *bs = "\b \b";
                    (void)ac_write_raw_now(s, (const uint8_t *)bs, 3);
                }
            }
            continue;
        }
        if (s->raw_enabled && ch == 0x03) {
            if (restore_echo) (void)tcsetattr(s->stdin_fd, TCSAFLUSH, &saved_t);
            ac_set_error(AC_ERR_INTERRUPTED, "interrupted by Ctrl+C");
            return -AC_ERR_INTERRUPTED;
        }
        if (ac_ensure_read_buf(len + 2) != 0) {
            if (restore_echo) (void)tcsetattr(s->stdin_fd, TCSAFLUSH, &saved_t);
            return -AC_ERR_IO;
        }
        g_read_buf[len++] = (char)ch;
        if (s->raw_enabled && echo_input) {
            (void)ac_write_raw_now(s, &ch, 1);
        }
    }

    if (restore_echo) {
        (void)tcsetattr(s->stdin_fd, TCSAFLUSH, &saved_t);
        const char *nl = "\n";
        (void)ac_write_raw_now(s, (const uint8_t *)nl, 1);
    } else if (s->raw_enabled) {
        const char *nl = "\r\n";
        (void)ac_write_raw_now(s, (const uint8_t *)nl, 2);
    }

    g_read_buf[len] = '\0';
    if (!got_any && len == 0) {
        return 0;
    }
    return (int32_t)(len + 1);
#endif
}

AC_EXPORT const char *ac_read_result_str(void) {
    return g_read_buf != NULL ? g_read_buf : "";
}

AC_EXPORT int32_t ac_last_error_kind(void) {
    return g_last_err_kind;
}

AC_EXPORT const char *ac_last_error_message(void) {
    return g_last_err_msg;
}
