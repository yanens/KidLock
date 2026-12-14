cmake_minimum_required(VERSION 3.24)
# project() VERSION is the single authoritative product version. Milestone and
# release-candidate labels are cache variables so a publish can never guess them. An empty
# candidate label means a stable release; scripts/publish.ps1 only builds one after the
# documented supervised acceptance (docs/ACCEPTANCE.md section 10).
project(KidLock VERSION 1.3.0 LANGUAGES CXX RC)
set(KIDLOCK_MILESTONE "P3" CACHE STRING "Release milestone label")
set(KIDLOCK_CANDIDATE "RC2" CACHE STRING "Release candidate label (empty for a stable release)")
if(KIDLOCK_CANDIDATE)
  set(KIDLOCK_PACKAGE "KidLock-v2-${PROJECT_VERSION}-${KIDLOCK_CANDIDATE}-win-x64.zip")
  set(KIDLOCK_DISPLAY "${PROJECT_VERSION} (${KIDLOCK_MILESTONE} ${KIDLOCK_CANDIDATE})")
  set(KIDLOCK_RELEASE_LABEL "${KIDLOCK_MILESTONE} ${KIDLOCK_CANDIDATE}")
  set(KIDLOCK_CLASSIFICATION_TEXT "supervised acceptance release candidate")
else()
  set(KIDLOCK_PACKAGE "KidLock-v2-${PROJECT_VERSION}-win-x64.zip")
  set(KIDLOCK_DISPLAY "${PROJECT_VERSION}")
  set(KIDLOCK_RELEASE_LABEL "${KIDLOCK_MILESTONE}")
  set(KIDLOCK_CLASSIFICATION_TEXT "stable release for supervised use")
