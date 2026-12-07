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

#include <zephyr/kernel.h>

#include <note.h>
#include "nevm_hw_test.h"

static void logLine(const char *line)
{
    printk("%s\n", line);
}

int main(void)
{
    // note-zephyr registers note-c's hooks and I2C transport at startup.
    k_msleep(2000);
    nevm_hw_test_run("note-zephyr (note-c " NOTE_C_VERSION ")", logLine);
    return 0;
}
