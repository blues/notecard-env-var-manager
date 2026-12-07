/*!
 * @file arduino.ino
 *
 * Written by the Blues Inc. team.
 *
 * Copyright (c) 2026 Blues Inc. MIT License. Use of this source code is
 * governed by licenses granted by the copyright holder including that found in
 * the
 * <a href="https://github.com/blues/note-c/blob/master/LICENSE">LICENSE</a>
 * file.
 *
 */

#include <Notecard.h>

#include "nevm_hw_test.h"

// LPUART1 goes to the STLINK-V3MINI's virtual COM port.
Uart vcp(PIN_VCP_RX, PIN_VCP_TX);
Notecard notecard;

static void logLine(const char *line)
{
    vcp.println(line);
    vcp.flush();
}

void setup()
{
    vcp.begin(115200);
    delay(3000);
    notecard.begin();
    nevm_hw_test_run("note-arduino " NOTE_ARDUINO_VERSION " (note-c " NOTE_C_VERSION ")", logLine);
}

void loop()
{
    delay(1000);
}
