/*!
 * @file NotecardEnvVarManager_fetchIfModified_test.cpp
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

#ifdef NEVM_TEST

#include <deque>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include "fff.h"

#include "note-c/note.h"

#include "NotecardEnvVarManager.h"
#include "test_static.h"

DEFINE_FFF_GLOBALS
FAKE_VALUE_FUNC(J *, NoteRequestResponse, J *)

namespace
{

const char *vars[] = {
    "var_a"
};
const size_t numVars = sizeof(vars) / sizeof(vars[0]);
const char *envGetRsp = "{\"body\":{\"var_a\":\"val_a\"}}";

std::vector<std::string> cbVals;
std::vector<std::string> sentReqTypes;
// Raw responses to return, in order. An empty string returns NULL.
std::deque<std::string> rsps;
bool unexpectedReq;
bool fetched;

void userCb(const char *var, const char *val, void *ctx)
{
    (void)var;
    (void)ctx;
    cbVals.push_back(val);
}

NotecardEnvVarManager *managerUnderTest;
std::vector<std::string> replacementCbVals;

void replacementCb(const char *var, const char *val, void *ctx)
{
    (void)var;
    (void)ctx;
    replacementCbVals.push_back(val);
}

// Replaces itself with replacementCb the first time it's called.
void replacingCb(const char *var, const char *val, void *ctx)
{
    userCb(var, val, ctx);
    NotecardEnvVarManager_setEnvVarCb(managerUnderTest, replacementCb, NULL);
}

J *NoteRequestResponse_scripted(J *req)
{
    sentReqTypes.push_back(JGetString(req, "req"));
    JDelete(req);

    // Record problems rather than REQUIRE here, which would throw through the
    // library's C frames.
    if (rsps.empty()) {
        unexpectedReq = true;
        return NULL;
    }
    std::string raw = rsps.front();
    rsps.pop_front();

    return raw.empty() ? NULL : JParse(raw.c_str());
}

TEST_CASE("NotecardEnvVarManager_fetchIfModified")
{
    RESET_FAKE(NoteRequestResponse);
    NoteRequestResponse_fake.custom_fake = NoteRequestResponse_scripted;
    _forceImpreciseModifiedTime = false;
    cbVals.clear();
    replacementCbVals.clear();
    sentReqTypes.clear();
    rsps.clear();
    unexpectedReq = false;
    fetched = true;

    NoteSetFnDefault(malloc, free, NULL, NULL);

    NotecardEnvVarManager *man = NotecardEnvVarManager_alloc();
    REQUIRE(man != NULL);
    REQUIRE(NotecardEnvVarManager_setEnvVarCb(man, userCb, NULL) ==
            NEVM_SUCCESS);

    SECTION("Errors") {
        SECTION("NULL manager") {
            CHECK(NotecardEnvVarManager_fetchIfModified(NULL, vars, numVars, &fetched) ==
                  NEVM_FAILURE);
            CHECK(!fetched);
        }

        SECTION("Invalid arguments don't send a request") {
            CHECK(NotecardEnvVarManager_fetchIfModified(man, vars, 0, &fetched) ==
                  NEVM_FAILURE);
            CHECK(!fetched);
            CHECK(NoteRequestResponse_fake.call_count == 0);
        }

        SECTION("NULL env.modified response") {
            rsps = {""};

            CHECK(NotecardEnvVarManager_fetchIfModified(man, vars, numVars, &fetched) ==
                  NEVM_FAILURE);
            CHECK(!fetched);
            CHECK(sentReqTypes == std::vector<std::string> {"env.modified"});
        }

        SECTION("env.modified error") {
            rsps = {"{\"err\":\"an error\"}"};

            CHECK(NotecardEnvVarManager_fetchIfModified(man, vars, numVars, &fetched) ==
                  NEVM_FAILURE);
            CHECK(sentReqTypes == std::vector<std::string> {"env.modified"});
        }

        SECTION("A failed env.get isn't recorded as fetched") {
            rsps = {"{\"time\":100}", "{\"err\":\"an error\"}",
                    "{\"time\":100}", envGetRsp
                   };

            CHECK(NotecardEnvVarManager_fetchIfModified(man, vars, numVars, &fetched) ==
                  NEVM_FAILURE);
            CHECK(!fetched);
            CHECK(NotecardEnvVarManager_fetchIfModified(man, vars, numVars, &fetched) ==
                  NEVM_SUCCESS);
            CHECK(fetched);
            CHECK(cbVals == std::vector<std::string> {"val_a"});
        }
    }

    SECTION("Success") {
        SECTION("NULL user callback") {
            CHECK(NotecardEnvVarManager_setEnvVarCb(man, NULL, NULL) ==
                  NEVM_SUCCESS);
            CHECK(NotecardEnvVarManager_fetchIfModified(man, vars, numVars, &fetched) ==
                  NEVM_SUCCESS);
            CHECK(!fetched);
            CHECK(NoteRequestResponse_fake.call_count == 0);
        }

        SECTION("Fetches first, then only when the modified time changes") {
            rsps = {"{\"time\":100}", envGetRsp,
                    "{\"time\":100}",
                    "{\"time\":200}", envGetRsp
                   };

            // First call: always fetches.
            CHECK(NotecardEnvVarManager_fetchIfModified(man, vars, numVars, &fetched) ==
                  NEVM_SUCCESS);
            CHECK(fetched);
            CHECK(cbVals.size() == 1);

            // Unchanged: only env.modified is sent.
            CHECK(NotecardEnvVarManager_fetchIfModified(man, vars, numVars, &fetched) ==
                  NEVM_SUCCESS);
            CHECK(!fetched);
            CHECK(cbVals.size() == 1);

            // Changed: fetches again.
            CHECK(NotecardEnvVarManager_fetchIfModified(man, vars, numVars, &fetched) ==
                  NEVM_SUCCESS);
            CHECK(fetched);
            CHECK(cbVals.size() == 2);

            CHECK(sentReqTypes == std::vector<std::string> {
                "env.modified", "env.get",
                "env.modified",
                "env.modified", "env.get"
            });
            CHECK(rsps.empty());
        }

        SECTION("Setting a new callback makes the next call fetch") {
            rsps = {"{\"time\":100}", envGetRsp,
                    "{\"time\":100}", envGetRsp
                   };

            CHECK(NotecardEnvVarManager_fetchIfModified(man, vars, numVars, &fetched) ==
                  NEVM_SUCCESS);
            CHECK(NotecardEnvVarManager_setEnvVarCb(man, userCb, &cbVals) ==
                  NEVM_SUCCESS);
            CHECK(NotecardEnvVarManager_fetchIfModified(man, vars, numVars, &fetched) ==
                  NEVM_SUCCESS);
            CHECK(cbVals.size() == 2);
            CHECK(rsps.empty());
        }

        SECTION("Callback replaced during delivery") {
            // replacingCb still gets this fetch's values, and replacementCb
            // gets them on the next call even though nothing changed.
            managerUnderTest = man;
            REQUIRE(NotecardEnvVarManager_setEnvVarCb(man, replacingCb, NULL) ==
                    NEVM_SUCCESS);
            rsps = {"{\"time\":100}",
                    "{\"body\":{\"var_a\":\"val_a\",\"var_b\":\"val_b\"}}",
                    "{\"time\":100}", envGetRsp
                   };

            CHECK(NotecardEnvVarManager_fetchIfModified(man, vars, numVars, &fetched) ==
                  NEVM_SUCCESS);
            CHECK(cbVals.size() == 2);
            CHECK(replacementCbVals.empty());

            CHECK(NotecardEnvVarManager_fetchIfModified(man, vars, numVars, &fetched) ==
                  NEVM_SUCCESS);
            CHECK(replacementCbVals == std::vector<std::string> {"val_a"});
            CHECK(rsps.empty());
        }

        SECTION("Always fetches when the modified time isn't exact") {
            _forceImpreciseModifiedTime = true;
            rsps = {envGetRsp, envGetRsp};

            CHECK(NotecardEnvVarManager_fetchIfModified(man, vars, numVars, &fetched) ==
                  NEVM_SUCCESS);
            CHECK(fetched);
            fetched = false;
            CHECK(NotecardEnvVarManager_fetchIfModified(man, vars, numVars, &fetched) ==
                  NEVM_SUCCESS);
            CHECK(fetched);
            CHECK(cbVals.size() == 2);
            CHECK(sentReqTypes == std::vector<std::string> {"env.get", "env.get"});
        }

        SECTION("A fetch that returns no variables still counts as fetched") {
            rsps = {"{\"time\":100}", "{\"body\":{}}"};

            CHECK(NotecardEnvVarManager_fetchIfModified(man, vars, numVars, &fetched) ==
                  NEVM_SUCCESS);
            CHECK(fetched);
            CHECK(cbVals.empty());
            CHECK(rsps.empty());
        }

        SECTION("fetched may be NULL") {
            rsps = {"{\"time\":100}", envGetRsp, "{\"time\":100}"};

            CHECK(NotecardEnvVarManager_fetchIfModified(man, vars, numVars, NULL) ==
                  NEVM_SUCCESS);
            CHECK(NotecardEnvVarManager_fetchIfModified(man, vars, numVars, NULL) ==
                  NEVM_SUCCESS);
            CHECK(cbVals.size() == 1);
            CHECK(rsps.empty());
        }

        SECTION("Imprecise modified time: a failed fetch isn't reported as fetched") {
            _forceImpreciseModifiedTime = true;
            rsps = {"{\"err\":\"an error\"}", envGetRsp};

            CHECK(NotecardEnvVarManager_fetchIfModified(man, vars, numVars, &fetched) ==
                  NEVM_FAILURE);
            CHECK(!fetched);
            CHECK(NotecardEnvVarManager_fetchIfModified(man, vars, numVars, NULL) ==
                  NEVM_SUCCESS);
            CHECK(cbVals.size() == 1);
            CHECK(rsps.empty());
        }

        SECTION("No modified time in response") {
            // A Notecard with no environment variables may not report a time.
            rsps = {"{}", "{}", "{}"};

            CHECK(NotecardEnvVarManager_fetchIfModified(man, vars, numVars, &fetched) ==
                  NEVM_SUCCESS);
            CHECK(NotecardEnvVarManager_fetchIfModified(man, vars, numVars, &fetched) ==
                  NEVM_SUCCESS);
            CHECK(sentReqTypes == std::vector<std::string> {
                "env.modified", "env.get", "env.modified"
            });
        }
    }

    CHECK(!unexpectedReq);

    NotecardEnvVarManager_free(man);
}

}

#endif // NEVM_TEST
