#include <stdint.h>
#include <string.h>

#include "note-c/note.h"

#include "NotecardEnvVarManager.h"

#ifdef NEVM_TEST
#include "test_static.h"
#else
#define NEVM_STATIC static
#endif

struct NotecardEnvVarManager {
    envVarCb userCb;
    void *userCtx;
    // Incremented by every setEnvVarCb call, so fetchIfModified can tell
    // whether the callback changed while it was delivering values.
    unsigned int cbGeneration;
    int64_t modifiedTime;
    bool modifiedTimeValid;
};

#ifdef NEVM_TEST
// Lets the tests exercise the imprecise path whatever note-c they build with.
bool _forceImpreciseModifiedTime = false;
#endif

/**
 * Internal function reporting whether note-c reads integers exactly. Before
 * note-c v2.2.1 (which added JINTEGER_MAX), integers were derived from the
 * parsed floating-point value, and on MCUs where double is 32 bits (NOTE_FLOAT)
 * that rounds epoch times to multiples of 128 seconds. fetchIfModified can't
 * rely on the modified time in that case.
 *
 * @return true if integer values such as epoch times are exact.
 */
NEVM_STATIC bool _modifiedTimeIsPrecise(void)
{
#ifdef NEVM_TEST
    if (_forceImpreciseModifiedTime) {
        return false;
    }
#endif
#if defined(JINTEGER_MAX) || !defined(NOTE_FLOAT)
    return true;
#else
    return false;
#endif
}

/**
 * Internal function to check the vars and numVars arguments to the fetch
 * functions.
 *
 * @param vars    See NotecardEnvVarManager_fetch.
 * @param numVars See NotecardEnvVarManager_fetch.
 *
 * @return true if the arguments are valid and false otherwise.
 */
NEVM_STATIC bool _validateFetchArgs(const char **vars, size_t numVars)
{
    if (numVars == NEVM_ENV_VAR_ALL) {
        return true;
    }
    if (vars == NULL) {
        NOTE_C_LOG_ERROR("vars must be non-NULL unless numVars is "
                         "NEVM_ENV_VAR_ALL.");
        return false;
    }
    if (numVars == 0) {
        NOTE_C_LOG_ERROR("numVars must be greater than 0. Use "
                         "NEVM_ENV_VAR_ALL to fetch all variables.");
        return false;
    }
    for (size_t i = 0; i < numVars; ++i) {
        if (vars[i] == NULL) {
            NOTE_C_LOG_ERROR("vars must not contain NULL entries.");
            return false;
        }
    }

    return true;
}

/**
 * Internal function to create a request for the specified environment variables
 * to send to the Notecard. This function does NOT send the request to the
 * Notecard.
 *
 * @param vars    Pointer to an array of C-strings of variables to fetch.
 * @param numVars The number of variable strings in vars. If set to the special
 *                value NEVM_ENV_VAR_ALL, the request will be for all
 *                environment variables, regardless of what is specified by
 *                vars.
 *
 * @return Valid request J * on success and NULL on failure.
 */
NEVM_STATIC J *_buildEnvGetRequest(const char **vars, size_t numVars)
{
    if (!_validateFetchArgs(vars, numVars)) {
        return NULL;
    }

    bool err = false;
    J *req = NoteNewRequest("env.get");
    if (req == NULL) {
        err = true;
        NOTE_C_LOG_ERROR("Out of memory.");
    } else if (numVars != NEVM_ENV_VAR_ALL) {
        J *names = JCreateArray();
        if (names == NULL) {
            err = true;
            NOTE_C_LOG_ERROR("Out of memory.");
        } else {
            JAddItemToObject(req, "names", names);
            for (size_t i = 0; i < numVars; ++i) {
                J *varStr = JCreateStringReference(vars[i]);
                if (varStr != NULL) {
                    JAddItemToArray(names, varStr);
                } else {
                    err = true;
                    NOTE_C_LOG_ERROR("Out of memory.");
                    break;
                }
            }
        }
    }

    if (err) {
        JDelete(req);
        req = NULL;
    }

    return req;
}

/**
 * Internal function to send an env.get request to the Notecard and call the
 * user's callback on each variable:value pair in the response.
 *
 * String values are passed to the callback as-is. Number and boolean values
 * (possible when an env.template is in use) are converted to their JSON text
 * (e.g. "42", "23.5", "true"). Values of any other type are skipped.
 *
 * Every value goes to the callback and context that were set when this
 * function was called, even if the callback sets a new one.
 *
 * @param man Pointer to a NotecardEnvVarManager object with a user callback.
 * @param req The env.get request. This function takes ownership of it.
 *
 * @return NEVM_SUCCESS on success and NEVM_FAILURE on failure.
 */
