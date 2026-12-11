#!/bin/sh
# The opening image's options and reports, and cgsixdemo, against the test
# double and the simulated clock. Never draws and never measures XGL.
# GPL-2.0-or-later; see COPYING.
set -eu

bench=${1:-./build/xglbench-profile-test}
demo=${2:-./build/cgsixdemo-test}
test_dir=build/logo-test-$$
mkdir -p "$test_dir"
trap 'rm -rf "$test_dir"' 0
trap 'exit 1' 1 2 3 15
out=$test_dir/output
log=$test_dir/log

fail()
{
    echo "Logo test failed: $*" >&2
    if test -f "$out"; then cat "$out" >&2; fi
    exit 1
}

# Lines of the log that begin with $1.
count()
{
    grep -c "^$1" "$log" || true
}

# How many different places the first solid and the logo were drawn at.
places()
{
    grep '^logo-at ' "$log" | sort -u | wc -l | tr -d ' '
}

# One short case after the picture. The test double draws a picture only
# when XB_TEST_LOGO is set; 0 is a window that stays open.
run()
{
    rm -f "$log"
    XB_TEST_LOG="$log" "$bench" -quick -test overhead/swap "$@" >"$out" 2>&1
}

# The demo, silent, for $1 pictures: the program, then its options.
look()
{
    pictures=$1
    what=$2
    shift 2
    rm -f "$log"
    XB_TEST_LOGO=$pictures XB_TEST_LOG="$log" $what -nosound "$@" >"$out" 2>&1
}

# The demo's -detail is 1, 2 or 3: anything else is refused before a window opens.
for program in "$bench -demo" "$demo"; do
    for bad in '-detail' '-detail 0' '-detail 4' '-detail 2x'; do
        if look 2 "$program" $bad; then fail "$program accepted $bad"; fi
        test -f "$log" && fail "$program opened a window before refusing $bad"
    done
done

# With no picture drawn, a run is as it was before there was one.
run || fail "a run without a picture failed"
grep 'logo/' "$out" >/dev/null && fail "a picture that was not drawn was reported"
grep 'Opening image' "$out" >/dev/null && fail "a picture that was not drawn was announced"
test "$(count logo)" = 0 || fail "the log has a picture"

# Moving, by default: drawn again and again for its five seconds, set off
# the same way every run, and silent.
XB_TEST_LOGO=0 run -csv "$test_dir/moving.csv" || fail "the moving picture failed the run"
grep '^Opening image: 5 seconds' "$out" >/dev/null || fail "the picture was not announced"
grep '^\[[0-9]*x[0-9]*\] logo/animated$' "$out" >/dev/null || fail "the first picture was not named as a case is"
grep '^logo/animated  *[0-9.]* ' "$out" >/dev/null || fail "no logo/animated result"
grep 'logo/still' "$out" >/dev/null && fail "the moving picture was reported as still"
test "$(count 'logo ')" -ge 40 || fail "the moving picture was drawn too few times"
test "$(places)" -ge 20 || fail "the moving picture did not move"
grep '^open 320 240' "$log" >/dev/null || fail "the picture was not in the test's window"
grep '^logo-fresh 4072 3200240' "$log" >/dev/null || fail "the picture was not made for the window, at detail 2"
grep '^trial,320,240,"logo/animated",ok,1,' "$test_dir/moving.csv" >/dev/null || fail "no CSV trial row"
grep '^summary,320,240,"logo/animated",ok,-1,' "$test_dir/moving.csv" >/dev/null || fail "no CSV summary row"
grep 'Logo moving, 4,808 lit triangles' "$out" >/dev/null || fail "the summary sheet omits the moving picture"
awk '/^Logo moving, / { seen = 1; if (length($0) > 79) bad = 1 } END { exit bad || !seen }' "$out" ||
    fail "the moving picture's summary row does not fit 80 columns"
# Glass, the default, sends the solids twice: the ZX's figure had no glass.
grep '^Logo moving, 4,808 lit triangles .* not measured$' "$out" >/dev/null ||
    fail "the moving picture as glass was set beside the ZX's, which had none"
