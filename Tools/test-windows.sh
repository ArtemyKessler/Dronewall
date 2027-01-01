#!/usr/bin/env bash
# Runs every check on the Windows build under Wine. Prints a line per check and fails if any fails.
set -uo pipefail
cd "$(dirname "$0")/.."
root=$PWD; work=$(mktemp -d); cache=${XDG_CACHE_HOME:-$HOME/.cache}/dronewall; mkdir -p "$cache"
if [ ! -f "$cache/pluginval.exe" ]; then
  curl -fsSL -o "$work/pv.zip" https://github.com/Tracktion/pluginval/releases/latest/download/pluginval_Windows.zip && unzip -qo "$work/pv.zip" -d "$cache"
fi
port=48123; python3 Tests/mock_tone3000.py $port "$root/build-win/_deps/namcore-src/example_models" > "$work/mock.log" 2>&1 & mock=$!
trap 'kill $mock 2>/dev/null; rm -rf "$work"' EXIT
cat > "$work/run.sh" <<'IN'
openbox >/dev/null 2>&1 & sleep 1
cd "$ROOT"; w() { winepath -w "$1" 2>/dev/null; }
wineboot -i >/dev/null 2>&1
B=build-win; P=$(w "$ROOT/$B/Dronewall_artefacts/Release/VST3/Dronewall.vst3"); M=$ROOT/$B/_deps/namcore-src/example_models
fails=0
check() { local name=$1 limit=$2; shift 2; timeout "$limit" wine "$@" > "$WORK/$name.log" 2>&1; local r=$?; [ $r = 0 ] && echo "ok    $name" || { echo "FAIL  $name ($r)"; grep -E "FAIL|!!!" "$WORK/$name.log" | head; tail -5 "$WORK/$name.log"; fails=$((fails+1)); }; }
check sound    400 $B/dwtest_artefacts/Release/dwtest.exe "$(w "$M")" "$(w "$WORK/out")"
check tone3000 200 $B/dwtest_artefacts/Release/dwtest.exe x "$(w "$WORK/outt")" tones
check captures 150 $B/dwhost_artefacts/Release/dwhost.exe "$P" "$(w "$M/A2.nam")" "$(w "$M/slimmable_container.nam")" "$(w "$M/wavenet_a1_standard.nam")" "$(w "$M/lstm.nam")"
check window    80 $B/dwhost_artefacts/Release/dwhost.exe "$P"
# The editor test of pluginval hangs under Wine with any plugin, even an empty one; "window" covers it.
check pluginval 250 "$CACHE/pluginval.exe" --strictness-level 8 --validate-in-process --skip-gui-tests --timeout-ms 200000 --validate "$P"
exit $fails
IN
# A clean environment: memory settings such as LD_PRELOAD or MALLOC_* make Wine crash at start.
env -i PATH=/usr/local/bin:/usr/bin:/bin HOME="$HOME" ROOT="$root" WORK="$work" CACHE="$cache" WINEPREFIX="$cache/wine" LANG=C.UTF-8 LC_ALL=C.UTF-8 \
  WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml=" DW_T3K_ORIGIN=http://127.0.0.1:$port xvfb-run -a -s "-screen 0 1280x800x24" bash "$work/run.sh"
