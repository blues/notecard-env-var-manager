cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})

project(nevm_hw_test_zephyr_note_c)

# Use the same note-c and hooks as the Zephyr example.
set(REPO_DIR ${CMAKE_CURRENT_LIST_DIR}/../../..)
set(EXAMPLE_DIR ${REPO_DIR}/non_arduino_examples/zephyr)

file(GLOB NOTE_C_SOURCES ${EXAMPLE_DIR}/note-c/n_*.c)
target_sources(app PRIVATE
    ${NOTE_C_SOURCES}
    ${EXAMPLE_DIR}/note-zephyr/src/note_c_hooks.c
    ${REPO_DIR}/src/NotecardEnvVarManager.c
    ${CMAKE_CURRENT_LIST_DIR}/../common/nevm_hw_test.c
    src/main.c
)
target_include_directories(app PRIVATE
    ${EXAMPLE_DIR}
    ${EXAMPLE_DIR}/note-zephyr/src
    ${REPO_DIR}/src
    ${CMAKE_CURRENT_LIST_DIR}/../common
)
