# Repeated unarmed process lifecycle: starts the given program COUNT times with ARGS and
# fails on the first non-zero exit or timeout. Used with unarmed smoke modes only; it never
# arms hooks, registers Raw Input or shows a protective full-screen window.
#   cmake -DPROGRAM=<exe> -DARGS=<arg;...> -DCOUNT=<n> -P repeat_starts.cmake
if(NOT PROGRAM OR NOT COUNT)
  message(FATAL_ERROR "PROGRAM and COUNT are required")
endif()
foreach(round RANGE 1 ${COUNT})
  execute_process(COMMAND "${PROGRAM}" ${ARGS} RESULT_VARIABLE result TIMEOUT 20)
  if(NOT result EQUAL 0)
    message(FATAL_ERROR "Start ${round} of ${COUNT} failed: ${result}")
  endif()
endforeach()
message(STATUS "${COUNT} unarmed starts completed")
