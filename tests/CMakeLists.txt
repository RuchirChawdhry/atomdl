set(CMAKE_MFC_FLAG 0)
option(BUILD_IPC_EXPERIMENTS "Build and register one-off IPC and optimization benchmarks" OFF)

if(BUILD_IPC_EXPERIMENTS)
    add_executable(mailslotBurst mailslotBurst.cpp)
    target_compile_options(mailslotBurst PRIVATE /W4 /permissive- /utf-8)
    add_test(NAME mailslot.burst COMMAND mailslotBurst)
    set_tests_properties(mailslot.burst PROPERTIES TIMEOUT 30)

    add_executable(mailslotScript mailslotScript.cpp)
    target_compile_options(mailslotScript PRIVATE /W4 /permissive- /utf-8)
    add_test(NAME mailslot.external.powershell COMMAND mailslotScript powershell "${CMAKE_CURRENT_SOURCE_DIR}/sendMailslot.ps1")
    add_test(NAME mailslot.external.jscript COMMAND mailslotScript jscript "${CMAKE_CURRENT_SOURCE_DIR}/sendMailslot.js")
    set_tests_properties(mailslot.external.powershell mailslot.external.jscript PROPERTIES TIMEOUT 30)
endif()

add_subdirectory(esent)

add_subdirectory(bits)

add_subdirectory(atoms)

add_subdirectory(transfer)

if(BUILD_IPC_EXPERIMENTS)
    add_executable(mailslotCompletion mailslotCompletion.cpp)
    target_compile_options(mailslotCompletion PRIVATE /W4 /permissive- /utf-8)
    add_test(NAME mailslot.completion.small COMMAND mailslotCompletion 10000 4)
    add_test(NAME mailslot.completion.medium COMMAND mailslotCompletion 10000 256)
    add_test(NAME mailslot.completion.stress COMMAND mailslotCompletion 100000 4)
    set_tests_properties(mailslot.completion.small mailslot.completion.medium mailslot.completion.stress PROPERTIES TIMEOUT 180)

    add_test(NAME mailslot.pool.small COMMAND mailslotCompletion 10000 4 pool)
    add_test(NAME mailslot.pool.medium COMMAND mailslotCompletion 10000 256 pool)
    add_test(NAME mailslot.pool.stress COMMAND mailslotCompletion 100000 4 pool)
    set_tests_properties(mailslot.pool.small mailslot.pool.medium mailslot.pool.stress PROPERTIES TIMEOUT 180)
endif()
