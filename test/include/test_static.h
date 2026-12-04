#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#include "note-c/note.h"
#include "NotecardEnvVarManager.h"

// If we're building the tests, NEVM_STATIC is defined to nothing. This allows
// the tests to access the static functions in the library. Among other things,
// this lets us mock these normally static functions.
#define NEVM_STATIC

// Make these normally static functions externally visible if building tests.
bool _modifiedTimeIsPrecise(void);
extern bool _forceImpreciseModifiedTime;
bool _validateFetchArgs(const char **vars, size_t numVars);
J *_buildEnvGetRequest(const char **vars, size_t numVars);
int _sendEnvGetRequest(NotecardEnvVarManager *man, J *req);
int _getEnvModifiedTime(int64_t *modifiedTime);

#ifdef __cplusplus
}
#endif
