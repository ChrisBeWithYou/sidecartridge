# Runs the app on freeze_keys_pages.txt and compares the notes of the melody buttons. Times are left out: they
# depend on how busy the machine is.  cmake -DAPP=... -DSCRIPT=... -DDIR=(a folder of its own) -P freeze_keys.cmake
set(ENV{SDL_VIDEODRIVER} dummy)
set(ENV{SDL_AUDIODRIVER} dummy)
file(REMOVE_RECURSE ${DIR})
file(MAKE_DIRECTORY ${DIR})
execute_process(COMMAND ${APP} --config none.cfg --screen stage --script ${SCRIPT}
  WORKING_DIRECTORY ${DIR} OUTPUT_VARIABLE log ERROR_VARIABLE err)
string(REPLACE "\r" "" log "${log}")
string(REGEX MATCHALL "(play|melody): [^\n]*" lines "${log}")
set(got "")
foreach(line IN LISTS lines)
  if(line MATCHES "^play: seat [0-9]+ note ([0-9]+) on, velocity 52000") # a button; the keyboard is softer
    string(APPEND got "${CMAKE_MATCH_1} ")
  elseif(line MATCHES "^play: chord ([^ ]+) is heard")
    string(APPEND got "${CMAKE_MATCH_1} ")
  elseif(line MATCHES "^melody: (frozen|follows)")
    string(APPEND got "${CMAKE_MATCH_1} ")
  endif()
endforeach()
set(want "E 76 88 frozen 79 84 Bm 79 84 follows 71 83 72 ")
if(NOT got STREQUAL want)
  message(FATAL_ERROR "want: ${want}\ngot:  ${got}\n---- the app said\n${log}\n${err}")
endif()
