#pragma once

/* Copy the version while the FH config map is live. NULL resets it on reload. */
void script_log_version(const char *version);
void script_log_error(const char *message);
