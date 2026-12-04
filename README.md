[![Coverage Status](https://coveralls.io/repos/github/blues/notecard-env-var-manager/badge.svg?branch=main)](https://coveralls.io/github/blues/notecard-env-var-manager?branch=main)

# Notecard Environment Variable Manager

This is a C library for fetching environment variables from a [Notecard](https://blues.io/products/notecard/).

## Dependencies

This library uses [note-c](https://github.com/blues/note-c) to communicate with the Notecard.

## Usage

The core of the library is the `NotecardEnvVarManager` object. To create a `NotecardEnvVarManager`, call `NotecardEnvVarManager_alloc`:

```c
NotecardEnvVarManager *manager = NotecardEnvVarManager_alloc();
if (manager == NULL) {
    // Handle failed allocation.
}
```

If successful, `NotecardEnvVarManager_alloc` returns a pointer to a `NotecardEnvVarManager`. This is an opaque struct; users are not intended to access the members of the struct directly. To free manager's memory, call `NotecardEnvVarManager_free`:

```c
NotecardEnvVarManager_free(manager);
```

After allocating a manager, fetch environment variables by calling `NotecardEnvVarManager_fetch` with an array of C-strings indicating the variables of interest:

```c
const char *vars[] = {
    "variable_a",
    "variable_b",
    "variable_c"
};
const size_t numVars = sizeof(vars) / sizeof(vars[0]);

int ret = NotecardEnvVarManager_fetch(manager, vars, numVars);
if (ret != NEVM_SUCCESS) {
    // Handle failure.
}
```

`vars` must not contain NULL entries, and `numVars` must be greater than 0 (to fetch every variable, see [`NEVM_ENV_VAR_ALL`](#nevm_env_var_all)). This function returns `NEVM_SUCCESS` on success and `NEVM_FAILURE` on failure. It makes an `env.get` request to the Notecard for the specified variables and calls a user-provided callback on each variable:value pair in the response. This callback must have the following signature:

```c
typedef void (*envVarCb)(const char *var, const char *val, void *ctx);
```

To set the callback, call `NotecardEnvVarManager_setEnvVarCb`. This function also allows the user to set a pointer to an arbitrary "user context," which will be passed to the callback by the manager. In the example below, the user context is a pointer to a struct used to cache the values of environment variables.

```c
typedef struct {
    int valueA;
    int valueB;
    int valueC;
} EnvVarCache;

void envVarManagerCb(const char *var, const char *val, void *userCtx)
{
    // Cast the userCtx to the appropriate type.
    EnvVarCache *cache = (EnvVarCache *)userCtx;

    if (strcmp(var, "variable_a") == 0) {
        printf("variable_a has value %s\n", val);
        cache->valueA = atoi(val);
    }
    else if (strcmp(var, "variable_b") == 0) {
        printf("variable_b has value %s\n", val);
        cache->valueB = atoi(val);
    }
    else if (strcmp(var, "variable_c") == 0) {
        printf("variable_c has value %s\n", val);
        cache->valueC = atoi(val);
    }
}

int main(void)
{
    EnvVarCache myCache;
    if (NotecardEnvVarManager_setEnvVarCb(manager, envVarManagerCb, &myCache) != NEVM_SUCCESS)
    {
        // Handle failure.
    }
}
```

`NotecardEnvVarManager_setEnvVarCb` returns `NEVM_SUCCESS` on success and `NEVM_FAILURE` on failure.

If a requested environment variable doesn't exist, the Notecard doesn't return it, and the callback isn't called for it. If none of the requested variables exist, the callback isn't called at all and `NotecardEnvVarManager_fetch` still returns `NEVM_SUCCESS`.

The callback's `var` and `val` parameters are never NULL. Values are normally strings. If an [`env.template`](https://dev.blues.io/api-reference/notecard-api/env-requests/latest/#env-template) gives a variable a number or boolean type, its value is passed as JSON text, such as `"42"`, `"23.5"` or `"true"`. Values of any other type are skipped.

The callback may call `NotecardEnvVarManager_setEnvVarCb`. The rest of the values from the current fetch still go to the callback that was set when the fetch started, and the new callback is used from the next fetch on. The callback must not free the manager.

### `NEVM_ENV_VAR_ALL`

`NotecardEnvVarManager_fetch` supports a special value for the number of variables, `NEVM_ENV_VAR_ALL`. Using this value will cause ALL environment variables to be fetched from the Notecard (i.e. an `env.get` request with no `names` field will be made).

```c
// Fetch all environment variables.
int ret = NotecardEnvVarManager_fetch(manager, NULL, NEVM_ENV_VAR_ALL);
if (ret != NEVM_SUCCESS) {
    // Handle failure.
}
```

### Fetching only when something has changed

`NotecardEnvVarManager_fetchIfModified` takes the same arguments as `NotecardEnvVarManager_fetch`, plus an optional `bool *fetched`, but first asks the Notecard (with an [`env.modified`](https://dev.blues.io/api-reference/notecard-api/env-requests/latest/#env-modified) request) when any environment variable last changed. If nothing has changed since this manager's last successful `NotecardEnvVarManager_fetchIfModified`, it returns `NEVM_SUCCESS` without fetching or calling the callback. The first call always fetches.

`fetched` tells you which happened. It's set to `true` only when the call fetched and the fetch succeeded, so the callback received the current values, and to `false` otherwise. Pass `NULL` if you don't need it.

The callback isn't called for a variable that isn't set, so to have a variable that's removed go back to its default, start from the defaults before each call and keep the result only when `fetched` is `true`. In the example below, the callback writes to `pending`, the context pointer it was given:

```c
// Call periodically. The callback only runs after a change, and then only
// for the requested variables that exist.
pending = defaults;
bool fetched = false;
int ret = NotecardEnvVarManager_fetchIfModified(manager, vars, numVars, &fetched);
if (ret != NEVM_SUCCESS) {
    // Handle failure. The current settings are unchanged.
} else if (fetched) {
    settings = pending;
}
```

The check covers the whole environment: a change to any variable, including ones not in `vars`, causes a fetch. If you change `vars` between calls, call `NotecardEnvVarManager_fetch` once to pick up the new variables' values. Setting a new callback with `NotecardEnvVarManager_setEnvVarCb` makes the next call fetch.

The Notecard reports the modified time in whole seconds, so a change made in the same second as an earlier one, after that earlier one was fetched, isn't seen until another change is made.

With note-c releases older than v2.2.1, on platforms where `double` is only 32 bits (such as AVR), note-c can't read the modified time exactly. There, `NotecardEnvVarManager_fetchIfModified` behaves like `NotecardEnvVarManager_fetch` and always fetches.

## Examples

The `non_arduino_examples` directory contains all non-Arduino examples of how to use this library, while `examples` contains solely the Arduino examples. [The Arduino library specification requires that the folder containing Arduino examples specifically be named "examples"](https://arduino.github.io/arduino-cli/0.33/library-specification/#library-examples), hence this separation.

## Using with AI coding agents

[AGENTS.md](AGENTS.md) tells AI coding agents how to use this library: setup, reading settings safely, when to fetch, and mistakes to avoid. Agents don't read a dependency's instruction files on their own, so add this line to your project's `AGENTS.md`:

    Before writing code that reads Notecard environment variables, follow @<path>/AGENTS.md

With the Arduino IDE or arduino-cli, `<path>` is `~/Documents/Arduino/libraries/Blues_Notecard_Environment_Variable_Manager` on macOS and Windows, or `~/Arduino/libraries/Blues_Notecard_Environment_Variable_Manager` on Linux; that folder is outside your project, so Claude Code asks once before loading it. Otherwise, it's where you put this library in your project. Put a backslash before each space in the path: an unescaped space ends the path, and Claude Code skips a path it can't find without saying so.

Claude Code loads the file when the session starts. Codex, Cursor and GitHub Copilot see the line as an instruction to read the file. If your project also has a `CLAUDE.md`, Claude Code reads it instead of `AGENTS.md`, so make sure it contains the line `@AGENTS.md`.

For Notecard API docs and request validation, also connect the [Blues Expert MCP](https://dev.blues.io/tools-and-sdks/generative-ai-tools/blues-expert-mcp/).

## Unit Tests

### Dependencies

- [CMake](https://cmake.org/) 3.20 or later
- [Catch2](https://github.com/catchorg/Catch2)
- [lcov](https://github.com/linux-test-project/lcov) (optional; used for coverage reporting)

note-c is downloaded from GitHub as part of the CMake build, so you don't need to download it up front. You can also download and build Catch2 from GitHub instead of installing it up front by adding `-DNEVM_BUILD_CATCH=1` to your `cmake` command.

### Running the Tests

From the root directory, run this script:

```bash
./scripts/run_unit_tests.sh
```

#### Check for Memory Errors

```bash
./scripts/run_unit_tests.sh --mem-check
```

#### Generate Coverage Data

```bash
./scripts/run_unit_tests.sh --coverage
```

## Hardware Tests

[`test/hardware`](test/hardware) has tests that run the library on a Swan and Notecard, built with note-arduino, with Zephyr (using note-c directly and using note-zephyr) and bare-metal with note-c. See [its README](test/hardware/README.md) for the hardware, software and steps.
