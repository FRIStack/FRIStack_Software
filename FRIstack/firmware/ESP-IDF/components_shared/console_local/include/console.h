#pragma once

#ifdef __cplusplus
extern "C" {
#endif

void console_init(void);
void console_register_commands(void);

/// Start the interactive console REPL (runs in its own FreeRTOS task).
///
/// This must be called after any app-specific commands have been registered.
void console_start_repl(void);

#ifdef __cplusplus
}
#endif