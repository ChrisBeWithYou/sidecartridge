#!/usr/bin/env bash
# The launch script of the handheld port, run as it is with a made-up launcher, app and processor folder
# in a temporary directory: is the processor's setting changed, and put back however the app ends?
#
#   bash tests/test_launch_script.sh
set -u

SCRIPT="$(cd "$(dirname "$0")/.." && pwd)/packaging/portmaster/sidecartridge/Sidecartridge.sh"
T="$(mktemp -d)"
trap 'rm -rf "$T"' EXIT
FAILS=0
GAME="$T/roms/ports/sidecartridge"
CPU="$T/cpufreq"

if [ -d /opt/system/Tools/PortMaster ] || [ -d /opt/tools/PortMaster ]; then
  echo "a real launcher is installed here, and the script would use it: not run"
  exit 0
fi

check() { # what, wanted, got
  if [ "$2" != "$3" ]; then echo "FAIL $CASE: $1: wanted '$2', got '$3'"; FAILS=$((FAILS + 1)); fi
}
logged() {
  if ! grep -qF -- "$1" "$GAME/log.txt"; then
    echo "FAIL $CASE: not in the log: $1"; sed 's/^/    /' "$GAME/log.txt"; FAILS=$((FAILS + 1))
  fi
}
gov() { cat "$CPU/$1/scaling_governor"; }
policy() { # name, governor, governors offered
  mkdir -p "$CPU/$1"
  echo "$2" > "$CPU/$1/scaling_governor"
  echo "$3" > "$CPU/$1/scaling_available_governors"
  echo 1512000 > "$CPU/$1/scaling_cur_freq"
}
ALL="interactive conservative ondemand userspace powersave performance schedutil"

fresh() { # case name; then the body of the app on stdin
  CASE="$1"
  rm -rf "$T/roms" "$CPU" "$T/seen" "$T/share"
  mkdir -p "$GAME/conf" "$CPU" "$T/share/PortMaster" "$T/bin"
  cat > "$T/share/PortMaster/control.txt" <<END
directory="${T#/}/roms"
DEVICE_ARCH=test CFW_NAME=test CFW_VERSION=1 DEVICE_CPU=test DISPLAY_WIDTH=640 DISPLAY_HEIGHT=480
ESUDO="${HELPER:-}" GPTOKEYB2=true sdl_controllerconfig=
get_controls() { :; }
pm_platform_helper() { :; }
pm_finish() { echo "finished"; }
trap 'echo "launcher cleanup"' EXIT
END
  # a sound server whose default output the app moved
  cat > "$T/bin/pactl" <<END
#!/usr/bin/env bash
case "\$1" in
  get-default-sink) cat "$T/sink" ;;
  set-default-sink) echo "\$2" > "$T/sink" ;;
  list) printf '1\tspeaker\n2\tusb\n' ;;
esac
END
  echo speaker > "$T/sink"
  { echo '#!/usr/bin/env bash'
    echo "for p in '$CPU'/policy*; do cat \"\$p/scaling_governor\" >> '$T/seen' 2>/dev/null; done"
    echo "echo usb > '$T/sink'; echo 'app runs'"
    cat; } > "$GAME/sidecartridge.test"
  chmod +x "$T/bin/pactl" "$GAME/sidecartridge.test"
}
launch() { XDG_DATA_HOME="$T/share" SC_CPUFREQ="$CPU" PATH="$T/bin:$PATH" bash "$SCRIPT" >/dev/null 2>&1; }
settle() { # the log is written by a process of its own: wait for its last line
  local i=0
  until grep -q "launcher cleanup" "$GAME/log.txt" 2>/dev/null || [ $i -ge 100 ]; do sleep 0.1; i=$((i + 1)); done
  logged "launcher cleanup" # and the launcher's own EXIT trap still runs
  logged "finished"
}

fresh "normal end" <<< 'exit 0'
policy policy0 schedutil "$ALL"
launch; settle
check "while running" performance "$(cat "$T/seen")"
check "afterwards" schedutil "$(gov policy0)"
logged "speed: policy0 was schedutil, is performance while the app runs (1512 MHz)"
logged "speed: policy0 restored to schedutil (1512 MHz)"
check "order of the log" "route speed app speed route" \
  "$(sed -n 's/^\(route\|speed\|app\).*/\1/p' "$GAME/log.txt" | tr '\n' ' ' | sed 's/ $//')"
logged "route: default output restored to speaker"

fresh "crash" <<< 'kill -SEGV $$'
policy policy0 schedutil "$ALL"
launch; settle
check "while running" performance "$(cat "$T/seen")"
check "afterwards" schedutil "$(gov policy0)"

fresh "app killed" <<< 'kill -KILL $$'
policy policy0 ondemand "$ALL"
launch; settle
check "afterwards" ondemand "$(gov policy0)"

fresh "error exit" <<< 'exit 3'
policy policy0 schedutil "$ALL"
launch; settle
check "afterwards" schedutil "$(gov policy0)"

