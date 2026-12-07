# vcpkg をリポジトリの中（external/vcpkg）に用意してから、vcpkg のツールチェーンを読み込む。
# vcpkg の版は vcpkg.json の builtin-baseline のコミットに合わせるので、PC ごとの差が出ない。
set(VCPKG_DIR "${CMAKE_CURRENT_LIST_DIR}/../external/vcpkg")
file(READ "${CMAKE_CURRENT_LIST_DIR}/../vcpkg.json" VCPKG_MANIFEST)
string(JSON VCPKG_BASELINE GET "${VCPKG_MANIFEST}" builtin-baseline)
find_program(GIT_EXECUTABLE git REQUIRED)

# 初回の構成のときだけ clone する
if(NOT EXISTS "${VCPKG_DIR}/.git")
    message(STATUS "Cloning vcpkg into ${VCPKG_DIR}")
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" clone https://github.com/microsoft/vcpkg "${VCPKG_DIR}"
        COMMAND_ERROR_IS_FATAL ANY
    )
endif()

# baseline のコミットに合わせる。baseline を更新したときは、足りない履歴を取ってくる
execute_process(
    COMMAND "${GIT_EXECUTABLE}" -C "${VCPKG_DIR}" rev-parse HEAD
    OUTPUT_VARIABLE VCPKG_HEAD
    OUTPUT_STRIP_TRAILING_WHITESPACE
    COMMAND_ERROR_IS_FATAL ANY
)
if(NOT VCPKG_HEAD STREQUAL VCPKG_BASELINE)
    message(STATUS "Checking out vcpkg ${VCPKG_BASELINE}")
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" -C "${VCPKG_DIR}" fetch origin
        COMMAND_ERROR_IS_FATAL ANY
    )
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" -C "${VCPKG_DIR}" checkout --quiet "${VCPKG_BASELINE}"
        COMMAND_ERROR_IS_FATAL ANY
    )
endif()

include("${VCPKG_DIR}/scripts/buildsystems/vcpkg.cmake")
