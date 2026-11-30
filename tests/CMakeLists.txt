set(CMAKE_MFC_FLAG 0)
add_executable(mailslotBurst mailslotBurst.cpp)
target_compile_options(mailslotBurst PRIVATE /W4 /permissive- /utf-8)
add_test(NAME mailslot.burst COMMAND mailslotBurst)
set_tests_properties(mailslot.burst PROPERTIES TIMEOUT 30)

add_executable(mailslotScript mailslotScript.cpp)
target_compile_options(mailslotScript PRIVATE /W4 /permissive- /utf-8)
add_test(NAME mailslot.external.powershell COMMAND mailslotScript powershell "${CMAKE_CURRENT_SOURCE_DIR}/sendMailslot.ps1")
add_test(NAME mailslot.external.jscript COMMAND mailslotScript jscript "${CMAKE_CURRENT_SOURCE_DIR}/sendMailslot.js")
set_tests_properties(mailslot.external.powershell mailslot.external.jscript PROPERTIES TIMEOUT 30)

add_subdirectory(esent)

add_subdirectory(bits)

add_subdirectory(atoms)

add_subdirectory(transfer)
