# Runs the app on midi_chords.txt: chords are held on a keyboard that is not there, in the band and in a live print.
# Checks what was heard and saved, not when: that depends on how busy the machine is.
#   cmake -DAPP=... -DSCRIPT=... -DDIR=(a folder of its own) -P midi_chords.cmake
set(ENV{SDL_VIDEODRIVER} dummy)
set(ENV{SDL_AUDIODRIVER} dummy)
file(REMOVE_RECURSE ${DIR})
file(MAKE_DIRECTORY ${DIR})
execute_process(COMMAND ${APP} --config none.cfg --screen stage --prints-dir ${DIR}/prints --script ${SCRIPT}
  WORKING_DIRECTORY ${DIR} OUTPUT_VARIABLE log ERROR_VARIABLE err RESULT_VARIABLE ended)
if(NOT ended STREQUAL "0")
  message(FATAL_ERROR "the app ended with ${ended}\n---- the app said\n${log}\n${err}")
endif()
set(notes "")
if(EXISTS ${DIR}/prints/prints.txt)
  file(READ ${DIR}/prints/prints.txt notes)
endif()
set(all "${log}\n${notes}")
foreach(want
    "play: chord F, keys 41 45 48,"
    "play: chord F is heard"
    "play: chord not found, keys 41"
    "play: chord Am, keys 45,"
    "play: chord Am is heard"
    "play: chord Dm is heard"
    "print: SAVED[^\n]*bar_hand.wav"
    "bar_hand.wav . by hand: F [0-9]+.[1-4], loop [0-9]+.1, Dm [0-9]+.[1-4], loop [0-9]+.1 . written: Am Fadd9 C G7 "
    "bar_hand_lead.wav . by hand: F "
    "play: the band is stopped, so the chord sounds by itself, 3 notes"
    "play: chord Em is heard at bar 1 beat 1\n"
    "midi: keyboard 1 is gone")
  if(NOT all MATCHES "${want}")
    message(FATAL_ERROR "missing: ${want}\n---- the app said\n${all}\n${err}")
  endif()
endforeach()
