/*!
 * @file main.c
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

#include <stdlib.h>
#include <zephyr/kernel.h>

#include "note-c/note.h"
#include "note_c_hooks.h"
#include "nevm_hw_test.h"

static void logLine(const char *line)
{
    printk("%s\n", line);
}

int main(void)
{
    k_msleep(2000);
    NoteSetFnDefault(malloc, free, platform_delay, platform_millis);
    NoteSetFnI2C(NOTE_I2C_ADDR_DEFAULT, NOTE_I2C_MAX_DEFAULT, note_i2c_reset,
                 note_i2c_transmit, note_i2c_receive);
    nevm_hw_test_run("Zephyr + the Zephyr example's note-c and hooks", logLine);
    return 0;
}
