cmake_minimum_required(VERSION 3.20)
project(QuietType LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
enable_testing()
add_library(english STATIC core/english.cpp)
target_include_directories(english PUBLIC core)
add_executable(core_tests tests/tests.cpp)
target_link_libraries(core_tests PRIVATE english)
add_test(NAME core_contract COMMAND core_tests)
add_executable(profile_tests tests/profile.cpp)
target_link_libraries(profile_tests PRIVATE english)
add_test(NAME profile COMMAND profile_tests)
add_executable(interruptions tests/interruptions.cpp)
target_link_libraries(interruptions PRIVATE english)
add_test(NAME interruptions COMMAND interruptions)
if(WIN32)
  add_executable(control_test windows/control_test.cpp)
  target_link_libraries(control_test PRIVATE english user32)
  add_test(NAME owned_control COMMAND control_test)
  add_executable(store_test windows/store_test.cpp)
  target_link_libraries(store_test PRIVATE english ole32 user32)
  add_test(NAME tsf_text_store COMMAND store_test)
  set_tests_properties(tsf_text_store PROPERTIES TIMEOUT 10)
  add_executable(benchmark tests/benchmark.cpp)
  target_link_libraries(benchmark PRIVATE english)
  find_program(NODE node REQUIRED)
  add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/en.qtpk
    COMMAND ${NODE} tools/pack/build.js
    COMMAND ${NODE} tools/pack/engine.js ${CMAKE_CURRENT_BINARY_DIR}
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    DEPENDS tools/pack/engine.js tools/pack/folder.js tools/pack/weights.js tools/pack/build.js
      packs/en/language.txt packs/en/words.txt.gz packs/en/wordfreq/large_en.msgpack.gz
      packs/en/reviewed.tsv packs/en/slang.tsv packs/en/confusables.tsv packs/en/context/pairs.txt.gz VERBATIM)
  add_library(engine STATIC core/engine.cpp ${CMAKE_CURRENT_BINARY_DIR}/en.qtpk)
  target_include_directories(engine PUBLIC core PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
  add_executable(session_tests tests/session.cpp)
  target_link_libraries(session_tests PRIVATE engine english)
  add_test(NAME session COMMAND session_tests)
  add_executable(habits_store_test windows/habits_store_test.cpp)
  target_link_libraries(habits_store_test PRIVATE english crypt32 shell32)
  add_test(NAME learned_store COMMAND habits_store_test)
  add_executable(profile_store_test windows/profile_store_test.cpp)
  target_link_libraries(profile_store_test PRIVATE english crypt32 shell32)
  add_test(NAME encrypted_profile COMMAND profile_store_test)
  enable_language(RC)
  add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/on.ico ${CMAKE_CURRENT_BINARY_DIR}/off.ico ${CMAKE_CURRENT_BINARY_DIR}/Notices.txt
    COMMAND ${NODE} tools/pack/icon.js ${CMAKE_CURRENT_BINARY_DIR}
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    DEPENDS tools/pack/icon.js packs/en/wordfreq/NOTICE.md packs/en/codespell/NOTICE.md
            packs/en/context/NOTICE.md packs/en/MIT.txt packs/en/CC0.txt VERBATIM)
  option(QT_RELEASE_BUILD "Embed the exact public source tag revision" OFF)
  add_custom_target(support_data
    COMMAND ${NODE} tools/pack/support.js ${CMAKE_CURRENT_BINARY_DIR} $<$<BOOL:${QT_RELEASE_BUILD}>:--release>
    BYPRODUCTS ${CMAKE_CURRENT_BINARY_DIR}/support_generated.h
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} VERBATIM)
  add_test(NAME support_data_test COMMAND ${NODE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/support.js)
  add_custom_target(support_fixture_data
    COMMAND ${NODE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/support.js ${CMAKE_CURRENT_BINARY_DIR}
    BYPRODUCTS ${CMAKE_CURRENT_BINARY_DIR}/support-fixture/support_generated.h VERBATIM)
  foreach(target support_controls support_fixture)
    add_executable(${target} tests/support_controls.cpp)
    target_include_directories(${target} PRIVATE core windows)
    target_link_libraries(${target} PRIVATE user32 gdi32 advapi32 comctl32)
    add_test(NAME ${target} COMMAND ${target})
  endforeach()
  add_dependencies(support_controls support_data)
  add_dependencies(support_fixture support_fixture_data)
  target_include_directories(support_controls PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
  target_include_directories(support_fixture PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/support-fixture)
  # A copy named QuietTypeSetup.exe is the installer.
  add_executable(QuietTypeLive WIN32 windows/live.cpp windows/app.rc
    ${CMAKE_CURRENT_BINARY_DIR}/on.ico ${CMAKE_CURRENT_BINARY_DIR}/off.ico
    ${CMAKE_CURRENT_BINARY_DIR}/Notices.txt ${CMAKE_CURRENT_BINARY_DIR}/en.qtpk)
  add_dependencies(QuietTypeLive support_data)
  target_include_directories(QuietTypeLive PRIVATE ${CMAKE_CURRENT_BINARY_DIR} windows)
  target_link_libraries(QuietTypeLive PRIVATE engine english user32 gdi32 comdlg32 ole32 oleaut32 oleacc shell32 advapi32 uuid crypt32 comctl32 version)
endif()
