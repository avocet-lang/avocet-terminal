#ifndef AVOCET_CONSOLE_NATIVE_H
#define AVOCET_CONSOLE_NATIVE_H

#include <stdint.h>

// Platform codes matching terminal.Platform
// 1 = Linux, 2 = Windows, 0 = Unknown
int32_t ac_platform(void);

// TTY queries
int32_t ac_is_stdin_tty(void);
int32_t ac_is_stdout_tty(void);
int32_t ac_is_stderr_tty(void);

// Terminal capability detection
// color_support: 0=Unsupported, 1=Ansi16, 2=Ansi256, 3=TrueColor
int32_t ac_detect_color_support(void);
int32_t ac_detect_enhanced_keyboard_support(void);
int32_t ac_detect_sync_output_support(void);
int32_t ac_detect_osc52_support(void);

// Session lifecycle (handle >= 1 on success, <= 0 on failure)
int64_t ac_session_begin(int32_t raw_mode);
int32_t ac_set_mode(int64_t handle, int32_t raw_mode);
void ac_restore(int64_t handle);

// Terminal state flags tracked for safe automatic restore
void ac_mark_alternate_screen(int64_t handle, int32_t enabled);
void ac_mark_cursor_hidden(int64_t handle, int32_t hidden);
int32_t ac_is_cursor_hidden(int64_t handle);
void ac_mark_cursor_shape(int64_t handle, int32_t shape);
int32_t ac_get_cursor_shape(int64_t handle);
void ac_mark_mouse_enabled(int64_t handle, int32_t enabled);
void ac_mark_bracketed_paste(int64_t handle, int32_t enabled);
void ac_mark_focus_events(int64_t handle, int32_t enabled);
void ac_mark_enhanced_keyboard(int64_t handle, int32_t enabled);

// Size & cursor position queries (returns 0 on success, negative error code on failure)
int32_t ac_query_size(int64_t handle, int32_t *out_cols, int32_t *out_rows);
int32_t ac_query_cursor_position(int64_t handle, int32_t *out_col, int32_t *out_row);

// Buffered output & flush
int32_t ac_buf_append_str(int64_t handle, const char *data, int64_t len);
int32_t ac_buf_append_byte(int64_t handle, uint8_t byte);
int32_t ac_flush(int64_t handle);

// Basic synchronous input (Phase 1)
// Returns: >0 = byte length in out_buf (use ac_read_result_str), 0 = EOF, <0 = error
int32_t ac_read_char(int64_t handle);
int32_t ac_read_line(int64_t handle, int32_t echo_input);
const char *ac_read_result_str(void);

// Last error inspection (thread-local)
// Error kind codes:
// 1=Io, 2=NotATty, 3=Unsupported, 4=InvalidArgument, 5=InvalidEncoding, 7=Platform, 8=Interrupted, 9=TimedOut
int32_t ac_last_error_kind(void);
const char *ac_last_error_message(void);

#endif