grep '^1 of 1 planned cases completed' "$out" >/dev/null || fail "the picture was counted as a case"
test "$(count "text ")" = 0 || fail "the benchmark's picture has text on it"
# Its line is after the table's heading and before the first case's.
awk '/^Test  *total_ms/ { head = NR } /^logo\/animated/ { logo = NR } /^overhead\/swap / { first = NR }
     END { exit !(head && head < logo && logo < first) }' "$out" || fail "logo/animated is not at the head of the table"
# One run's five seconds are another's, though the time of day, which chance
# would be taken from, has moved on.
grep '^logo-at ' "$log" >"$test_dir/first"
sleep 2
XB_TEST_LOGO=0 run || fail "a second run failed"
grep '^logo-at ' "$log" >"$test_dir/second"
cmp -s "$test_dir/first" "$test_dir/second" || fail "two runs' pictures did not move the same way"
# Where XGL cannot blend nothing is seen through and nothing is drawn twice:
# 4,072 triangles, the ZX's own picture, which is set beside it.
XB_TEST_NO_BLEND=1 XB_TEST_LOGO=0 run || fail "the picture failed where nothing blends"
grep '^Logo moving, 4,072 lit triangles .* 43,900/s, 92.8 ms  *[0-9.>]*x*$' "$out" >/dev/null ||
    fail "the moving picture is not set beside the ZX's"

