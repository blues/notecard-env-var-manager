/*!
 * @file NotecardEnvVarManager_setEnvVarCb_test.cpp
 *
 * Written by the Blues Inc. team.
 *
 * Copyright (c) 2023 Blues Inc. MIT License. Use of this source code is
 * governed by licenses granted by the copyright holder including that found in
 * the
 * <a href="https://github.com/blues/note-c/blob/master/LICENSE">LICENSE</a>
 * file.
 *
 */

#ifdef NEVM_TEST

#include <catch2/catch_test_macros.hpp>
#include "fff.h"

#include "note-c/note.h"

#include "NotecardEnvVarManager.h"

DEFINE_FFF_GLOBALS
FAKE_VALUE_FUNC(J *, NoteRequestResponse, J *)

namespace
{

uint32_t userCtxA = 42;
uint32_t userCtxB = 43;
int cbACalls;
int cbBCalls;
void *lastCtx;

void userCbA(const char *var, const char *val, void *ctx)
{
    (void)var;
    (void)val;
    ++cbACalls;
    lastCtx = ctx;
}

void userCbB(const char *var, const char *val, void *ctx)
{
    (void)var;
    (void)val;
    ++cbBCalls;
    lastCtx = ctx;
}

J *NoteRequestResponse_oneVar(J *req)
{
    JDelete(req);
    return JParse("{\"body\":{\"var_a\":\"val_a\"}}");
}

TEST_CASE("NotecardEnvVarManager_setEnvVarCb")
{
    RESET_FAKE(NoteRequestResponse);
    NoteRequestResponse_fake.custom_fake = NoteRequestResponse_oneVar;
    cbACalls = 0;
    cbBCalls = 0;
    lastCtx = NULL;

    NoteSetFnDefault(malloc, free, NULL, NULL);

    NotecardEnvVarManager *man = NotecardEnvVarManager_alloc();
    REQUIRE(man != NULL);

    SECTION("NULL manager") {
        CHECK(NotecardEnvVarManager_setEnvVarCb(NULL, userCbA, &userCtxA)
              == NEVM_FAILURE);
    }

    SECTION("Callback and context are used by fetch") {
        CHECK(NotecardEnvVarManager_setEnvVarCb(man, userCbA, &userCtxA)
              == NEVM_SUCCESS);
        CHECK(NotecardEnvVarManager_fetch(man, NULL, NEVM_ENV_VAR_ALL) ==
              NEVM_SUCCESS);
        CHECK(cbACalls == 1);
        CHECK(lastCtx == &userCtxA);
    }

    SECTION("Setting a new callback replaces the old one") {
        CHECK(NotecardEnvVarManager_setEnvVarCb(man, userCbA, &userCtxA)
              == NEVM_SUCCESS);
        CHECK(NotecardEnvVarManager_setEnvVarCb(man, userCbB, &userCtxB)
              == NEVM_SUCCESS);
        CHECK(NotecardEnvVarManager_fetch(man, NULL, NEVM_ENV_VAR_ALL) ==
              NEVM_SUCCESS);
        CHECK(cbACalls == 0);
        CHECK(cbBCalls == 1);
        CHECK(lastCtx == &userCtxB);
    }

    SECTION("A NULL callback disables fetching") {
        CHECK(NotecardEnvVarManager_setEnvVarCb(man, userCbA, &userCtxA)
              == NEVM_SUCCESS);
        CHECK(NotecardEnvVarManager_setEnvVarCb(man, NULL, NULL)
              == NEVM_SUCCESS);
        CHECK(NotecardEnvVarManager_fetch(man, NULL, NEVM_ENV_VAR_ALL) ==
              NEVM_SUCCESS);
        CHECK(NoteRequestResponse_fake.call_count == 0);
        CHECK(cbACalls == 0);
    }

    NotecardEnvVarManager_free(man);
}

}

#endif // NEVM_TEST
