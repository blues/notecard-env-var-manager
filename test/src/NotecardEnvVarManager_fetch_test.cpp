/*!
 * @file NotecardEnvVarManager_fetch_test.cpp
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

#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include "fff.h"

#include "note-c/note.h"

#include "NotecardEnvVarManager.h"

DEFINE_FFF_GLOBALS
FAKE_VALUE_FUNC(J *, NoteRequestResponse, J *)

namespace
{

struct CbCall {
    std::string var;
    std::string val;
    void *ctx;
};

const char *vars[] = {
    "var_a",
    "var_b",
    "var_c"
};
const size_t numVars = sizeof(vars) / sizeof(vars[0]);
uint32_t userCtx = 42;

std::vector<CbCall> cbCalls;
std::vector<std::string> sentReqs;
bool cbGotNull;
J *rsp;

void userCb(const char *var, const char *val, void *ctx)
{
    // Record problems rather than REQUIRE here, which would throw through the
    // library's C frames.
    if (var == NULL || val == NULL) {
        cbGotNull = true;
        return;
    }
    cbCalls.push_back({var, val, ctx});
}

NotecardEnvVarManager *managerUnderTest;

// Clears the manager's callback the first time it's called.
void clearingCb(const char *var, const char *val, void *ctx)
{
    userCb(var, val, ctx);
    NotecardEnvVarManager_setEnvVarCb(managerUnderTest, NULL, NULL);
}

J *NoteRequestResponse_record(J *req)
{
    char *reqStr = JPrintUnformatted(req);
    sentReqs.push_back(reqStr != NULL ? reqStr : "");
    NoteFree(reqStr);
    JDelete(req);

    return rsp;
}

TEST_CASE("NotecardEnvVarManager_fetch")
{
    RESET_FAKE(NoteRequestResponse);
    NoteRequestResponse_fake.custom_fake = NoteRequestResponse_record;
    cbCalls.clear();
    sentReqs.clear();
    cbGotNull = false;
    rsp = NULL;

    NoteSetFnDefault(malloc, free, NULL, NULL);

    NotecardEnvVarManager *man = NotecardEnvVarManager_alloc();
    REQUIRE(man != NULL);
    REQUIRE(NotecardEnvVarManager_setEnvVarCb(man, userCb, &userCtx) ==
            NEVM_SUCCESS);

    SECTION("Errors") {
        SECTION("NULL manager") {
            CHECK(NotecardEnvVarManager_fetch(NULL, vars, numVars) ==
                  NEVM_FAILURE);
            CHECK(NoteRequestResponse_fake.call_count == 0);
        }

        SECTION("Invalid arguments don't send a request") {
            const char *varsWithNull[] = {"var_a", NULL};

            CHECK(NotecardEnvVarManager_fetch(man, NULL, numVars) ==
                  NEVM_FAILURE);
            CHECK(NotecardEnvVarManager_fetch(man, vars, 0) == NEVM_FAILURE);
            CHECK(NotecardEnvVarManager_fetch(man, varsWithNull, 2) ==
                  NEVM_FAILURE);
            CHECK(NoteRequestResponse_fake.call_count == 0);
        }

        SECTION("NULL response") {
            CHECK(NotecardEnvVarManager_fetch(man, vars, numVars) ==
                  NEVM_FAILURE);
            CHECK(NoteRequestResponse_fake.call_count == 1);
        }

        SECTION("Response has an error") {
            rsp = JParse("{\"err\":\"an error\"}");
            REQUIRE(rsp != NULL);

            CHECK(NotecardEnvVarManager_fetch(man, vars, numVars) ==
                  NEVM_FAILURE);
            CHECK(cbCalls.empty());
        }
    }

    SECTION("Success") {
        SECTION("NULL user callback") {
            // This doesn't cause an error, but it should just return
            // immediately without fetching anything.
            CHECK(NotecardEnvVarManager_setEnvVarCb(man, NULL, NULL) ==
                  NEVM_SUCCESS);
            CHECK(NotecardEnvVarManager_fetch(man, vars, numVars) ==
                  NEVM_SUCCESS);
            CHECK(NoteRequestResponse_fake.call_count == 0);
        }

        SECTION("None of the requested variables exist (no \"body\")") {
            rsp = JParse("{}");
            REQUIRE(rsp != NULL);

            CHECK(NotecardEnvVarManager_fetch(man, vars, numVars) ==
                  NEVM_SUCCESS);
            CHECK(cbCalls.empty());
        }

        SECTION("Named variables") {
            rsp = JParse("{\"body\":{\"var_a\":\"val_a\",\"var_b\":\"val_b\","
                         "\"var_c\":\"val_c\"}}");
            REQUIRE(rsp != NULL);

            CHECK(NotecardEnvVarManager_fetch(man, vars, numVars) ==
                  NEVM_SUCCESS);

            REQUIRE(sentReqs.size() == 1);
            CHECK(sentReqs[0] == "{\"req\":\"env.get\",\"names\":"
                  "[\"var_a\",\"var_b\",\"var_c\"]}");
            REQUIRE(cbCalls.size() == numVars);
            for (size_t i = 0; i < numVars; ++i) {
                CHECK(cbCalls[i].var == vars[i]);
                CHECK(cbCalls[i].val == std::string("val_") + (char)('a' + i));
                CHECK(cbCalls[i].ctx == &userCtx);
            }
        }

        SECTION("NEVM_ENV_VAR_ALL") {
            rsp = JParse("{\"body\":{\"var_a\":\"val_a\"},\"time\":1656315835}");
            REQUIRE(rsp != NULL);

            CHECK(NotecardEnvVarManager_fetch(man, NULL, NEVM_ENV_VAR_ALL) ==
                  NEVM_SUCCESS);

            REQUIRE(sentReqs.size() == 1);
            CHECK(sentReqs[0] == "{\"req\":\"env.get\"}");
            REQUIRE(cbCalls.size() == 1);
            CHECK(cbCalls[0].var == "var_a");
            CHECK(cbCalls[0].val == "val_a");
        }

        SECTION("Non-string values") {
            // Typed values are possible when an env.template is in use.
            rsp = JParse("{\"body\":{\"int\":11,\"float\":23.5,\"on\":true,"
                         "\"off\":false,\"obj\":{},\"arr\":[],\"nil\":null,"
                         "\"str\":\"s\"}}");
            REQUIRE(rsp != NULL);

            CHECK(NotecardEnvVarManager_fetch(man, NULL, NEVM_ENV_VAR_ALL) ==
                  NEVM_SUCCESS);

            REQUIRE(cbCalls.size() == 5);
            CHECK(cbCalls[0].var == "int");
            CHECK(cbCalls[0].val == "11");
            CHECK(cbCalls[1].var == "float");
            CHECK(cbCalls[1].val == "23.5");
            CHECK(cbCalls[2].var == "on");
            CHECK(cbCalls[2].val == "true");
            CHECK(cbCalls[3].var == "off");
            CHECK(cbCalls[3].val == "false");
            CHECK(cbCalls[4].var == "str");
            CHECK(cbCalls[4].val == "s");
        }

        SECTION("Callback cleared during delivery") {
            // The rest of this fetch's values still go to the original
            // callback rather than to NULL.
            managerUnderTest = man;
            REQUIRE(NotecardEnvVarManager_setEnvVarCb(man, clearingCb,
                    &userCtx) == NEVM_SUCCESS);
            rsp = JParse("{\"body\":{\"var_a\":\"val_a\",\"var_b\":\"val_b\"}}");
            REQUIRE(rsp != NULL);

            CHECK(NotecardEnvVarManager_fetch(man, vars, numVars) ==
                  NEVM_SUCCESS);
            CHECK(cbCalls.size() == 2);
        }
    }

    CHECK(!cbGotNull);

    NotecardEnvVarManager_free(man);
}

}

#endif // NEVM_TEST