# The demo's options are the demo's alone: without -demo each is refused,
# saying why, before anything is opened, for the benchmark's picture is made
# the same way every run. -demo 0 is no demo.
for option in -animate '-animate 0' -noanimate -sound -nosound '-detail 1' -trans -notrans -glass -noglass \
              -shadows -noshadows '-flash 2' -noflash -fps -nofps -autoreset -noautoreset '-demo 0 -shadows'; do
    if XB_TEST_LOGO=0 run $option; then fail "the benchmark took $option"; fi
    test -f "$log" && fail "$option was refused after XGL was opened"
    name=${option#-demo 0 }
    grep -e "^${name%% *} is for the demo" "$out" >/dev/null || fail "$option was refused without saying why"
done
# -nologo is the benchmark's: the demo, which is the picture alone, refuses
# it in any form, and so does cgsixdemo.
for refused in "$bench -demo -nologo" "$bench -nologo -demo" "$bench -demo -logo 0" "$bench -logo 1 -demo" \
               "$demo -nologo" "$demo -logo 0"; do
    if look 2 "$refused"; then fail "$refused was taken"; fi
    test -f "$log" && fail "$refused was refused after XGL was opened"
done
look 2 "$bench -demo -nologo" && fail "-demo -nologo was taken"
grep '^-nologo is for the benchmark' "$out" >/dev/null || fail "-demo -nologo was refused without saying why"

# -nologo: none, though one could be drawn.
XB_TEST_LOGO=0 run -nologo || fail "-nologo failed the run"
test "$(count logo)" = 0 || fail "-nologo drew a picture"
grep 'logo/\|Opening image' "$out" >/dev/null && fail "-nologo reported a picture"

# Each -no option is its option with 0, and 1 or no number is on: the later counts.
XB_TEST_LOGO=0 run -logo 0 || fail "-logo 0 failed the run"
test "$(count logo)" = 0 || fail "-logo 0 drew a picture"
XB_TEST_LOGO=0 run -nologo -logo 1 || fail "-logo 1 failed the run"
test "$(count logo)" -gt 0 || fail "-logo 1 did not undo -nologo"
XB_TEST_LOGO=0 run -nologo -logo || fail "-logo failed the run"
test "$(count logo)" -gt 0 || fail "-logo did not undo -nologo"
for program in "$bench -demo" "$demo"; do
    for same in '-trans 0' '-trans off' '-notrans' '-trans -notrans' '-trans on -trans 0'; do
        look 40 "$program" $same || fail "$program $same failed"
        test "$(count 'clear ')" = 0 || fail "$program $same left the solids transparent"
    done
    for same in '-trans' '-trans 1' '-trans on' '-notrans -trans' '-notrans -trans 1'; do
        look 40 "$program" $same || fail "$program $same failed"
        test "$(count 'clear 45 ')" = 40 || fail "$program $same did not make the solids transparent"
    done
    for same in '-noanimate' '-animate 0' '-animate off' '-animate -noanimate'; do
        look 2 "$program" $same || fail "$program $same failed"
        test "$(places)" = 1 || fail "$program $same moved"
    done
    for same in '-animate' '-animate 1' '-animate on' '-noanimate -animate'; do
        look 40 "$program" $same || fail "$program $same failed"
        test "$(places)" -ge 10 || fail "$program $same did not move"
    done
done

# A switch alone is on, as with "on" or 1; "off" is 0.
XB_TEST_LOGO=0 run -logo off || fail "-logo off failed the run"
test "$(count logo)" = 0 || fail "-logo off drew a picture"
for program in "$bench -demo" "$demo"; do
    for same in '-shadows' '-shadows on' '-shadows 1' '-shadows off -shadows'; do
        look 40 "$program" $same || fail "$program $same failed"
        test "$(count 'shade ')" = 40 || fail "$program $same drew no shadows"
    done
    for same in '-shadows off' '-shadows 0' '-shadows -shadows off' '-shadows -noshadows' '-noshadows -fps -nofps'; do
        look 40 "$program" $same || fail "$program $same failed"
        test "$(count 'shade ')" = 0 || fail "$program $same drew shadows"
    done
done
look 40 "$demo" -shadows on -fps 1 -trans off || fail "cgsixdemo failed with switches set by word"
test "$(count 'shade ')" = 40 && test "$(count 'clear ')" = 0 || fail "cgsixdemo did not take on and off"

# A run at two window sizes shows the picture again at the second, from the
# start of its motion, and times it there as at the first: a row in that
# size's table and in the CSV, a line in each summary and in the comparison.
rm -f "$log"
XB_TEST_LOGO=0 XB_TEST_LOG="$log" "$bench" -long -test overhead/swap -seconds .001 -warmup 0 -repeats 1 \
    -rest 1 -csv "$test_dir/two.csv" >"$out" 2>&1 || fail "the run at two sizes failed"
test "$(grep -c '^logo/animated  *[0-9.]* ' "$out")" = 2 || fail "the picture was not timed at both sizes"
test "$(grep -c '^Opening image: 5 seconds' "$out")" = 1 || fail "the picture was announced twice"
grep '^\[320x240\] logo/animated$' "$out" >/dev/null || fail "the first picture was not named as it began"
grep '^\[640x480\] logo/animated$' "$out" >/dev/null || fail "the second picture was not named as it began"
awk '/^Drawable: 640x480/ { second = 1 } second && /^logo\/animated / { found = 1 } END { exit !found }' "$out" ||
    fail "the second picture is not in the second size's table"
grep '^summary,320,240,"logo/animated",ok,-1,' "$test_dir/two.csv" >/dev/null &&
    grep '^summary,640,480,"logo/animated",ok,-1,' "$test_dir/two.csv" >/dev/null ||
    fail "the CSV lacks the picture at one of the sizes"
test "$(grep -c '^Logo moving, 4,808 lit triangles ' "$out")" = 2 || fail "a summary sheet omits the picture"
grep '^  logo/animated  *render  *[0-9.]*x; total  *[0-9.]*x$' "$out" >/dev/null ||
    fail "the size comparison omits the picture"
grep '^logo-fresh 4072 3200240' "$log" >/dev/null && grep '^logo-fresh 4072 6400480' "$log" >/dev/null ||
    fail "the picture was not made again for the larger window"
grep 'Completed 2 cases' "$out" >/dev/null || fail "the pictures were counted as cases"
XB_TEST_LOGO=0 "$bench" -long -nologo -test overhead/swap -seconds .001 -warmup 0 -repeats 1 -rest 1 \
    >"$out" 2>&1 || fail "-nologo at two sizes failed"
grep -i 'logo' "$out" >/dev/null && fail "-nologo showed a picture at the second size"

# -summary keeps the picture's line and says nothing of it meanwhile.
XB_TEST_LOGO=0 run -summary || fail "-summary failed with a picture"
grep 'Logo moving, 4,808 lit triangles' "$out" >/dev/null || fail "-summary omits the picture"
grep 'Opening image' "$out" >/dev/null && fail "-summary announced the picture"

# The demo's -detail: coarser is fewer triangles.
for program in "$bench -demo" "$demo"; do
    look 2 "$program" -detail 1 || fail "$program -detail 1 failed"
    coarse=$(sed -n 's/^logo-fresh \([0-9]*\) .*/\1/p' "$log")
    look 2 "$program" -detail 3 || fail "$program -detail 3 failed"
    fine=$(sed -n 's/^logo-fresh \([0-9]*\) .*/\1/p' "$log")
    test "$coarse" = 1850 && test "$fine" = 6258 || fail "$program -detail did not change the triangles ($coarse, $fine)"
done

# -demo, and cgsixdemo, which is the same: only the picture, moving, in a
# square window of its own, until the window is closed. No case is run.
for program in "$bench -demo" "$bench -quick -demo -test overhead/swap" "$demo"; do
    rm -f "$log"
    XB_TEST_LOGO=40 XB_TEST_LOG="$log" $program >"$out" 2>&1 || fail "$program failed"
    grep '^cgsixdemo (xglbench ' "$out" >/dev/null || fail "$program did not say what it is"
    grep 'frames a second' "$out" >/dev/null || fail "$program did not say how fast it drew"
    grep 'Profile:\|planned cases\|total_ms\|Opening image' "$out" >/dev/null && fail "$program ran the benchmark"
    grep '^open 512 512' "$log" >/dev/null || fail "$program did not open 512x512"
    test "$(count logo)" = 80 || fail "$program did not draw until its window closed"
    test "$(places)" -ge 10 || fail "$program did not move"
    test "$(count "text ")" = 0 || fail "$program drew text unasked"
    grep '^close 512 512' "$log" >/dev/null || fail "$program did not close its window"
done
for program in "$bench -demo -noanimate" "$demo -noanimate"; do
    rm -f "$log"
    XB_TEST_LOGO=2 XB_TEST_LOG="$log" $program -winsize 640 480 >"$out" 2>&1 || fail "$program failed"
    grep 'a still image' "$out" >/dev/null || fail "$program did not say it was still"
    grep '^open 640 480' "$log" >/dev/null || fail "$program ignored -winsize"
    test "$(places)" = 1 || fail "$program moved"
done
# The demo sets off by chance, which is taken from the time of day: one
# started two seconds after another does not go the same way.
rm -f "$log"
XB_TEST_LOGO=40 XB_TEST_LOG="$log" "$demo" -nosound >"$out" 2>&1 || fail "the demo failed"
grep '^logo-at ' "$log" >"$test_dir/first"
sleep 2
rm -f "$log"
XB_TEST_LOGO=40 XB_TEST_LOG="$log" "$demo" -nosound >"$out" 2>&1 || fail "the demo failed a second time"
grep '^logo-at ' "$log" >"$test_dir/second"
test "$(wc -l <"$test_dir/second")" = 40 || fail "the demo drew too little to compare"
cmp -s "$test_dir/first" "$test_dir/second" && fail "two demos set off the same way"
# Typing a word in the demo puts another board in the logo's place: "priem"
# IBM's PGC, "curtis" a Sun GX of one kind or the other and, typed again,
# the other kind, and "sun" the logo again, each board lighter than the
# logo. "priem" typed again changes nothing.
for program in "$bench -demo" "$demo"; do
    rm -f "$log"
    XB_TEST_LOGO=60 XB_TEST_KEYS=..priem...priem..curtis..curtis..sun.. XB_TEST_LOG="$log" \
        $program -nosound >"$out" 2>&1 || fail "$program failed with words typed"
    made=$(sed -n 's/^logo-fresh \([0-9]*\) .*/\1/p' "$log" | tr '\n' ' ')
    set -- $made
    test $# = 5 || fail "$program did not change its picture four times ($made)"
    test "$1" = 4072 && test "$5" = 4072 || fail "$program did not start and end with the logo ($made)"
    test "$2" -lt 4072 && test "$3" -lt 4072 && test "$4" -lt 4072 || fail "$program showed a board too heavy ($made)"
    test "$2" != "$3" && test "$3" != "$4" && test "$2" != "$4" || fail "$program did not show three boards ($made)"
done
# -autoreset M: a board in the logo's place gives way to the logo M minutes
# after it came. Alone it is 5 minutes; 0, off or -noautoreset is never.
for program in "$bench -demo" "$demo"; do
    for args in "-autoreset 0.005" "-autoreset" "-autoreset 0.005 -noautoreset" \
                "-autoreset 0.005 -autoreset off" ""; do
        rm -f "$log"
        XB_TEST_LOGO=80 XB_TEST_KEYS=..curtis XB_TEST_LOG="$log" $program -nosound $args >"$out" 2>&1 ||
            fail "$program $args failed"
        made=$(sed -n 's/^logo-fresh \([0-9]*\) .*/\1/p' "$log" | tr '\n' ' ')
        set -- $made
        if test "$args" = "-autoreset 0.005"; then
            test $# = 3 && test "$3" = 4072 || fail "$program $args did not bring the logo back ($made)"
        else
            test $# = 2 || fail "$program $args did not keep the board ($made)"
        fi
    done
    for bad in "-autoreset -1" "-autoreset x" "-autoreset 200000"; do
        XB_TEST_LOGO=5 $program $bad >"$out" 2>&1 && fail "$program took $bad"
    done
done
# The benchmark's own picture is the logo whatever is typed.
XB_TEST_LOGO=0 XB_TEST_KEYS=priem run || fail "a run with a word typed failed"
test "$(count logo-fresh)" = 1 && grep '^logo-fresh 4072 ' "$log" >/dev/null || fail "typing changed the benchmark's picture"
# -fps: the rate, in the picture, once there is a rate to show.
for program in "$bench -demo -fps" "$demo -fps"; do
    rm -f "$log"
    XB_TEST_LOGO=40 XB_TEST_LOG="$log" $program >"$out" 2>&1 || fail "$program failed"
    grep '^text [0-9][0-9.]* FPS$' "$log" >/dev/null || fail "$program showed no rate"
done
# A still image is drawn a third time, to carry what its drawing took.
rm -f "$log"
XB_TEST_LOGO=3 XB_TEST_LOG="$log" "$demo" -fps -noanimate >"$out" 2>&1 || fail "the still demo with -fps failed"
test "$(count "text ")" = 1 || fail "the still demo showed no rate"
# Where no picture can be drawn the demo has nothing to show, and says so.
if "$demo" >"$out" 2>&1; then fail "a demo with no picture succeeded"; fi
# cgsixdemo's help is its own; xglbench's names the options.
"$demo" -help >"$out" 2>&1
test "$(sed -n '1s/ .*//p' "$out")" = cgsixdemo || fail "cgsixdemo's help is not its own"
grep -e '-noanimate' "$out" >/dev/null && grep -e '-fps' "$out" >/dev/null || fail "cgsixdemo's help omits its options"
grep -e '-nosound' "$out" >/dev/null || fail "cgsixdemo's help omits -nosound"
grep -e '-trans' "$out" >/dev/null && grep -e '-notrans' "$out" >/dev/null || fail "cgsixdemo's help omits -trans"
grep '75% opaque' "$out" >/dev/null || fail "cgsixdemo's help does not say how opaque"
grep -e '-shadows' "$out" >/dev/null || fail "cgsixdemo's help omits -shadows"
grep -e '-glass' "$out" >/dev/null || fail "cgsixdemo's help omits -glass"
grep -e '-flash \[N\]' "$out" >/dev/null && grep -e '-noflash' "$out" >/dev/null || fail "cgsixdemo's help omits -flash"
grep -e '-autoreset \[M\]' "$out" >/dev/null || fail "cgsixdemo's help omits -autoreset"
grep -e '-nologo' -e ' -logo' "$out" >/dev/null && fail "cgsixdemo's help names -nologo"
"$bench" -help >"$out" 2>&1
grep '75% opaque' "$out" >/dev/null || fail "help does not say how opaque"
for option in -nologo -animate -detail -demo -noanimate -fps -sound -nosound -trans -notrans -shadows -glass -flash -noflash \
              -autoreset -noautoreset; do
    grep -e "$option" "$out" >/dev/null || fail "help omits $option"
done
# -nologo is with the benchmark's options, and the demo's are under -demo.
awk '/^  -nologo / { logo = NR } /^The demo/ { demo = NR } /^  -demo / { d = NR } /^  -noanimate / { a = NR }
     /^  -autoreset / { r = NR } /^The display/ { display = NR }
     END { exit !(logo && logo < demo && demo < d && d < a && a < r && r < display) }' "$out" ||
    fail "the help does not put -nologo with the benchmark and the demo's options under -demo"

# Sound. A development host has no audio device: XB_TEST_SOUND names a file
# that is given what one would be. A moving demo has sound unless told not;
# a still one has nothing to sound; the benchmark's picture never has it, for
# the processor would make it and the time would not be the picture's alone.
sound=$test_dir/sound
frames()
{
    if test -f "$sound"; then echo $(($(wc -c <"$sound") / 4)); else echo none; fi
}
for program in "$bench -demo" "$demo"; do
    rm -f "$sound" "$log"
    XB_TEST_SOUND="$sound" XB_TEST_LOGO=40 XB_TEST_LOG="$log" $program >"$out" 2>&1 || fail "$program failed with sound"
    test "$(frames)" != none && test "$(frames)" -ge 500 || fail "$program made no sound"
    test $(($(wc -c <"$sound") % 4)) = 0 || fail "$program left half a frame of sound"
    test "$(count logo)" = 80 || fail "$program drew differently with sound"
    rm -f "$sound" "$log"
    XB_TEST_SOUND="$sound" XB_TEST_LOGO=40 XB_TEST_LOG="$log" $program -nosound >"$out" 2>&1 || fail "$program -nosound failed"
    test "$(frames)" = none || fail "$program -nosound made sound"
    test "$(count logo)" = 80 || fail "$program -nosound did not draw"
    XB_TEST_SOUND="$sound" XB_TEST_LOGO=2 XB_TEST_LOG="$log" $program -noanimate >"$out" 2>&1 || fail "$program -noanimate failed"
    test "$(frames)" = none || fail "$program -noanimate made sound"
    for options in '-sound 0' '-sound off' '-sound -nosound' '-sound 1 -sound 0'; do
        rm -f "$sound"
        XB_TEST_SOUND="$sound" XB_TEST_LOGO=10 $program $options >"$out" 2>&1 || fail "$program $options failed"
        test "$(frames)" = none || fail "$program $options made sound"
    done
    for options in '-sound' '-sound 1' '-sound on' '-nosound -sound' '-sound 0 -sound 1'; do
        rm -f "$sound"
        XB_TEST_SOUND="$sound" XB_TEST_LOGO=10 $program $options >"$out" 2>&1 || fail "$program $options failed"
        test "$(frames)" != none || fail "$program $options made no sound"
    done
done
rm -f "$sound"
XB_TEST_SOUND="$sound" XB_TEST_LOGO=0 run -csv "$test_dir/sound.csv" || fail "the picture failed with a sound device"
test "$(frames)" = none || fail "the benchmark's picture made sound"
grep '^logo/animated  *[0-9.]* ' "$out" >/dev/null || fail "no logo/animated result with a sound device"
grep 'logo/animated.*glass; in motion' "$test_dir/sound.csv" >/dev/null || fail "the result does not say it was in motion"
# Where no device will play it, the picture is as it is without.
rm -f "$sound" "$log"
XB_TEST_LOGO=40 XB_TEST_LOG="$log" "$demo" >"$out" 2>&1 || fail "the demo failed with no sound device"
test "$(count logo)" = 80 || fail "the demo did not draw with no sound device"

# Solids seen through: by default as glass, 55% opaque. The test double logs
# "clear 45" for each picture it is asked to draw so, and "clear 25" for one
# drawn once, 75% opaque. XB_TEST_DEVICE gives it another device's name:
# they are seen through on every device; the detail is by the device.
for device in Sun:FFB Sun:AFB Sun:LEO Sun:SX Test:double; do
    XB_TEST_DEVICE=$device XB_TEST_LOGO=0 run -csv "$test_dir/clear.csv" || fail "the picture failed on $device"
    test "$(count 'clear 45 ')" -ge 40 || fail "$device does not have transparent solids"
    grep 'logo/animated.*solids 55% opaque, glass' "$test_dir/clear.csv" >/dev/null ||
        fail "the result on $device does not say the solids were transparent"
    case $device in
    Sun:FFB|Sun:AFB) made=6258 ;;
    Sun:SX) made=1850 ;;
    *) made=4072 ;;
    esac
    grep "^logo-fresh $made " "$log" >/dev/null || fail "$device is not at its detail"
