# Safety isolation check (run with cmake -P). Emergency recovery lives in InputHost and the
# shared protocol; neither may depend on scenes, rendering or audio. The InputHost binary
# must not reference XAudio2 or Direct2D at all.
#   cmake -DSOURCE_DIR=<repo> -DINPUT_HOST=<KidLock.InputHost.exe> -P tests/architecture.cmake
if(NOT SOURCE_DIR OR NOT INPUT_HOST)
  message(FATAL_ERROR "SOURCE_DIR and INPUT_HOST are required")
endif()
set(failures 0)
file(GLOB_RECURSE protected
  "${SOURCE_DIR}/src/input-host/*.h" "${SOURCE_DIR}/src/input-host/*.cpp"
  "${SOURCE_DIR}/src/common/*.h" "${SOURCE_DIR}/src/common/*.cpp"
  "${SOURCE_DIR}/src/app/ipc/*.h")
foreach(file IN LISTS protected)
  file(STRINGS "${file}" includes REGEX "#include")
  foreach(line IN LISTS includes)
    if(line MATCHES "scenes/|rendering/|audio/|xaudio2|d2d1|dwrite|display/overlays")
      message(SEND_ERROR "Safety path ${file} depends on presentation code: ${line}")
      math(EXPR failures "${failures}+1")
    endif()
  endforeach()
endforeach()
# Scene models must stay pure: no drawing, audio, windows or IPC.
file(GLOB scene_models "${SOURCE_DIR}/src/app/scenes/*.h")
foreach(file IN LISTS scene_models)
  file(STRINGS "${file}" includes REGEX "#include")
  foreach(line IN LISTS includes)
    if(line MATCHES "rendering/|audio/|ipc/|input-host|windows.h|d2d1|xaudio2")
      message(SEND_ERROR "Scene model ${file} has a forbidden dependency: ${line}")
      math(EXPR failures "${failures}+1")
    endif()
  endforeach()
endforeach()
file(STRINGS "${INPUT_HOST}" binary_refs REGEX "XAudio2|xaudio2|d2d1\\.dll|D2D1CreateFactory|dwrite\\.dll")
if(binary_refs)
  message(SEND_ERROR "InputHost binary references audio or rendering: ${binary_refs}")
  math(EXPR failures "${failures}+1")
endif()
list(LENGTH protected checked)
if(failures GREATER 0)
  message(FATAL_ERROR "${failures} architecture isolation violations")
endif()
message(STATUS "architecture isolation: ${checked} safety-path files checked, InputHost binary clean")
