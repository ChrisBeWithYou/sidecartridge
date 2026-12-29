# Runs the app on midi_pages.txt and compares what it says about the keyboard. Times are left out: they depend on
# how busy the machine is.  cmake -DAPP=... -DSCRIPT=... -P midi_script.cmake
set(ENV{SDL_VIDEODRIVER} dummy)
set(ENV{SDL_AUDIODRIVER} dummy)
execute_process(COMMAND ${APP} --config none.cfg --screen stage --script ${SCRIPT}
  OUTPUT_VARIABLE log ERROR_VARIABLE err RESULT_VARIABLE ended)
if(NOT ended STREQUAL "0")
  message(FATAL_ERROR "the app ended with ${ended}\n---- the app said\n${log}\n${err}")
endif()
string(REPLACE "\r" "" log "${log}")
string(REGEX MATCHALL "(midi|play): [^\n]*" lines "${log}")
set(got "")
foreach(line IN LISTS lines)
  if(line MATCHES "^play: seat [0-9]+ (note [0-9]+ (on|off))")
    string(APPEND got "${CMAKE_MATCH_1}\n")
  elseif(line MATCHES "^play: (chord [^ ]+, keys [0-9 ]*[0-9]|chord let go)")
    string(APPEND got "${CMAKE_MATCH_1}\n")
  elseif(line MATCHES "^midi: (keyboard [0-9]+:.*|keyboard [0-9]+ is gone.*)")
    string(APPEND got "${CMAKE_MATCH_1}\n")
  endif()
endforeach()
set(want "keyboard 1: from the script
note 60 on
note 64 on
note 60 off
note 64 off
chord C, keys 48 52 55
chord C7, keys 48 52 55 58
chord let go
chord F, keys 41
chord let go
note 67 on
note 67 off
keyboard 1 is gone: from the script
note 72 on
chord C, keys 48
note 72 off
chord let go
keyboard 2: from the script
note 62 on
note 62 off
keyboard 2 is gone: from the script
note 69 on
keyboard 3: from the script
note 69 on
note 69 off
note 69 on
note 69 on
note 69 off
keyboard 3 is gone: from the script
")
# The plug's lines are written as the script gets there, a moment before the notes: compare them apart.
foreach(part "keyboard" "(note|chord)")
  foreach(which got want)
    string(REGEX MATCHALL "${part} [^\n]*" ${which}_part "${${which}}")
  endforeach()
  if(NOT got_part STREQUAL want_part)
    message(FATAL_ERROR "want: ${want_part}\ngot: ${got_part}\n---- the app said\n${log}\n${err}")
  endif()
endforeach()