done
# A device that cannot blend draws them solid, and says nothing of it unless
# the demo was asked for -trans, which is told so once.
XB_TEST_NO_BLEND=1 XB_TEST_LOGO=0 run || fail "the picture failed where nothing blends"
test "$(count 'clear ')" = 0 || fail "solids were blended where nothing blends"
grep 'XGL reports no transparency' "$out" >/dev/null && fail "a default that cannot be had was complained of"
for program in "$bench -demo" "$demo"; do
    XB_TEST_NO_BLEND=1 look 40 "$program" -trans || fail "$program -trans failed where nothing blends"
    test "$(count 'clear ')" = 0 || fail "$program blended the solids where nothing blends"
    test "$(grep -c 'XGL reports no transparency' "$out")" = 1 || fail "$program -trans was not told that nothing blends"
    # The demo says on leaving how they were drawn.
    look 40 "$program" -trans || fail "$program -trans failed"
    grep 'solids 55% opaque, glass' "$out" >/dev/null || fail "$program -trans did not say so"
    XB_TEST_DEVICE=Sun:AFB look 40 "$program" -notrans || fail "$program -notrans failed"
    test "$(count 'clear ')" = 0 || fail "$program -notrans left the solids transparent"
    grep 'solids [0-9]*% opaque' "$out" >/dev/null && fail "$program -notrans said the solids were transparent"