endif()
if(NOT WIN32 OR NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "KidLock requires Windows, MSVC, and x64.")
endif()
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_compile_definitions(UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
add_compile_options($<$<COMPILE_LANGUAGE:CXX>:/W4> $<$<COMPILE_LANGUAGE:CXX>:/WX>
  $<$<COMPILE_LANGUAGE:CXX>:/permissive-> $<$<COMPILE_LANGUAGE:CXX>:/utf-8> $<$<COMPILE_LANGUAGE:CXX>:/EHsc>)
include(CTest)

set(KIDLOCK_GENERATED "${CMAKE_BINARY_DIR}/generated")
configure_file(src/common/version/version.h.in "${KIDLOCK_GENERATED}/kidlock_version.h" @ONLY)
configure_file(src/app/kidlock.rc.in "${KIDLOCK_GENERATED}/kidlock.rc" @ONLY)
configure_file(src/app/app.manifest.in "${KIDLOCK_GENERATED}/KidLock.manifest" @ONLY)
configure_file(src/input-host/input_host.manifest.in "${KIDLOCK_GENERATED}/KidLock.InputHost.manifest" @ONLY)
file(WRITE "${CMAKE_BINARY_DIR}/BUILD_VERSION.txt"
  "version=${PROJECT_VERSION}\nmilestone=${KIDLOCK_MILESTONE}\ncandidate=${KIDLOCK_CANDIDATE}\n"
  "package=${KIDLOCK_PACKAGE}\n")
include_directories("${KIDLOCK_GENERATED}")
set(KIDLOCK_BIN "${CMAKE_BINARY_DIR}/bin")

add_executable(KidLock WIN32 src/app/main.cpp "${KIDLOCK_GENERATED}/KidLock.manifest" "${KIDLOCK_GENERATED}/kidlock.rc")
target_link_libraries(KidLock PRIVATE user32 gdi32 wtsapi32 advapi32 bcrypt crypt32 d2d1 dwrite
  shell32 shcore comctl32 dwmapi ole32 windowscodecs uxtheme version)
add_executable(KidLock.InputHost src/input-host/main.cpp src/input-host/input_host.rc
  "${KIDLOCK_GENERATED}/KidLock.InputHost.manifest")
target_link_libraries(KidLock.InputHost PRIVATE user32 advapi32 bcrypt)
add_executable(KidLock.InputHostTest tools/input-host-test/main.cpp)
target_link_libraries(KidLock.InputHostTest PRIVATE user32 advapi32 bcrypt)
add_executable(KidLock.Measure tools/measure/main.cpp)
target_link_libraries(KidLock.Measure PRIVATE user32 psapi advapi32)
add_executable(KidLock.IconGen EXCLUDE_FROM_ALL tools/icon-gen/main.cpp)
set_target_properties(KidLock KidLock.InputHost KidLock.InputHostTest KidLock.Measure KidLock.IconGen
  PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${KIDLOCK_BIN}")
# Portable packages are often extracted into Downloads: resolve the shipped executables'
# DLL imports from System32 only (LOAD_LIBRARY_SEARCH_SYSTEM32), never the package folder.
target_link_options(KidLock PRIVATE /DEPENDENTLOADFLAG:0x800)
target_link_options(KidLock.InputHost PRIVATE /DEPENDENTLOADFLAG:0x800)
add_subdirectory(tools/input-probe)

if(BUILD_TESTING)
  # Every automated test runs with a build-local data directory. No default test arms
  # global hooks, registers Raw Input, or shows a protective full-screen window.
  function(kidlock_test name)
    add_test(NAME ${name} COMMAND ${ARGN})
    set_tests_properties(${name} PROPERTIES TIMEOUT 30
      ENVIRONMENT "KIDLOCK_DATA_DIRECTORY=${CMAKE_BINARY_DIR}/test-data/${name}")
  endfunction()
  function(kidlock_unit target source)
    add_executable(${target} ${source})
    target_link_libraries(${target} PRIVATE user32 advapi32 ${ARGN})
  endfunction()

  kidlock_unit(probe-policy-tests tests/unit/probe_policy.cpp)
  target_include_directories(probe-policy-tests PRIVATE tools/input-probe)
  kidlock_test(probe-policy probe-policy-tests)
  kidlock_test(probe-unarmed KidLock.InputProbe --smoke-test)
  kidlock_test(probe-reject-duration KidLock.InputProbe --suppress --seconds 31)
  set_tests_properties(probe-reject-duration PROPERTIES WILL_FAIL TRUE)

  kidlock_unit(input-host-tests tests/unit/input_host.cpp)
  kidlock_test(input-host-core input-host-tests)
  kidlock_test(input-host-unarmed KidLock.InputHost --smoke-test)
  kidlock_test(input-host-ipc-unarmed KidLock.InputHostTest --connect-only)
  kidlock_test(input-host-rejects-arguments KidLock.InputHost --session 00 --parent 1 --parent-created 1)
  set_tests_properties(input-host-rejects-arguments PROPERTIES WILL_FAIL TRUE)

  kidlock_unit(display-tests tests/unit/display.cpp gdi32 shcore)
  kidlock_test(display-geometry-monitors display-tests)
  kidlock_test(app-window-unarmed KidLock --smoke-test)
  kidlock_test(app-ipc-unarmed KidLock --ipc-smoke-test)

  kidlock_unit(scene-tests tests/unit/scenes.cpp)
  kidlock_test(scene-behavior-all-scenes scene-tests)
  kidlock_test(scene-graphics-unarmed KidLock --scene-smoke-test)

  kidlock_unit(manual-results-tests tests/unit/manual_results.cpp)
  kidlock_test(manual-results-confirmation-storage manual-results-tests)
  kidlock_test(acceptance-window-unarmed KidLock --acceptance-smoke-test)
  kidlock_test(safety-check-unarmed KidLock --safety-check-smoke-test)

  kidlock_unit(pin-tests tests/unit/pin.cpp bcrypt crypt32)
  kidlock_test(pin-hash-throttle-storage pin-tests)

  kidlock_unit(frame-pacer-tests tests/unit/frame_pacer.cpp)
  kidlock_test(frame-deadline-scheduling frame-pacer-tests)

  kidlock_unit(settings-tests tests/unit/settings.cpp comctl32 dwmapi)
  kidlock_test(settings-localization-instance settings-tests)
  kidlock_test(settings-window-unarmed KidLock --settings-smoke-test)

  kidlock_unit(session-tests tests/unit/session.cpp)
  kidlock_test(session-rest-unlimited-parent session-tests)

  kidlock_unit(isolation-tests tests/unit/isolation.cpp)
  kidlock_test(test-data-isolation isolation-tests "$<TARGET_FILE:KidLock>")

  kidlock_unit(system-events-tests tests/unit/system_events.cpp)
  kidlock_test(power-session-device-classification system-events-tests)

  # Recovery scenarios against unarmed host children started by the test itself. The
  # executable lives beside KidLock.InputHost.exe because HostSession verifies that path.
  add_executable(KidLock.RecoveryTests tests/integration/recovery.cpp)
  target_link_libraries(KidLock.RecoveryTests PRIVATE user32 advapi32 bcrypt)
  set_target_properties(KidLock.RecoveryTests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${KIDLOCK_BIN}")
  add_dependencies(KidLock.RecoveryTests KidLock.InputHost)
  foreach(scenario host-killed host-frozen parent-stalled parent-exit)
    kidlock_test(recovery-${scenario} KidLock.RecoveryTests ${scenario})
  endforeach()

  # P2: interaction models, age profiles and audio policy (mock backend, no device opened).
  kidlock_unit(interaction-tests tests/unit/interaction.cpp)
  kidlock_test(scene-interaction-profiles interaction-tests)
  kidlock_unit(audio-tests tests/unit/audio.cpp)
  kidlock_test(audio-mock-policy audio-tests)
  # Animation, rendering and audio are never emergency dependencies.
  kidlock_test(architecture-safety-isolation ${CMAKE_COMMAND} -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
    "-DINPUT_HOST=$<TARGET_FILE:KidLock.InputHost>" -P ${CMAKE_SOURCE_DIR}/tests/architecture.cmake)
  kidlock_test(scene-benchmark-offscreen KidLock --offscreen-benchmark)
  set_tests_properties(scene-benchmark-offscreen PROPERTIES TIMEOUT 120)
  # P3 lifecycle endurance: repeated scene/target lifetimes with resource-growth limits, and
  # repeated unarmed app + InputHost process lifetimes (handshake, shutdown, job cleanup).
  kidlock_test(lifecycle-endurance-offscreen KidLock --endurance-smoke-test)
  set_tests_properties(lifecycle-endurance-offscreen PROPERTIES TIMEOUT 180)
  kidlock_test(lifecycle-repeated-unarmed-starts ${CMAKE_COMMAND} "-DPROGRAM=$<TARGET_FILE:KidLock>"
    -DARGS=--ipc-smoke-test -DCOUNT=10 -P ${CMAKE_SOURCE_DIR}/tests/integration/repeat_starts.cmake)
  set_tests_properties(lifecycle-repeated-unarmed-starts PROPERTIES TIMEOUT 180)

  kidlock_unit(version-tests tests/unit/version.cpp version)
  kidlock_test(version-consistency version-tests "$<TARGET_FILE:KidLock>" "$<TARGET_FILE:KidLock.InputHost>"
    "${CMAKE_BINARY_DIR}/BUILD_VERSION.txt")
endif()
