/*!
 * @file nevm_hw_test.c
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

#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "note-c/note.h"
#include "NotecardEnvVarManager.h"
#include "nevm_hw_test.h"

#define VAR_A       "nevm_hwt_a"
#define VAR_B       "nevm_hwt_b"
#define VAR_MISSING "nevm_hwt_missing"
#define VAR_CLOUD   "nevm_hwt_cloud"

#define MAX_CALLS 64
#define MAX_STR   64
#define CLOUD_TIMEOUT_MS (15UL * 60UL * 1000UL)
#define CLOUD_POLL_MS    15000UL

typedef struct {
    char var[MAX_STR];
    char val[MAX_STR];
    void *ctx;
} Call;

static Call calls[MAX_CALLS];
static int numCalls;
static int replacingCalls;
static int replacementCalls;
static int ctxA;
static int ctxB;
static nevmHwLogFn logFn;
static int passes;
static int fails;
static NotecardEnvVarManager *man;
static char logBuf[1024];

static void logf_(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(logBuf, sizeof(logBuf), fmt, ap);
    va_end(ap);
    logFn(logBuf);
}

static void check(bool ok, const char *name)
{
    if (ok) {
        ++passes;
    } else {
        ++fails;
    }
    logf_("%s %s", ok ? "PASS" : "FAIL", name);
}

static void copyStr(char *dst, const char *src)
{
    if (src == NULL) {
        src = "<NULL>";
    }
    strncpy(dst, src, MAX_STR - 1);
    dst[MAX_STR - 1] = '\0';
}

static void resetCalls(void)
{
    numCalls = 0;
    replacingCalls = 0;
    replacementCalls = 0;
    memset(calls, 0, sizeof(calls));
}

static void recordCb(const char *var, const char *val, void *ctx)
{
    if (numCalls < MAX_CALLS) {
        copyStr(calls[numCalls].var, var);
        copyStr(calls[numCalls].val, val);
        calls[numCalls].ctx = ctx;
    }
    ++numCalls;
}

static void replacementCb(const char *var, const char *val, void *ctx)
{
    ++replacementCalls;
    recordCb(var, val, ctx);
}

static void replacingCb(const char *var, const char *val, void *ctx)
{
    ++replacingCalls;
    recordCb(var, val, ctx);
    NotecardEnvVarManager_setEnvVarCb(man, replacementCb, &ctxB);
}

static void clearingCb(const char *var, const char *val, void *ctx)
{
    recordCb(var, val, ctx);
    NotecardEnvVarManager_setEnvVarCb(man, NULL, NULL);
}

static const char *valueOf(const char *var)
{
    for (int i = 0; i < numCalls && i < MAX_CALLS; ++i) {
        if (strcmp(calls[i].var, var) == 0) {
            return calls[i].val;
        }
    }
    return NULL;
}

static bool hasValue(const char *var, const char *val)
{
    const char *v = valueOf(var);
    return v != NULL && strcmp(v, val) == 0;
}

static bool allCtx(void *ctx)
{
    for (int i = 0; i < numCalls && i < MAX_CALLS; ++i) {
        if (calls[i].ctx != ctx) {
            return false;
        }
    }
    return true;
}

static bool noNulls(void)
{
    for (int i = 0; i < numCalls && i < MAX_CALLS; ++i) {
        if (strcmp(calls[i].var, "<NULL>") == 0 ||
                strcmp(calls[i].val, "<NULL>") == 0) {
            return false;
        }
    }
    return true;
}

static void logCalls(void)
{
    for (int i = 0; i < numCalls && i < MAX_CALLS; ++i) {
        logf_("  cb %s=\"%s\"", calls[i].var, calls[i].val);
    }
}

static void logRequest(const char *label, const char *reqName)
{
    J *rsp = NoteRequestResponse(NoteNewRequest(reqName));
    char *s = (rsp != NULL) ? JPrintUnformatted(rsp) : NULL;
    logf_("INFO %s %s", label, (s != NULL) ? s : "<no response>");
    if (s != NULL) {
        NoteFree(s);
    }
    NoteDeleteResponse(rsp);
}

static bool envDefault(const char *name, const char *text)
{
    J *req = NoteNewRequest("env.default");
    if (req == NULL) {
        return false;
    }
    JAddStringToObject(req, "name", name);
    if (text != NULL) {
        JAddStringToObject(req, "text", text);
    }
    J *rsp = NoteRequestResponse(req);
    bool ok = (rsp != NULL) && !NoteResponseError(rsp);
    if (rsp != NULL && NoteResponseError(rsp)) {
        logf_("  env.default %s error: %s", name, JGetString(rsp, "err"));
    }
    NoteDeleteResponse(rsp);
    return ok;
}

static bool notecardReady(void)
{
    for (int i = 0; i < 40; ++i) {
        J *rsp = NoteRequestResponse(NoteNewRequest("card.version"));
        bool ok = (rsp != NULL) && !NoteResponseError(rsp);
        NoteDeleteResponse(rsp);
        if (ok) {
            return true;
        }
        NoteDelayMs(500);
    }
    return false;
}

typedef enum {
    PRODUCT_SET,
    PRODUCT_NOT_SET,
    PRODUCT_UNKNOWN
} ProductState;

static ProductState productState(void)
{
    J *rsp = NoteRequestResponse(NoteNewRequest("hub.get"));
    ProductState state = PRODUCT_UNKNOWN;
    if (rsp != NULL && !NoteResponseError(rsp)) {
        state = (JGetString(rsp, "product")[0] != '\0') ? PRODUCT_SET :
                PRODUCT_NOT_SET;
    }
    NoteDeleteResponse(rsp);
    return state;
}

static void cloudTest(void)
{
    static const char *cloud[] = {VAR_CLOUD};
    char before[MAX_STR];

    ProductState product = productState();
    if (product == PRODUCT_NOT_SET) {
        logf_("SKIP cloud test: the Notecard has no ProductUID");
        return;
    }
    check(product == PRODUCT_SET, "hub.get answers before the cloud test");
    if (product != PRODUCT_SET) {
        return;
    }

    NotecardEnvVarManager_setEnvVarCb(man, recordCb, &ctxA);
    resetCalls();
    bool fetched = false;
    int r = NotecardEnvVarManager_fetchIfModified(man, cloud, 1, &fetched);
    copyStr(before, valueOf(VAR_CLOUD) != NULL ? valueOf(VAR_CLOUD) : "");
    check(r == NEVM_SUCCESS, "fetchIfModified reads the cloud variable's current value");

    logf_("HOST_ACTION set device env var %s in Notehub to a value other than \"%s\"",
          VAR_CLOUD, before);

    uint32_t start = NoteGetMs();
    int polls = 0;
    int skipped = 0;
    bool got = false;
    while (NoteGetMs() - start < CLOUD_TIMEOUT_MS) {
        NoteRequest(NoteNewRequest("hub.sync"));
        NoteDelayMs(CLOUD_POLL_MS);

        resetCalls();
        r = NotecardEnvVarManager_fetchIfModified(man, cloud, 1, &fetched);
        ++polls;
        if (r == NEVM_SUCCESS && !fetched) {
            ++skipped;
        }
        const char *v = valueOf(VAR_CLOUD);
        if (r == NEVM_SUCCESS && v != NULL && strcmp(v, before) != 0) {
            got = true;
            logf_("  received %s=\"%s\" after %lu s (%d polls, %d skipped the fetch)",
                  VAR_CLOUD, v, (unsigned long)((NoteGetMs() - start) / 1000),
                  polls, skipped);
            break;
        }
        if (polls % 4 == 0) {
            logf_("  still waiting for %s (%lu s, %d polls, %d skipped the fetch)",
                  VAR_CLOUD, (unsigned long)((NoteGetMs() - start) / 1000),
                  polls, skipped);
        }
    }
    check(got, "fetchIfModified picks up a change made in Notehub");

    resetCalls();
    r = NotecardEnvVarManager_fetchIfModified(man, cloud, 1, &fetched);
    check(r == NEVM_SUCCESS && !fetched && numCalls == 0,
          "fetchIfModified skips again after delivering the Notehub change");
}

int nevm_hw_test_run(const char *platform, nevmHwLogFn log)
{
    static const char *named[] = {VAR_A, VAR_B, VAR_MISSING};
    static const char *missingOnly[] = {VAR_MISSING};
    static const char *nullEntry[] = {VAR_A, NULL};
    const size_t numNamed = sizeof(named) / sizeof(named[0]);
    bool fetched = false;
    int r;

    logFn = log;
    passes = 0;
    fails = 0;

    logf_("BEGIN notecard-env-var-manager hardware test on %s", platform);

    bool ready = notecardReady();
    check(ready, "Notecard answers card.version");
    if (!ready) {
        goto done;
    }
    logRequest("card.version", "card.version");
    logRequest("hub.get", "hub.get");
    logRequest("card.time", "card.time");
    logRequest("env.modified", "env.modified");

    check(envDefault(VAR_A, "alpha") && envDefault(VAR_B, "beta") &&
          envDefault(VAR_MISSING, NULL), "set the test variables with env.default");
    logRequest("env.modified after env.default", "env.modified");

    man = NotecardEnvVarManager_alloc();
    check(man != NULL, "alloc returns a manager");
    if (man == NULL) {
        goto done;
    }

    // No callback set yet.
    check(NotecardEnvVarManager_fetch(man, named, numNamed) == NEVM_SUCCESS,
          "fetch with no callback succeeds");
    fetched = true;
    check(NotecardEnvVarManager_fetchIfModified(man, named, numNamed, &fetched) == NEVM_SUCCESS &&
          !fetched, "fetchIfModified with no callback succeeds without fetching");

    // Argument checks.
    check(NotecardEnvVarManager_fetch(NULL, named, numNamed) == NEVM_FAILURE &&
          NotecardEnvVarManager_fetchIfModified(NULL, named, numNamed, NULL) == NEVM_FAILURE &&
          NotecardEnvVarManager_setEnvVarCb(NULL, recordCb, NULL) == NEVM_FAILURE,
          "a NULL manager is rejected");
    check(NotecardEnvVarManager_setEnvVarCb(man, recordCb, &ctxA) == NEVM_SUCCESS,
          "setEnvVarCb succeeds");
    check(NotecardEnvVarManager_fetch(man, NULL, numNamed) == NEVM_FAILURE &&
          NotecardEnvVarManager_fetch(man, named, 0) == NEVM_FAILURE &&
          NotecardEnvVarManager_fetch(man, nullEntry, 2) == NEVM_FAILURE &&
          NotecardEnvVarManager_fetchIfModified(man, named, 0, NULL) == NEVM_FAILURE,
          "invalid vars arguments are rejected");

    // fetch.
    resetCalls();
    r = NotecardEnvVarManager_fetch(man, named, numNamed);
    logCalls();
    check(r == NEVM_SUCCESS && numCalls == 2 && hasValue(VAR_A, "alpha") &&
          hasValue(VAR_B, "beta") && allCtx(&ctxA) && noNulls(),
          "fetch delivers the named variables that exist, with the context");

    resetCalls();
    r = NotecardEnvVarManager_fetch(man, NULL, NEVM_ENV_VAR_ALL);
    logf_("  NEVM_ENV_VAR_ALL delivered %d variables", numCalls);
    check(r == NEVM_SUCCESS && hasValue(VAR_A, "alpha") && hasValue(VAR_B, "beta") &&
          valueOf(VAR_MISSING) == NULL && noNulls(),
          "fetch with NEVM_ENV_VAR_ALL delivers every variable");

    resetCalls();
    r = NotecardEnvVarManager_fetch(man, missingOnly, 1);
    check(r == NEVM_SUCCESS && numCalls == 0,
          "fetch succeeds without callbacks when no requested variable exists");

    // fetchIfModified with local changes.
    resetCalls();
    r = NotecardEnvVarManager_fetchIfModified(man, named, numNamed, &fetched);
    check(r == NEVM_SUCCESS && fetched && numCalls == 2,
          "fetchIfModified fetches on the first call");

    resetCalls();
    r = NotecardEnvVarManager_fetchIfModified(man, named, numNamed, &fetched);
    check(r == NEVM_SUCCESS && !fetched && numCalls == 0,
          "fetchIfModified skips the fetch when nothing changed");

    // The modified time has one-second resolution.
    NoteDelayMs(1500);
    check(envDefault(VAR_A, "alpha2"), "change a variable with env.default");
    logRequest("env.modified after the change", "env.modified");

    resetCalls();
    r = NotecardEnvVarManager_fetchIfModified(man, named, numNamed, &fetched);
    logCalls();
    check(r == NEVM_SUCCESS && fetched && hasValue(VAR_A, "alpha2") &&
          hasValue(VAR_B, "beta"), "fetchIfModified fetches after a local change");

    resetCalls();
    r = NotecardEnvVarManager_fetchIfModified(man, named, numNamed, &fetched);
    check(r == NEVM_SUCCESS && !fetched && numCalls == 0,
          "fetchIfModified skips again once the change is delivered");

    // A fetch that returns no variables still reports that it fetched, so a
    // caller can tell it apart from a skipped call.
    NoteDelayMs(1500);
    bool changed = envDefault(VAR_A, "alpha3");
    resetCalls();
    r = NotecardEnvVarManager_fetchIfModified(man, missingOnly, 1, &fetched);
    check(changed && r == NEVM_SUCCESS && fetched && numCalls == 0,
          "fetchIfModified reports a fetch that returns no variables");

    // Callback changes.
    NotecardEnvVarManager_setEnvVarCb(man, recordCb, &ctxB);
    resetCalls();
    r = NotecardEnvVarManager_fetchIfModified(man, named, numNamed, &fetched);
    check(r == NEVM_SUCCESS && fetched && numCalls == 2 && allCtx(&ctxB),
          "a new callback makes the next fetchIfModified fetch, with the new context");

    NotecardEnvVarManager_setEnvVarCb(man, replacingCb, &ctxA);
    resetCalls();
    r = NotecardEnvVarManager_fetchIfModified(man, named, numNamed, &fetched);
    check(r == NEVM_SUCCESS && fetched && replacingCalls == 2 && replacementCalls == 0,
          "a callback replaced during delivery still gets the rest of that fetch");

    resetCalls();
    r = NotecardEnvVarManager_fetchIfModified(man, named, numNamed, &fetched);
    check(r == NEVM_SUCCESS && fetched && replacementCalls == 2 && allCtx(&ctxB),
          "the replacement callback gets the values on the next fetchIfModified");

    resetCalls();
    r = NotecardEnvVarManager_fetchIfModified(man, named, numNamed, &fetched);
    check(r == NEVM_SUCCESS && !fetched && numCalls == 0,
          "fetchIfModified then skips again");

    NotecardEnvVarManager_setEnvVarCb(man, clearingCb, &ctxA);
    resetCalls();
    r = NotecardEnvVarManager_fetch(man, named, numNamed);
    check(r == NEVM_SUCCESS && numCalls == 2,
          "a callback cleared during delivery still gets the rest of that fetch");

    resetCalls();
    r = NotecardEnvVarManager_fetchIfModified(man, named, numNamed, &fetched);
    check(r == NEVM_SUCCESS && !fetched && numCalls == 0,
          "fetchIfModified does nothing once the callback is cleared");

    cloudTest();

    check(envDefault(VAR_A, NULL) && envDefault(VAR_B, NULL),
          "remove the test variables");
    NotecardEnvVarManager_free(man);
    man = NULL;

done:
    logf_("RESULT %s pass=%d fail=%d", platform, passes, fails);
    logf_("END");
    return fails;
}