done

# The benchmark's picture: as glass, without shadows, and its result says so.
XB_TEST_LOGO=0 run -csv "$test_dir/shade.csv" || fail "the picture failed"
test "$(count 'shade ')" = 0 || fail "the benchmark's picture has shadows"
test "$(count 'glass 1 ')" -ge 40 && test "$(count 'glass 1 ')" = "$(count 'logo-at ')" ||
    fail "the benchmark's picture is not glass"
test "$(count 'clear 45 ')" = "$(count 'logo-at ')" && test "$(count 'clear 25 ')" = 0 ||
    fail "the benchmark's solids are not 55% opaque"
grep 'logo/animated.*highlights, solids 55% opaque, glass; in motion' "$test_dir/shade.csv" >/dev/null ||
    fail "the result does not say how the picture was made"
# In the demo: shadows on the walls only when asked for, and then on every
# picture; glass by default and with -glass, every picture then seen through
# 55% opaque where it is otherwise 75%; and with nothing seen through, no
# glass to show. The demo says on leaving which it drew.
for program in "$bench -demo" "$demo"; do
    look 40 "$program" -shadows || fail "$program -shadows failed"
    test "$(count 'shade ')" = 40 || fail "$program -shadows drew no shadows"
    test "$(count 'glass 1 ')" = 40 || fail "$program drew no glass with -shadows"
    grep 'solids 55% opaque, glass, wall shadows' "$out" >/dev/null || fail "$program -shadows did not say so"
    look 40 "$program" || fail "$program failed"
    test "$(count 'shade ')" = 0 || fail "$program drew shadows unasked"
    grep 'wall shadows' "$out" >/dev/null && fail "$program said it drew shadows unasked"
    for same in '' '-glass' '-glass on' '-glass 1' '-noglass -glass'; do
        look 40 "$program" $same || fail "$program ${same:-alone} failed"
        test "$(count 'glass 1 ')" = 40 || fail "$program ${same:-alone} did not draw every picture as glass"
        test "$(count 'clear 45 ')" = 40 && test "$(count 'clear 25 ')" = 0 ||
            fail "$program ${same:-alone}: the solids are not 55% opaque"
        grep 'solids 55% opaque, glass' "$out" >/dev/null || fail "$program ${same:-alone} does not say glass"
    done
    for same in '-glass off' '-glass 0' '-noglass' '-glass -noglass'; do
        look 40 "$program" $same || fail "$program $same failed"
        test "$(count 'glass ')" = 0 || fail "$program $same drew glass"
        test "$(count 'clear 25 ')" = 40 || fail "$program $same: the solids are not 75% opaque"
        grep 'solids 75% opaque' "$out" >/dev/null || fail "$program $same does not say 75% opaque"
        grep ', glass' "$out" >/dev/null && fail "$program $same says glass"
    done
    look 40 "$program" -glass -notrans || fail "$program -glass -notrans failed"
    test "$(count 'glass 1 ')" = 0 || fail "$program -glass -notrans saw through the solids"
    grep ', glass' "$out" >/dev/null && fail "$program -glass -notrans says glass"