NEVM_STATIC int _sendEnvGetRequest(NotecardEnvVarManager *man, J *req)
{
    const envVarCb userCb = man->userCb;
    void * const userCtx = man->userCtx;

    J *rsp = NoteRequestResponse(req);
    if (rsp == NULL) {
        NOTE_C_LOG_ERROR("NULL response to env.get request.");
        return NEVM_FAILURE;
    }

    int ret = NEVM_SUCCESS;
    if (NoteResponseError(rsp)) {
        NOTE_C_LOG_ERROR("Error in env.get response.");
        ret = NEVM_FAILURE;
    } else {
        J *body = JGetObject(rsp, "body");
        if (body == NULL) {
            // The Notecard omits "body" when none of the requested variables
            // exist.
            NOTE_C_LOG_DEBUG("No environment variables in env.get response.");
        } else {
            J *item = NULL;
            JObjectForEach(item, body) {
                const char *var = item->string;
                const char *strVal = JGetStringValue(item);
                if (strVal != NULL) {
                    userCb(var, strVal, userCtx);
                } else if (JIsNumber(item) || JIsBool(item)) {
                    char *convertedVal = JPrintUnformatted(item);
                    if (convertedVal != NULL) {
                        userCb(var, convertedVal, userCtx);
                        NoteFree(convertedVal);
                    } else {
                        NOTE_C_LOG_ERROR("Out of memory.");
                        ret = NEVM_FAILURE;
                    }
                } else {
                    NOTE_C_LOG_WARN("Skipping environment variable with an "
                                    "unsupported value type.");
                }
            }
        }
    }

    NoteDeleteResponse(rsp);

    return ret;
}

/**
 * Internal function to get the time of the most recent change to any
 * environment variable, via an env.modified request.
 *
 * @param modifiedTime Out parameter for the modified time.
 *
 * @return NEVM_SUCCESS on success and NEVM_FAILURE on failure.
 */
NEVM_STATIC int _getEnvModifiedTime(int64_t *modifiedTime)
{
    J *rsp = NoteRequestResponse(NoteNewRequest("env.modified"));
    if (rsp == NULL) {
        NOTE_C_LOG_ERROR("NULL response to env.modified request.");
        return NEVM_FAILURE;
    }

    int ret = NEVM_SUCCESS;
    if (NoteResponseError(rsp)) {
        NOTE_C_LOG_ERROR("Error in env.modified response.");
        ret = NEVM_FAILURE;
    } else {
        *modifiedTime = JGetInt(rsp, "time");
    }

    NoteDeleteResponse(rsp);

    return ret;
}

/**
 * Fetch environment variables from the Notecard, calling the user-provided
 * callback on each variable:value pair.
 *
 * Requested variables that don't exist are not passed to the callback. If none
 * of them exist, the callback isn't called and this function still succeeds.
 *
 * The callback may call NotecardEnvVarManager_setEnvVarCb; the new callback is
 * used from the next fetch. It must not free the manager.
 *
 * @param man     Pointer to a NotecardEnvVarManager object.
 * @param vars    Pointer to an array of C-strings of variables to fetch. Must
 *                not contain NULL entries.
 * @param numVars The number of variable strings in vars, which must be greater
 *                than 0. If set to the special value NEVM_ENV_VAR_ALL, all
 *                environment variables will be fetched, regardless of what is
 *                specified by vars.
 *
 * @return NEVM_SUCCESS on success and NEVM_FAILURE on failure.
 */
int NotecardEnvVarManager_fetch(NotecardEnvVarManager *man, const char **vars,
                                size_t numVars)
{
    if (man == NULL) {
        NOTE_C_LOG_ERROR("NULL manager.");
        return NEVM_FAILURE;
    }
    if (man->userCb == NULL) {
        NOTE_C_LOG_INFO("No user callback set. No variables will be fetched.");
        return NEVM_SUCCESS;
    }

    J *req = _buildEnvGetRequest(vars, numVars);
    if (req == NULL) {
        NOTE_C_LOG_ERROR("Failed to build env.get request.");
        return NEVM_FAILURE;
    }

    return _sendEnvGetRequest(man, req);
}

