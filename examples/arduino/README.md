# Arduino Example

A simple example showing how to use the Notecard Environment Variable Manager (NEVM) with Arduino.

## `arduino.ino`

This file contains the example code. Before building it, you'll first need to uncomment this line:

```c
// #define PRODUCT_UID "com.your-company:your-product-name"
```

and replace `com.your-company:your-product-name` with [the ProductUID](https://dev.blues.io/notehub/notehub-walkthrough/#finding-a-productuid) from a [Notehub](https://dev.blues.io/notehub/notehub-walkthrough/) project.

The `arduino.ino` code asks the Notecard for these environment variables every 20 seconds:

- `variable_a`
- `variable_b`
- `variable_c`

## Notehub

Navigate to your [Notehub project](https://notehub.io/projects), click the Devices tab, double-click your device, and open the Environment tab. Under "Device environment variables", set a value for each variable and click Save:

![Settings variables on Notehub](../../images/setting_vars_on_notehub.png "Settings variables on Notehub")

## Hardware

We'll be using [the Swan](https://dev.blues.io/swan/introduction-to-swan/) as our target MCU. You will also need

- Micro USB cable
- Notecard
- Cellular antenna
- Notecarrier F

You can get the Notecard, antenna, and Notecarrier F all in one bundle with the [Blues Starter Kit](https://shop.blues.io/collections/blues-starter-kits).

## Arduino IDE

Open the IDE and follow these two sections of the [Swan Quickstart](https://dev.blues.io/quickstart/swan-quickstart) to get set up for Swan development:

- [Installing STM32duino in the Arduino IDE](https://dev.blues.io/quickstart/swan-quickstart/#installing-stm32duino-in-the-arduino-ide)
- [Using STM32duino in the Arduino IDE](https://dev.blues.io/quickstart/swan-quickstart/#using-stm32duino-in-the-arduino-ide)

Then, install the Notecard Arduino library by following [these instructions](https://dev.blues.io/tools-and-sdks/firmware-libraries/arduino-library/#installation)

Navigate to File > Open > and select `arduino/arduino.ino` on your filesystem. Follow [these instructions](https://dev.blues.io/quickstart/swan-quickstart/#programming-swan-the-stlink-v3mini) to prepare the Swan for programming and click the Upload button.

Click Tools > Serial Monitor and set the baud rate to 115200 baud. The first fetch, 20 seconds after startup, should print output like this:

```none
Fetch interval lapsed. Fetching environment variables...

Callback received variable "variable_a" with value "Blues" and context 0x20000A40.
Cached values:
- variable_a has value Blues
- variable_b has value
- variable_c has value

Callback received variable "variable_b" with value "is" and context 0x20000A40.
Cached values:
- variable_a has value Blues
- variable_b has value is
- variable_c has value

Callback received variable "variable_c" with value "cool!" and context 0x20000A40.
Cached values:
- variable_a has value Blues
- variable_b has value is
- variable_c has value cool!
```

note-c also logs each `env.get` request and response, such as `{"req":"env.get","names":["variable_a","variable_b","variable_c"]}`, alongside these lines. The context address will differ on your device. Later fetches repeat these lines every 20 seconds, with the cached values filled in.

If you change the value of one of the variables on Notehub, you should see that reflected in the serial output on a later fetch:

```none
Callback received variable "variable_a" with value "IoT" and context 0x20000A40.
Cached values:
- variable_a has value IoT
- variable_b has value is
- variable_c has value cool!
```