done
# Flashes: when two solids meet in the benchmark's picture, which they do in
# its five seconds. In the demo, which sets off by chance, -flash 2 has a
# solid flash when it bumps into anything, which some do in 200 pictures,
# and -flash 0 or -noflash never; the later of them counts. Which bumps
# flash at each setting is build/test_logo's to check.
XB_TEST_LOGO=0 run || fail "the opening image failed"
test "$(count 'flash ')" -ge 1 || fail "no solid flashed in the opening image"
for program in "$bench -demo" "$demo"; do
    for bad in "-flash 3" "-flash x" "-shadows 2" "-trans maybe" "-glass 2"; do
        look 40 "$program" $bad && fail "$program took $bad"
    done
    for same in '-flash 0' '-flash off' '-noflash' '-flash 2 -flash off' '-flash 2 -noflash' '-flash -flash 0'; do
        look 200 "$program" $same || fail "$program $same failed"
        test "$(count 'flash ')" = 0 || fail "$program $same left the solids flashing"
    done
    for same in '-flash 2' '-noflash -flash 2' '-flash 0 -flash 2'; do
        look 200 "$program" $same || fail "$program $same failed"
        test "$(count 'flash ')" -ge 1 || fail "$program $same flashed nothing"
    done
    for same in '-flash' '-flash on' '-flash 1' '-noflash -flash'; do
        look 2 "$program" $same || fail "$program $same failed"
    done
done
# The shadows move with what throws them, and a still image has them too.
for program in "$bench -demo" "$demo"; do
    look 40 "$program" -shadows || fail "$program -shadows failed"
    test "$(grep '^shade ' "$log" | sort -u | wc -l | tr -d ' ')" -gt 1 ||
        fail "$program: the shadows did not change as things moved"
    look 2 "$program" -noanimate -shadows || fail "$program -noanimate -shadows failed"
    test "$(count 'shade ')" = 2 || fail "$program: the still image had no shadows"
    grep 'a still image' "$out" >/dev/null && grep 'wall shadows' "$out" >/dev/null ||
        fail "$program: the still image does not say it had shadows"
done

echo "logo tests passed"
