/*!
 * @file nevm_hw_test.h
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

#ifndef NEVM_HW_TEST_H
#define NEVM_HW_TEST_H

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*nevmHwLogFn)(const char *line);

// Runs the hardware test sequence against a Notecard that note-c is already
// set up to talk to. Every line of output goes to log. Returns the number of
// failed checks.
int nevm_hw_test_run(const char *platform, nevmHwLogFn log);

#ifdef __cplusplus
}
#endif

#endif // NEVM_HW_TEST_H
