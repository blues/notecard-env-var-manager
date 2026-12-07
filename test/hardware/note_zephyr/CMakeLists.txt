cmake_minimum_required(VERSION 3.20.0)

# Build with -DEXTRA_ZEPHYR_MODULES=<path to a note-zephyr checkout>.
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})

project(nevm_hw_test_note_zephyr)

set(REPO_DIR ${CMAKE_CURRENT_LIST_DIR}/../../..)

target_sources(app PRIVATE
    ${REPO_DIR}/src/NotecardEnvVarManager.c
    ${CMAKE_CURRENT_LIST_DIR}/../common/nevm_hw_test.c
    src/main.c
)
# The library includes "note-c/note.h", which is relative to the module's root.
target_include_directories(app PRIVATE
    ${ZEPHYR_NOTE_ZEPHYR_MODULE_DIR}
    ${REPO_DIR}/src
    ${CMAKE_CURRENT_LIST_DIR}/../common
)
