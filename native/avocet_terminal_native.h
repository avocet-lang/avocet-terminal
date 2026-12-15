#ifndef AVOCET_TERMINAL_NATIVE_H
#define AVOCET_TERMINAL_NATIVE_H

#include <stdint.h>

// Platform codes matching terminal.Platform
// 1 = Linux, 2 = Windows, 0 = Unknown
int32_t at_platform(void);

// TTY queries
int32_t at_is_stdin_tty(void);
int32_t at_is_stdout_tty(void);
int32_t at_is_stderr_tty(void);

// Terminal capability detection
// color_support: 0=Unsupported, 1=Ansi16, 2=Ansi256, 3=TrueColor
int32_t at_detect_color_support(void);
int32_t at_detect_enhanced_keyboard_support(void);
int32_t at_detect_sync_output_support(void);
int32_t at_detect_osc52_support(void);

// Session lifecycle (handle >= 1 on success, <= 0 on failure)
int64_t at_session_begin(int32_t raw_mode);
int32_t at_set_mode(int64_t handle, int32_t raw_mode);
void at_restore(int64_t handle);

// Terminal state flags tracked for safe automatic restore
void at_mark_alternate_screen(int64_t handle, int32_t enabled);
void at_mark_cursor_hidden(int64_t handle, int32_t hidden);
int32_t at_is_cursor_hidden(int64_t handle);
void at_mark_cursor_shape(int64_t handle, int32_t shape);
int32_t at_get_cursor_shape(int64_t handle);
void at_mark_mouse_enabled(int64_t handle, int32_t enabled);
void at_mark_bracketed_paste(int64_t handle, int32_t enabled);
void at_mark_focus_events(int64_t handle, int32_t enabled);
void at_mark_enhanced_keyboard(int64_t handle, int32_t enabled);

// Size & cursor position queries (returns 0 on success, negative error code on failure)
int32_t at_query_size(int64_t handle, int32_t *out_cols, int32_t *out_rows);
int32_t at_query_cursor_position(int64_t handle, int32_t *out_col, int32_t *out_row);

// Buffered output & flush
int32_t at_buf_append_str(int64_t handle, const char *data, int64_t len);
int32_t at_buf_append_byte(int64_t handle, uint8_t byte);
int32_t at_flush(int64_t handle);

// Basic synchronous input (Phase 1)
int32_t at_read_char(int64_t handle);
int32_t at_read_line(int64_t handle, int32_t echo_input);
const char *at_read_result_str(void);

// Structured input events (Phase 2)
// Feed raw ANSI/VT bytes into a session's input queue (useful for deterministic parser tests).
int32_t at_feed_input_str(int64_t handle, const char *data, int64_t len);
// Poll next event: returns 1 if event available, 0 on timeout, <0 on error.
// timeout_ms < 0 blocks until an event arrives.
int32_t at_poll_event(int64_t handle, int64_t timeout_ms);

// Event accessors for the last event produced by at_poll_event (thread-local).
// Event kind: 1=Key, 2=Mouse, 3=Resize, 4=FocusGained, 5=FocusLost, 6=Paste
int32_t at_ev_kind(void);
// KeyCode tag:
// 1=Char, 2=Modifier, 3=Enter, 4=Tab, 5=BackTab, 6=Esc, 7=Backspace, 8=Delete,
// 9=Insert, 10=Home, 11=End, 12=PageUp, 13=PageDown, 14=Up, 15=Down, 16=Left,
// 17=Right, 18=CapsLock, 19=NumLock, 20=ScrollLock, 21=PrintScreen, 22=Pause,
// 23=Menu, 24=Function, 25=Null, 26=Unknown
int32_t at_ev_key_code_tag(void);
// For Function(n) or ModifierKey (1=LeftShift..8=RightMeta)
int32_t at_ev_key_code_arg(void);
// KeyEventKind: 1=Press, 2=Repeat, 3=Release
int32_t at_ev_key_kind(void);
// Modifiers bitmask: bit0=shift, bit1=ctrl, bit2=alt, bit3=meta
int32_t at_ev_mod_flags(void);
// ModifierSide (0=Unpressed, 1=Left, 2=Right, 3=Both, 4=Unknown)
int32_t at_ev_shift_side(void);
int32_t at_ev_ctrl_side(void);
int32_t at_ev_alt_side(void);
int32_t at_ev_meta_side(void);
// MouseEventKind: 1=Down, 2=Up, 3=Drag, 4=Move, 5=ScrollUp, 6=ScrollDown, 7=ScrollLeft, 8=ScrollRight
int32_t at_ev_mouse_kind(void);
// MouseButton: 1=Left, 2=Middle, 3=Right, 4=Back, 5=Forward
int32_t at_ev_mouse_button(void);
int32_t at_ev_col(void);
int32_t at_ev_row(void);
int32_t at_ev_click_count(void);
// String payload for KeyCode.Char(str) or Event.Paste(str)
const char *at_ev_text(void);

// Clipboard & OSC 52 (Phase 2)
// Backend: 1=Win32, 2=Wayland, 3=X11, 4=Osc52, 0=Unavailable
int32_t at_clipboard_backend(void);
int32_t at_clipboard_can_read(void);
int32_t at_clipboard_can_write(void);
int32_t at_clipboard_supports_primary(void);
// target: 0=Clipboard, 1=Primary
int32_t at_clipboard_get(int32_t target);
int32_t at_clipboard_set(const char *text, int64_t len, int32_t target);
int32_t at_clipboard_clear(int32_t target);
int32_t at_clipboard_get_osc52(int64_t handle, int64_t timeout_ms, int32_t target);
const char *at_clipboard_result_str(void);

// Base64 helpers (used by OSC 52)
int32_t at_base64_encode(const char *data, int64_t len);
int32_t at_base64_decode(const char *b64, int64_t len);

// Last error inspection (thread-local)
// Error kind codes:
// 1=Io, 2=NotATty, 3=Unsupported, 4=InvalidArgument, 5=InvalidEncoding,
// 6=ClipboardUnavailable, 7=Platform, 8=Interrupted, 9=TimedOut
int32_t at_last_error_kind(void);
const char *at_last_error_message(void);

#endif
