/*!
 * @file NotecardEnvVarManager_alloc_test.cpp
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
FAKE_VALUE_FUNC(void *, NoteMalloc, size_t);
FAKE_VALUE_FUNC(J *, NoteRequestResponse, J *)

namespace
{

void *mallocDirty(size_t size)
{
    void *ptr = malloc(size);
    if (ptr != NULL) {
        memset(ptr, 0xA5, size);
    }

    return ptr;
}

TEST_CASE("NotecardEnvVarManager_alloc")
{
    RESET_FAKE(NoteMalloc);
    RESET_FAKE(NoteRequestResponse);

    // NoteMalloc is faked, but NotecardEnvVarManager_free uses NoteFree, which
    // does nothing unless the free hook is set.
    NoteSetFnDefault(malloc, free, NULL, NULL);

    SECTION("NoteMalloc fails") {
        NoteMalloc_fake.return_val = NULL;

        CHECK(NotecardEnvVarManager_alloc() == NULL);
    }

    SECTION("NoteMalloc succeeds") {
        NoteMalloc_fake.custom_fake = malloc;

        NotecardEnvVarManager *man = NotecardEnvVarManager_alloc();
        CHECK(man != NULL);

        NotecardEnvVarManager_free(man);
    }

    SECTION("The manager starts with no callback") {
        // If alloc didn't zero the manager, the garbage callback pointer would
        // make fetch send a request.
        NoteMalloc_fake.custom_fake = mallocDirty;

        NotecardEnvVarManager *man = NotecardEnvVarManager_alloc();
        REQUIRE(man != NULL);
        CHECK(NotecardEnvVarManager_fetch(man, NULL, NEVM_ENV_VAR_ALL) ==
              NEVM_SUCCESS);
        CHECK(NoteRequestResponse_fake.call_count == 0);

        NotecardEnvVarManager_free(man);
    }
}

}

#endif // NEVM_TEST
