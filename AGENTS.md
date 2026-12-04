# AGENTS.md

Guidance for AI coding agents writing firmware that uses this library to read
environment variables from a Blues Notecard. To change the library itself, see
[Working on this repository](#working-on-this-repository).

- Library: Notecard Environment Variable Manager, included with
  `#include "NotecardEnvVarManager.h"`. It is built on
  [note-c](https://github.com/blues/note-c) and sends its requests over the
  Notecard connection the firmware already set up. Set that up by following
  [note-arduino's](https://github.com/blues/note-arduino/blob/master/AGENTS.md)
  or [note-c's](https://github.com/blues/note-c/blob/master/AGENTS.md)
  `AGENTS.md`, or for Zephyr, the
  [Zephyr library guide](https://dev.blues.io/tools-and-sdks/firmware-libraries/zephyr-library.md).
- It only reads variables, with `env.get`. It has no function to set them.
- Prefer retrieval to memory. Take every request, argument and response field
  name from the Notecard API reference or the Blues Expert MCP below, never
  from training data.

## Install

- Arduino IDE: Library Manager, search for "Blues Notecard Environment
  Variable Manager". It installs note-arduino ("Blues Wireless Notecard") with
  it.
- arduino-cli:
  `arduino-cli lib install "Blues Notecard Environment Variable Manager"`
- Anything else: compile `src/NotecardEnvVarManager.c` next to note-c and add
  `src` to the include path. The source includes `"note-c/note.h"`, so the
  folder that contains the `note-c` folder must be on the include path too.
  With note-zephyr, that's `${ZEPHYR_NOTE_ZEPHYR_MODULE_DIR}`.

## Use

Create one manager after the Notecard connection is set up (after
`notecard.begin()` with note-arduino), set its callback once, and fetch. The
callback runs once per variable that is set, during the fetch. Start each fetch
from the defaults and keep the result only if the fetch succeeds, so a
variable removed in Notehub goes back to its default and a failed fetch keeps
the last good values:

```c
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include "NotecardEnvVarManager.h"

typedef struct {
    long sampleIntervalS;
    bool alarmEnabled;
} Settings;

static const Settings defaultSettings = {60, false};
static Settings settings = {60, false};
static Settings fetched;
static NotecardEnvVarManager *envVarManager = NULL;

static const char *envVars[] = {"sample_interval", "alarm_enabled"};
#define NUM_ENV_VARS (sizeof(envVars) / sizeof(envVars[0]))

static void onEnvVar(const char *var, const char *val, void *ctx)
{
    Settings *s = (Settings *)ctx;

    if (strcmp(var, "sample_interval") == 0) {
        char *end;
        long interval = strtol(val, &end, 10);
        if (end != val && *end == '\0' && interval >= 10 && interval <= 3600) {
            s->sampleIntervalS = interval;
        }
    } else if (strcmp(var, "alarm_enabled") == 0) {
        if (strcmp(val, "true") == 0) {
            s->alarmEnabled = true;
        } else if (strcmp(val, "false") == 0) {
            s->alarmEnabled = false;
        }
    }
}

// Once, after the Notecard connection is set up.
bool settingsInit(void)
{
    envVarManager = NotecardEnvVarManager_alloc();
    return envVarManager != NULL
           && NotecardEnvVarManager_setEnvVarCb(envVarManager, onEnvVar,
                   &fetched) == NEVM_SUCCESS;
}

// At startup, then on a timer or after ATTN fires (see below).
void settingsRefresh(void)
{
    fetched = defaultSettings;
    if (NotecardEnvVarManager_fetch(envVarManager, envVars, NUM_ENV_VARS)
            == NEVM_SUCCESS) {
        settings = fetched;
    }
}
```

- Every function except `NotecardEnvVarManager_alloc()` and
  `NotecardEnvVarManager_free()` returns `NEVM_SUCCESS` or `NEVM_FAILURE`.
  Check it.
- The callback's `var` and `val` are never `NULL`, and are freed when the fetch
  returns. Copy any string you keep, with `strlcpy()` into a buffer of your
  own.
- Values are strings. A variable that an `env.template` declares as a number
  or boolean arrives as its JSON text, such as `"42"`, `"23.5"` or `"true"`.
  Parse numbers with `strtol()` or `strtod()`, require the end pointer to reach
  the end of the string, check the range, and ignore a value that fails.
- To fetch every variable, pass `NULL` and `NEVM_ENV_VAR_ALL`.

## When to fetch

Each fetch is one `env.get` request. Fetch at startup, and after that:

- On a timer, as often as a value could need to change.
- Or when Notecard says something changed: arm `ATTN` with a `card.attn`
  request with `"mode": "arm,env"`, and when the pin goes high, fetch and
  re-arm. This lets a sleeping host wake only for a change.

To poll cheaply on a timer, use `NotecardEnvVarManager_fetchIfModified()`.
It first asks Notecard with `env.modified` and skips the fetch if no variable
has changed since its last successful call. It returns `NEVM_SUCCESS` whether
or not it fetched, so keep the result only when its `fetched` argument comes
back `true`:

```c
void settingsRefreshIfModified(void)
{
    fetched = defaultSettings;
    bool didFetch = false;
    if (NotecardEnvVarManager_fetchIfModified(envVarManager, envVars,
            NUM_ENV_VARS, &didFetch) == NEVM_SUCCESS && didFetch) {
        settings = fetched;
    }
}
```

## Don't

- Don't name the callback `envVarCb`. That's the library's typedef for it.
- Don't use `atoi()` or `atof()` on values. They accept text like `"10min"`.
- Don't keep `var` or `val` after the callback returns.
- Don't free the manager from inside the callback.
- Don't pass `0` or `NULL` entries in the names array. Use `NEVM_ENV_VAR_ALL`
  to fetch everything.
- Don't fetch on every pass through the main loop.
- Don't treat `NEVM_SUCCESS` from `fetchIfModified()` as "fetched". Check its
  `fetched` argument, or a skipped call resets settings to their defaults.
- Don't use `env.set`; it is deprecated. Set environment variables in Notehub,
  or send `env.default` with note-c to give one a default value.
- On Notecard for LoRa, Notecard for Skylo in NTN mode, or a Notecard paired
  with Starnote, don't fetch a variable that isn't declared with
  `env.template`. Only templated variables reach those devices.

## Notecard API

Notecard requests change with Notecard firmware. Look up each one you use:

- Blues Expert MCP, `https://mcp.blues.io/expert/mcp` (no sign-in): read a
  request's arguments with `api_docs`, and check every request you write with
  `api_validate` before you put it in code.
- [Notecard API reference](https://dev.blues.io/api-reference/notecard-api.md),
  with one page per category, such as `env`, `card` and `hub`.

## Docs and tools

- Library guide: <https://dev.blues.io/tools-and-sdks/firmware-libraries/environment-variable-manager.md>.
  Any dev.blues.io page has a markdown twin: append `.md` to its URL.
- [Understanding Environment Variables](https://dev.blues.io/guides-and-tutorials/notecard-guides/understanding-environment-variables.md):
  where variables are set, their precedence, and templates.
- Examples: [Arduino](https://github.com/blues/notecard-env-var-manager/tree/main/examples/arduino)
  and [Zephyr](https://github.com/blues/notecard-env-var-manager/tree/main/non_arduino_examples/zephyr).
- Where sources disagree, `NotecardEnvVarManager.h` and the README decide this
  library's API, and the Notecard API reference decides request names and
  arguments.

## Working on this repository

Only when changing this library's own source, tests or CI:

- Run `./scripts/run_unit_tests.sh` (add `--mem-check` for Valgrind) and
  format with `./scripts/run_astyle.sh` before opening a pull request.
- The library must still build with note-c releases older than v2.2.1, such
  as the one the Zephyr example pins. Don't rely on newer note-c symbols, like
  `JINTEGER`, without a fallback.
- [`test/hardware`](test/hardware/README.md) runs the library on a Swan and
  Notecard; run it after changing how the library talks to Notecard.