for sig in TERM INT HUP GROUP; do # GROUP: TERM to everything the script started as well
  # the app takes a moment to stop, as the real one does to save: the setting must not wait for it
  fresh "SIG$sig to the script" <<END
trap 'cat "$CPU/policy0/scaling_governor" > "$T/at-stop"; sleep 0.5; echo stopped > "$T/stopped"; exit 0' TERM
touch "$T/up"
while :; do sleep 0.1; done
END
  rm -f "$T/up" "$T/stopped" "$T/at-stop"
  policy policy0 schedutil "$ALL"
  # started with the signals at their defaults: a shell's background jobs ignore INT
  python3 - "$SCRIPT" "$T" "$CPU" "$sig" <<'PY'
import os, signal, subprocess, sys, time
script, t, cpu, sig = sys.argv[1:]
env = dict(os.environ, XDG_DATA_HOME=t + "/share", SC_CPUFREQ=cpu, PATH=t + "/bin:" + os.environ["PATH"])
def defaults():
    for s in (signal.SIGINT, signal.SIGTERM, signal.SIGHUP):
        signal.signal(s, signal.SIG_DFL)
p = subprocess.Popen(["bash", script], env=env, preexec_fn=defaults, start_new_session=True,
                     stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
for _ in range(100):
    if os.path.exists(t + "/up"):
        break
    time.sleep(0.1)
if sig == "GROUP":
    os.killpg(p.pid, signal.SIGTERM)
else:
    p.send_signal(getattr(signal, "SIG" + sig))
try:
    p.wait(20)
except subprocess.TimeoutExpired:
    p.kill()
    print("the script did not end")
PY
  settle
  check "while running" performance "$(cat "$T/seen")"
  check "when the app was told to stop" schedutil "$(cat "$T/at-stop" 2>/dev/null)"
  check "the app stopped by itself" stopped "$(cat "$T/stopped" 2>/dev/null)"
  check "afterwards" schedutil "$(gov policy0)"
  check "restored once" 1 "$(grep -c 'restored to schedutil' "$GAME/log.txt")"
done

off() { # case name, text of the config file, wanted while running
  fresh "$1" <<< 'exit 0'
  printf '%b' "$2" > "$GAME/conf/sidecartridge.cfg"
  policy policy0 schedutil "$ALL"
  launch; settle
  check "while running" "$3" "$(cat "$T/seen")"
  check "afterwards" schedutil "$(gov policy0)"
}
off "off" 'full_speed = 0\n' schedutil
logged "speed: full_speed is off in the config file"
off "off, spaces, comment, Windows line ends, no last line end" 'style = soul\r\n  full_speed=  off # save battery\r' schedutil
off "commented out" '#full_speed = 0\n# full_speed = 0\n' performance
off "the last line counts" 'full_speed = 0\nfull_speed = 1\n' performance
off "a value that means nothing" 'full_speed = maybe\n' performance
off "not a shell script" 'style = $(touch pwned)\nfull_speed = `touch pwned`\n' performance
check "nothing was run" no "$([ -e "$GAME/pwned" ] && echo yes || echo no)"

fresh "performance not offered" <<< 'exit 0'
policy policy0 schedutil "ondemand powersave schedutil"
launch; settle
check "while running" schedutil "$(cat "$T/seen")"
logged "speed: policy0 stays at schedutil, performance is not offered"

fresh "performance already" <<< "echo powersave > '$CPU/policy0/scaling_governor'"
policy policy0 performance "$ALL"
launch; settle
check "not ours to restore" powersave "$(gov policy0)"
logged "speed: policy0 is at performance already (1512 MHz), left alone"

fresh "two policies" <<< 'exit 0'
policy policy0 schedutil "$ALL"
policy policy4 ondemand "$ALL"
launch; settle
check "while running" "performance performance" "$(tr '\n' ' ' < "$T/seen" | sed 's/ $//')"
check "the first afterwards" schedutil "$(gov policy0)"
check "the second afterwards" ondemand "$(gov policy4)"

fresh "changed meanwhile" <<< "echo powersave > '$CPU/policy0/scaling_governor'"
policy policy0 schedutil "$ALL"
launch; settle
check "afterwards" schedutil "$(gov policy0)"
logged "speed: policy0 was changed to powersave by something else meanwhile"

# root may write a read-only file, so the refusal comes from the privilege helper there
HELPER=false fresh "refused" <<< 'exit 0'
policy policy0 schedutil "$ALL"
chmod a-w "$CPU/policy0/scaling_governor"
launch; settle
check "while running" schedutil "$(cat "$T/seen")"
logged "speed: policy0 stays at schedutil, the change was refused"
logged "app runs"

fresh "no processor folder" <<< 'exit 0'
rm -rf "$CPU"
launch; settle
logged "going on without"
logged "app runs"

[ "$FAILS" = 0 ] && echo "test_launch_script: all passed"
exit "$((FAILS > 0))"