/**
 * Like NotecardEnvVarManager_fetch, but only fetches if any environment
 * variable has changed since this manager's last successful
 * NotecardEnvVarManager_fetchIfModified call. The first call always fetches.
 *
 * The check is environment-wide: a change to any variable, including ones not
 * in vars, causes a fetch. If you change vars between calls, call
 * NotecardEnvVarManager_fetch once to pick up the new variables' values.
 * Setting a new callback with NotecardEnvVarManager_setEnvVarCb makes the next
 * call fetch.
 *
 * The Notecard reports the modified time in whole seconds, so a change made in
 * the same second as an earlier one, after that earlier one was fetched, isn't
 * seen until another change is made.
 *
 * With note-c releases before v2.2.1 on MCUs where double is 32 bits, note-c
 * can't read the modified time exactly, so this function always fetches.
 *
 * @param man     Pointer to a NotecardEnvVarManager object.
 * @param vars    See NotecardEnvVarManager_fetch.
 * @param numVars See NotecardEnvVarManager_fetch.
 * @param fetched If not NULL, set to true if this call fetched and the fetch
 *                succeeded, so the callback received the current values, and
 *                to false otherwise, including when nothing had changed.
 *
 * @return NEVM_SUCCESS on success, including when nothing has changed, and
 *         NEVM_FAILURE on failure.
 */
int NotecardEnvVarManager_fetchIfModified(NotecardEnvVarManager *man,
        const char **vars, size_t numVars, bool *fetched)
{
    if (fetched != NULL) {
        *fetched = false;
    }
    if (man == NULL) {
        NOTE_C_LOG_ERROR("NULL manager.");
        return NEVM_FAILURE;
    }
    if (man->userCb == NULL) {
        NOTE_C_LOG_INFO("No user callback set. No variables will be fetched.");
        return NEVM_SUCCESS;
    }

    if (!_validateFetchArgs(vars, numVars)) {
        return NEVM_FAILURE;
    }

    if (!_modifiedTimeIsPrecise()) {
        NOTE_C_LOG_DEBUG("Modified time isn't exact with this note-c. "
                         "Fetching unconditionally.");
        const int ret = NotecardEnvVarManager_fetch(man, vars, numVars);
        if (ret == NEVM_SUCCESS && fetched != NULL) {
            *fetched = true;
        }
        return ret;
    }

    // Read the modified time before fetching, so a change that lands during
    // the fetch is picked up by the next call rather than missed.
    int64_t modifiedTime = 0;
    if (_getEnvModifiedTime(&modifiedTime) != NEVM_SUCCESS) {
        return NEVM_FAILURE;
    }

    if (man->modifiedTimeValid && modifiedTime == man->modifiedTime) {
        NOTE_C_LOG_DEBUG("Environment not modified. Skipping fetch.");
        return NEVM_SUCCESS;
    }

    J *req = _buildEnvGetRequest(vars, numVars);
    if (req == NULL) {
        NOTE_C_LOG_ERROR("Failed to build env.get request.");
        return NEVM_FAILURE;
    }

    const unsigned int cbGeneration = man->cbGeneration;
    int ret = _sendEnvGetRequest(man, req);
    if (ret == NEVM_SUCCESS) {
        if (fetched != NULL) {
            *fetched = true;
        }
        // If the callback set a new callback during delivery, leave the time
        // invalid so the new one gets the values on the next call.
        if (man->cbGeneration == cbGeneration) {
            man->modifiedTime = modifiedTime;
            man->modifiedTimeValid = true;
        }
    }

    return ret;
}

/**
 * Free a NotecardEnvVarManager's memory.
 *
 * @param man Pointer to a NotecardEnvVarManager.
 */
void NotecardEnvVarManager_free(NotecardEnvVarManager *man)
{
    NoteFree(man);
}

/**
 * Create a new NotecardEnvVarManager.
 *
 * @return A valid pointer to a NotecardEnvVarManager on success and NULL on
 *         failure.
 */
NotecardEnvVarManager *NotecardEnvVarManager_alloc(void)
{
    NotecardEnvVarManager *man = (NotecardEnvVarManager *)NoteMalloc(
                                     sizeof(NotecardEnvVarManager));
    if (man != NULL) {
        memset(man, 0, sizeof(*man));
    } else {
        NOTE_C_LOG_ERROR("Out of memory.");
    }

    return man;
}

/**
 * Set the callback that the manager will call on every variable:value pair
 * fetched from the Notecard.
 *
 * @param man     Pointer to a NotecardEnvVarManager object.
 * @param userCb  The callback.
 * @param userCtx Pointer to a user context. This pointer will be passed in
 *                to the userCb whenever it's called, allowing the user to
 *                provide arbitrary data to the callback.
 *
 * @return NEVM_SUCCESS on success and NEVM_FAILURE on failure.
 */
int NotecardEnvVarManager_setEnvVarCb(NotecardEnvVarManager *man,
                                      envVarCb userCb, void *userCtx)
{
    if (man == NULL) {
        NOTE_C_LOG_ERROR("NULL manager.");
        return NEVM_FAILURE;
    }

    man->userCb = userCb;
    man->userCtx = userCtx;
    // The new callback hasn't seen any values yet.
    ++man->cbGeneration;
    man->modifiedTimeValid = false;

    return NEVM_SUCCESS;
}
