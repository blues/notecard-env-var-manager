# Hardware Tests

These tests run the library on a real Swan and Notecard, built four ways:

| Target | What it uses |
| - | - |
| `arduino` | [note-arduino](https://github.com/blues/note-arduino) and the Arduino STM32 core |
| `zephyr_note_c` | Zephyr with the note-c and hooks from the [Zephyr example](../../non_arduino_examples/zephyr) |
| `note_zephyr` | Zephyr with the [note-zephyr](https://github.com/blues/note-zephyr) module |
| `bare_metal` | The STM32L4 HAL and the latest [note-c](https://github.com/blues/note-c) release, with no RTOS |

Every target runs the same checks, in [`common/nevm_hw_test.c`](common/nevm_hw_test.c), against the Notecard:

- `fetch` for named variables, a missing variable and `NEVM_ENV_VAR_ALL`, plus argument checks.
- `fetchIfModified` skipping when nothing has changed and fetching after a change made with `env.default`, and its `fetched` flag reporting which happened.
- Setting, replacing and clearing the callback, including from inside the callback.
- `fetchIfModified` picking up a change made in Notehub.

The tests create the `env.default` variables `nevm_hwt_a` and `nevm_hwt_b` and remove them at the end. On Notecards that sync with Notehub, the defaults show up in Notehub until the next sync after they're removed. The tests don't change the Notecard's `hub.set` configuration.

## Hardware

- A Swan, connected to the Notecard over I2C (for example on a Notecarrier).
- A Notecard Cell, Cell+WiFi or WiFi. On Notecard for LoRa, Notecard for Skylo in NTN mode, or a Notecard paired with Starnote, environment variables have to be declared with [`env.template`](https://dev.blues.io/api-reference/notecard-api/env-requests/latest/#env-template) first, which the tests don't do, so they aren't supported there.
- An STLINK-V3MINI connected to the Swan. It's used to flash the firmware, and its virtual COM port carries the test output (LPUART1, 115200 baud).
- For the Notehub test, the Notecard must have a ProductUID and be able to connect. Without a ProductUID, that test is skipped.

## Software

- Python 3 with [pyserial](https://pypi.org/project/pyserial/).
- [STM32CubeProgrammer](https://www.st.com/en/development-tools/stm32cubeprog.html). The runner looks for `STM32_Programmer_CLI` on the `PATH`, then in its default macOS location. Use `--programmer` to point to it elsewhere.
- `arduino` and `bare_metal`: [arduino-cli](https://arduino.github.io/arduino-cli/) with the STM32 core and note-arduino installed. `bare_metal` builds with the GCC, HAL and CMSIS that the STM32 core installs.

  ```sh
  arduino-cli core install STMicroelectronics:stm32 --additional-urls https://github.com/stm32duino/BoardManagerFiles/raw/main/package_stmicroelectronics_index.json
  arduino-cli lib install "Blues Wireless Notecard"
  ```

- `zephyr_note_c` and `note_zephyr`: Docker, and the Zephyr example's image. On Apple silicon, add `--build-arg HOST_ARCH=aarch64`.

  ```sh
  docker build -t nevm-zephyr-west non_arduino_examples/zephyr
  ```

## Running

From the root of the repository:

```sh
python3 test/hardware/run_hw_tests.py --port /dev/cu.usbmodem<N>
```

`--port` is the STLINK-V3MINI's virtual COM port. Use `--targets` to run some of the targets, for example `--targets arduino,bare_metal`.

For each target, the runner builds the firmware into `build/hw`, flashes it, and prints the test output. note-zephyr and note-c are downloaded into `build/hw/deps` at the versions pinned in `run_hw_tests.py`. At the end, it prints a summary and exits with a non-zero status if any check failed.

The `note_zephyr` build warns that `CONFIG_BLUES_NOTEHUB_PRODUCT_UID` isn't set. That's expected: the tests use whatever ProductUID the Notecard already has.

### The Notehub test

Partway through, each target waits up to 15 minutes for the device environment variable `nevm_hwt_cloud` to change in Notehub. To make the change automatically, set `NOTEHUB_TOKEN` to a [Notehub personal access token](https://dev.blues.io/api-reference/notehub-api/#personal-access-tokens) with at least the developer role on the Notecard's project. The runner then sets the variable when the firmware asks for it. At the end, it puts back the device's previous value of `nevm_hwt_cloud`, or deletes the variable if the device didn't have one.

```sh
NOTEHUB_TOKEN=<token> python3 test/hardware/run_hw_tests.py --port /dev/cu.usbmodem<N>
```

Without a token, the runner prints when to change the variable, and you change it in Notehub yourself.

### Reading the output

Each check prints a `PASS` or `FAIL` line, and each target ends with a line like:

```none
RESULT note-arduino 1.8.5 (note-c 2.5.6) pass=28 fail=0
```

The firmware also prints the Notecard's `card.version`, `hub.get`, `card.time` and `env.modified` responses at the start, to help with debugging.
