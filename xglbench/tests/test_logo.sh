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

for bad in '-detail' '-detail 0' '-detail 4' '-detail 2x'; do
    if "$bench" $bad -list >"$out" 2>&1; then fail "accepted $bad"; fi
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
# would be taken from, has moved on. -animate is the default by name.
grep '^logo-at ' "$log" >"$test_dir/first"
sleep 2
XB_TEST_LOGO=0 run -animate || fail "-animate failed the run"
grep '^logo-at ' "$log" >"$test_dir/second"
cmp -s "$test_dir/first" "$test_dir/second" || fail "two runs' pictures did not move the same way"
# Without glass it is the ZX's own picture, and is set beside it.
XB_TEST_LOGO=0 run -noglass || fail "-noglass failed the run"
grep '^Logo moving, 4,072 lit triangles .* 43,900/s, 92.8 ms  *[0-9.>]*x*$' "$out" >/dev/null ||
    fail "the moving picture is not set beside the ZX's"

# -noanimate: still, drawn twice, the second time for its time, and left up
# for three seconds.
XB_TEST_LOGO=0 run -noanimate -csv "$test_dir/still.csv" || fail "the still picture failed the run"
grep '^Opening image: 3 seconds' "$out" >/dev/null || fail "the still picture was not announced"
grep '^\[[0-9]*x[0-9]*\] logo/still$' "$out" >/dev/null || fail "the still picture was not named as a case is"
grep '^logo/still  *[0-9.]* ' "$out" >/dev/null || fail "no logo/still result"
grep 'logo/animated' "$out" >/dev/null && fail "the still picture was reported as moving"
test "$(count logo-fresh)" = 1 && test "$(count 'logo ')" = 1 || fail "the still picture was not drawn twice"
test "$(places)" = 1 || fail "the still picture moved"
grep '^summary,320,240,"logo/still",ok,-1,' "$test_dir/still.csv" >/dev/null || fail "no CSV row for the still picture"
grep 'Logo still, 4,808 lit triangles' "$out" >/dev/null || fail "the summary sheet omits the still picture"
awk '/^Logo still, / { seen = 1; if (length($0) > 79) bad = 1 } END { exit bad || !seen }' "$out" ||
    fail "the still picture's summary row does not fit 80 columns"
grep '^Logo still, 4,808 lit triangles .* not measured$' "$out" >/dev/null ||
    fail "the still picture was set beside the ZX's moving one"
# Three seconds of it, nearly all waiting: 0.1 second at a time.
test "$(grep -c '^clock-sleep 0.100000000' "$log")" -ge 25 || fail "the still picture was not left up"
# The later of the two is the one that counts.
XB_TEST_LOGO=0 run -noanimate -animate || fail "-noanimate -animate failed"
grep '^logo/animated ' "$out" >/dev/null || fail "-animate did not undo -noanimate"
XB_TEST_LOGO=0 run -animate -noanimate || fail "-animate -noanimate failed"
grep '^logo/still ' "$out" >/dev/null || fail "-noanimate did not undo -animate"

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
XB_TEST_LOGO=0 run -animate 0 || fail "-animate 0 failed"
grep '^logo/still ' "$out" >/dev/null || fail "-animate 0 is not -noanimate"
XB_TEST_LOGO=0 run -noanimate -animate 1 || fail "-animate 1 failed"
grep '^logo/animated ' "$out" >/dev/null || fail "-animate 1 did not undo -noanimate"
XB_TEST_LOGO=0 run -trans 0 || fail "-trans 0 failed"
test "$(count 'clear ')" = 0 || fail "-trans 0 is not -notrans"
XB_TEST_LOGO=0 run -notrans -trans 1 || fail "-trans 1 failed"
test "$(count 'clear 45 ')" -ge 40 || fail "-trans 1 did not undo -notrans"
for program in "$bench -demo" "$demo"; do
    rm -f "$log"
    XB_TEST_LOGO=40 XB_TEST_LOG="$log" $program -nosound -trans 0 >"$out" 2>&1 || fail "$program -trans 0 failed"
    test "$(count 'clear ')" = 0 || fail "$program -trans 0 left the solids transparent"
    rm -f "$log"
    XB_TEST_LOGO=2 XB_TEST_LOG="$log" $program -animate 0 >"$out" 2>&1 || fail "$program -animate 0 failed"
    test "$(count logo-at)" -le 2 || fail "$program -animate 0 moved"
done

# A switch alone is on, as with "on" or 1; "off" is 0.
XB_TEST_LOGO=0 run -logo off || fail "-logo off failed the run"
test "$(count logo)" = 0 || fail "-logo off drew a picture"
XB_TEST_LOGO=0 run -trans off || fail "-trans off failed"
test "$(count 'clear ')" = 0 || fail "-trans off is not -notrans"
XB_TEST_LOGO=0 run -notrans -trans on || fail "-trans on failed"
test "$(count 'clear 45 ')" -ge 40 || fail "-trans on did not undo -notrans"
XB_TEST_LOGO=0 run -animate off || fail "-animate off failed"
grep '^logo/still ' "$out" >/dev/null || fail "-animate off is not -noanimate"
for same in '-shadows' '-shadows on' '-shadows 1' '-shadows off -shadows'; do
    XB_TEST_LOGO=0 run $same || fail "$same failed"
    test "$(count 'shade ')" -ge 40 || fail "$same drew no shadows"
done
for same in '-shadows off' '-shadows 0' '-shadows -shadows off' '-shadows -noshadows' '-noshadows -fps -nofps'; do
    XB_TEST_LOGO=0 run $same || fail "$same failed"
    test "$(count 'shade ')" = 0 || fail "$same drew shadows"
done
rm -f "$log"
XB_TEST_LOGO=40 XB_TEST_LOG="$log" "$demo" -nosound -shadows -noshadows -nofps >"$out" 2>&1 || fail "cgsixdemo -noshadows failed"
test "$(count 'shade ')" = 0 || fail "cgsixdemo -noshadows drew shadows"
rm -f "$log"
XB_TEST_LOGO=40 XB_TEST_LOG="$log" "$demo" -nosound -shadows on -fps 1 -trans off >"$out" 2>&1 || fail "cgsixdemo failed with switches set by word"
test "$(count 'shade ')" -ge 40 && test "$(count 'clear ')" = 0 || fail "cgsixdemo did not take on and off"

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

# -detail: coarser is fewer triangles.
XB_TEST_LOGO=0 run -detail 1 || fail "-detail 1 failed"
coarse=$(sed -n 's/^logo-fresh \([0-9]*\) .*/\1/p' "$log")
XB_TEST_LOGO=0 run -detail 3 || fail "-detail 3 failed"
fine=$(sed -n 's/^logo-fresh \([0-9]*\) .*/\1/p' "$log")
test "$coarse" -lt 4072 && test "$fine" -gt 4072 || fail "-detail did not change the triangles ($coarse, $fine)"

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
# IBM's PGC, "curtis" the Sun GX, and "sun" the logo again, each lighter than
# the logo. A word typed again changes nothing.
for program in "$bench -demo" "$demo"; do
    rm -f "$log"
    XB_TEST_LOGO=50 XB_TEST_KEYS=..priem...priem..curtis..curtis..sun.. XB_TEST_LOG="$log" \
        $program -nosound >"$out" 2>&1 || fail "$program failed with words typed"
    made=$(sed -n 's/^logo-fresh \([0-9]*\) .*/\1/p' "$log" | tr '\n' ' ')
    set -- $made
    test $# = 4 || fail "$program did not change its picture three times ($made)"
    test "$1" = 4072 && test "$4" = 4072 || fail "$program did not start and end with the logo ($made)"
    test "$2" -lt 4072 && test "$3" -lt 4072 && test "$2" != "$3" || fail "$program did not show two boards ($made)"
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
"$bench" -help >"$out" 2>&1
grep '75% opaque' "$out" >/dev/null || fail "help does not say how opaque"
for option in -nologo -animate -detail -demo -noanimate -fps -sound -nosound -trans -notrans -shadows -glass -flash -noflash \
              -autoreset -noautoreset; do
    grep -e "$option" "$out" >/dev/null || fail "help omits $option"
done

# Sound. A development host has no audio device: XB_TEST_SOUND names a file
# that is given what one would be. A moving demo has sound unless told not;
# a still one has nothing to sound; the benchmark's picture has it only when
# it is asked, and then says so, for the processor makes it.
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
done
for options in '' '-animate' '-nosound' '-noanimate' '-noanimate -sound' '-sound 0' '-sound -nosound' '-sound 1 -sound 0'; do
    rm -f "$sound"
    XB_TEST_SOUND="$sound" XB_TEST_LOGO=0 run $options || fail "the picture failed with $options"
    test "$(frames)" = none || fail "the benchmark's picture made sound with '$options'"
    grep 'making its sound' "$out" >/dev/null && fail "'$options' reported sound"
done
XB_TEST_SOUND="$sound" XB_TEST_LOGO=0 run -sound -csv "$test_dir/sound.csv" || fail "-sound failed"
for options in '-sound 1' '-nosound -sound' '-sound 0 -sound 1'; do
    rm -f "$sound"
    XB_TEST_SOUND="$sound" XB_TEST_LOGO=0 run $options || fail "the picture failed with $options"
    test "$(frames)" != none || fail "the benchmark's picture made no sound with '$options'"
done
rm -f "$sound"
XB_TEST_SOUND="$sound" XB_TEST_LOGO=0 run -sound -csv "$test_dir/sound.csv" || fail "-sound failed"
# Five seconds of it at 11025 a second, and what is kept ahead of the device.
test "$(frames)" != none && test "$(frames)" -ge 55000 && test "$(frames)" -le 62000 || fail "-sound made $(frames) frames of sound"
grep '^logo/animated  *[0-9.]* ' "$out" >/dev/null || fail "no logo/animated result with sound"
grep 'logo/animated.*the processor making its sound' "$test_dir/sound.csv" >/dev/null || fail "the result does not say its sound was made"
# Where no device will play it, the picture is as it is without.
rm -f "$sound" "$log"
XB_TEST_LOGO=40 XB_TEST_LOG="$log" "$demo" >"$out" 2>&1 || fail "the demo failed with no sound device"
test "$(count logo)" = 80 || fail "the demo did not draw with no sound device"

# Solids seen through: by default as glass, 55% opaque. The test double logs
# "clear 45" for each picture it is asked to draw so, and "clear 25" for one
# drawn once, 75% opaque. XB_TEST_DEVICE gives it another device's name:
# they are seen through on every device by default; the detail is by the device.
for device in Sun:FFB Sun:AFB; do
    XB_TEST_DEVICE=$device XB_TEST_LOGO=0 run -noanimate -csv "$test_dir/clear.csv" || fail "the picture failed on $device"
    test "$(count 'clear 45 ')" = 2 || fail "$device does not have transparent solids by default"
    grep '^logo-fresh 6258 ' "$log" >/dev/null || fail "$device is not at detail 3 by default"
    grep 'logo/still.*solids 55% opaque, glass' "$test_dir/clear.csv" >/dev/null || fail "the result on $device does not say the solids were transparent"
    XB_TEST_DEVICE=$device XB_TEST_LOGO=0 run -csv "$test_dir/clear.csv" || fail "the moving picture failed on $device"
    test "$(count 'clear 45 ')" -ge 40 || fail "$device does not have transparent solids in motion"
    grep 'logo/animated.*solids 55% opaque, glass' "$test_dir/clear.csv" >/dev/null || fail "the moving result on $device does not say the solids were transparent"
    XB_TEST_DEVICE=$device XB_TEST_LOGO=0 run -notrans -csv "$test_dir/clear.csv" || fail "-notrans failed on $device"
    test "$(count 'clear ')" = 0 || fail "-notrans left the solids transparent on $device"
    grep 'solids [0-9]*% opaque' "$test_dir/clear.csv" >/dev/null && fail "-notrans was reported as transparent on $device"
done
for device in Sun:LEO Sun:SX Test:double; do
    XB_TEST_DEVICE=$device XB_TEST_LOGO=0 run -csv "$test_dir/clear.csv" || fail "the picture failed on $device"
    test "$(count 'clear 45 ')" -ge 40 || fail "$device does not have transparent solids by default"
    grep 'logo/animated.*solids 55% opaque, glass' "$test_dir/clear.csv" >/dev/null || fail "the result on $device does not say the solids were transparent"
    XB_TEST_DEVICE=$device XB_TEST_LOGO=0 run -trans || fail "-trans failed on $device"
    test "$(count 'clear 45 ')" -ge 40 || fail "-trans did not make the solids transparent on $device"
    XB_TEST_DEVICE=$device XB_TEST_LOGO=0 run -notrans || fail "-notrans failed on $device"
    test "$(count 'clear ')" = 0 || fail "-notrans left the solids transparent on $device"
done
XB_TEST_DEVICE=Sun:SX XB_TEST_LOGO=0 run || fail "the picture failed on an SX"
grep '^logo-fresh 1850 ' "$log" >/dev/null || fail "an SX is not at detail 1 by default"
# The later of the two is the one that counts.
XB_TEST_LOGO=0 run -trans -notrans || fail "-trans -notrans failed"
test "$(count 'clear ')" = 0 || fail "-notrans did not undo -trans"
XB_TEST_LOGO=0 run -noanimate -notrans -trans || fail "-notrans -trans failed"
test "$(count 'clear 45 ')" = 2 || fail "-trans did not undo -notrans"
# A device that cannot blend draws them solid, and -trans is told so once.
XB_TEST_NO_BLEND=1 XB_TEST_LOGO=0 run -trans || fail "-trans failed where nothing blends"
test "$(count 'clear ')" = 0 || fail "solids were blended where nothing blends"
test "$(grep -c 'XGL reports no transparency' "$out")" = 1 || fail "-trans was not told that nothing blends"
XB_TEST_NO_BLEND=1 XB_TEST_LOGO=0 run || fail "the picture failed where nothing blends"
test "$(count 'clear ')" = 0 || fail "solids were blended by default where nothing blends"
grep 'XGL reports no transparency' "$out" >/dev/null && fail "a default that cannot be had was complained of"
# The demo takes them too, and says so on leaving.
for program in "$bench -demo" "$demo"; do
    rm -f "$log"
    XB_TEST_LOGO=40 XB_TEST_LOG="$log" $program -trans >"$out" 2>&1 || fail "$program -trans failed"
    test "$(count 'clear 45 ')" = 40 || fail "$program -trans did not make the solids transparent"
    grep 'solids 55% opaque, glass' "$out" >/dev/null || fail "$program -trans did not say so"
    rm -f "$log"
    XB_TEST_DEVICE=Sun:AFB XB_TEST_LOGO=40 XB_TEST_LOG="$log" $program -notrans >"$out" 2>&1 || fail "$program -notrans failed"
    test "$(count 'clear ')" = 0 || fail "$program -notrans left the solids transparent"
    grep 'solids [0-9]*% opaque' "$out" >/dev/null && fail "$program -notrans said the solids were transparent"
done

# Shadows on the walls only when asked for: then every picture has them,
# still or moving, and the result says so.
XB_TEST_LOGO=0 run -csv "$test_dir/shade.csv" || fail "the picture failed"
test "$(count 'shade ')" = 0 || fail "shadows were drawn without -shadows"
grep 'logo/animated.*shadows' "$test_dir/shade.csv" >/dev/null && fail "a result without shadows says it had them"
XB_TEST_LOGO=0 run -shadows -csv "$test_dir/shade.csv" || fail "-shadows failed"
test "$(count 'glass 1 ')" = "$(count 'logo-at ')" || fail "the solids were not drawn as glass with -shadows"
test "$(count 'shade ')" -ge 40 || fail "-shadows drew no shadows in motion"
test "$(count 'shade ')" = "$(count 'logo-at ')" || fail "some pictures had no shadows with -shadows"
grep 'logo/animated.*highlights, solids 55% opaque, glass, shadows; in motion' "$test_dir/shade.csv" >/dev/null || fail "the moving result does not say it had shadows"
# Glass by default and with -glass: every picture then, seen through 55%
# opaque where it is otherwise 75%, and the result says so; with nothing
# seen through there is no glass to show.
for same in '' '-glass' '-glass on' '-glass 1' '-noglass -glass'; do
    XB_TEST_LOGO=0 run $same -csv "$test_dir/glass.csv" || fail "${same:-the default} failed"
    test "$(count 'glass 1 ')" -ge 40 && test "$(count 'glass 1 ')" = "$(count 'logo-at ')" || fail "${same:-the default} did not draw every picture as glass"
    test "$(count 'clear 45 ')" = "$(count 'logo-at ')" && test "$(count 'clear 25 ')" = 0 || fail "${same:-the default}: the solids are not 55% opaque"
    grep 'logo/animated.*highlights, solids 55% opaque, glass; in motion' "$test_dir/glass.csv" >/dev/null || fail "${same:-the default}: the result does not say glass"
done
for same in '-glass off' '-glass 0' '-noglass' '-glass -noglass'; do
    XB_TEST_LOGO=0 run $same -csv "$test_dir/glass.csv" || fail "$same failed"
    test "$(count 'glass ')" = 0 || fail "$same drew glass"
    test "$(count 'clear 25 ')" = "$(count 'logo-at ')" || fail "$same: the solids are not 75% opaque"
    grep 'logo/animated.*glass' "$test_dir/glass.csv" >/dev/null && fail "$same: the result says glass"
    grep 'logo/animated.*solids 75% opaque' "$test_dir/glass.csv" >/dev/null || fail "$same: the result does not say 75% opaque"
done
XB_TEST_LOGO=0 run -glass -notrans -csv "$test_dir/glass.csv" || fail "-glass -notrans failed"
test "$(count 'glass 1 ')" = 0 || fail "-glass -notrans saw through the solids"
grep 'logo/animated.*glass' "$test_dir/glass.csv" >/dev/null && fail "-glass -notrans: the result says glass"
rm -f "$log"
XB_TEST_LOGO=40 XB_TEST_LOG="$log" "$demo" -nosound -glass >"$out" 2>&1 || fail "cgsixdemo -glass failed"
test "$(count 'glass 1 ')" -ge 40 || fail "cgsixdemo -glass drew no glass"
grep 'solids 55% opaque, glass' "$out" >/dev/null || fail "cgsixdemo -glass does not say glass"
rm -f "$log"
XB_TEST_LOGO=40 XB_TEST_LOG="$log" "$demo" -nosound >"$out" 2>&1 || fail "cgsixdemo failed"
test "$(count 'glass 1 ')" -ge 40 || fail "cgsixdemo drew no glass by default"
rm -f "$log"
XB_TEST_LOGO=40 XB_TEST_LOG="$log" "$demo" -nosound -glass -noglass >"$out" 2>&1 || fail "cgsixdemo -noglass failed"
test "$(count 'glass ')" = 0 || fail "cgsixdemo -noglass drew glass"
grep 'solids 75% opaque' "$out" >/dev/null || fail "cgsixdemo -noglass does not say 75% opaque"
# Flashes: by default when two solids meet, with -flash 2 when one bumps into
# anything, and never with -flash 0 or -noflash; the later of them counts.
XB_TEST_LOGO=0 run || fail "the opening image failed"
few=$(count 'flash ')
test "$few" -ge 1 || fail "no solid flashed in the opening image"
XB_TEST_LOGO=0 run -flash 1 || fail "-flash 1 failed"
test "$(count 'flash ')" = "$few" || fail "-flash 1 is not the default"
XB_TEST_LOGO=0 run -flash 2 || fail "-flash 2 failed"
test "$(count 'flash ')" -gt "$few" || fail "-flash 2 flashed no more than two solids meeting do"
XB_TEST_LOGO=0 run -flash 0 || fail "-flash 0 failed"
test "$(count 'flash ')" = 0 || fail "-flash 0 left the solids flashing"
XB_TEST_LOGO=0 run -noflash || fail "-noflash failed"
test "$(count 'flash ')" = 0 || fail "-noflash left the solids flashing"
for same in '-flash' '-flash on' '-noflash -flash'; do
    XB_TEST_LOGO=0 run $same || fail "$same failed"
    test "$(count 'flash ')" = "$few" || fail "$same is not -flash 1"
done
XB_TEST_LOGO=0 run -flash 2 -flash off || fail "-flash off failed"
test "$(count 'flash ')" = 0 || fail "-flash off left the solids flashing"
XB_TEST_LOGO=0 run -flash 2 -noflash || fail "-flash 2 -noflash failed"
test "$(count 'flash ')" = 0 || fail "-noflash did not undo -flash 2"
XB_TEST_LOGO=0 run -noflash -flash 2 || fail "-noflash -flash 2 failed"
test "$(count 'flash ')" -gt "$few" || fail "-flash 2 did not undo -noflash"
for program in "$bench" "$demo"; do
    for bad in "-flash 3" "-flash x" "-shadows 2" "-trans maybe" "-glass 2"; do
        XB_TEST_LOGO=40 $program $bad >"$out" 2>&1 && fail "$program took $bad"
    done
    rm -f "$log"
    XB_TEST_LOGO=200 XB_TEST_LOG="$log" $program -demo -nosound -flash 0 >"$out" 2>&1 || fail "$program -demo -flash 0 failed"
    test "$(count 'flash ')" = 0 || fail "$program -demo -flash 0 left the solids flashing"
    rm -f "$log"
    XB_TEST_LOGO=200 XB_TEST_LOG="$log" $program -demo -nosound -noflash >"$out" 2>&1 || fail "$program -demo -noflash failed"
    test "$(count 'flash ')" = 0 || fail "$program -demo -noflash left the solids flashing"
done
XB_TEST_LOGO=0 run -shadows -csv "$test_dir/shade.csv" || fail "-shadows failed"
# The shadows move with what throws them.
test "$(grep '^shade ' "$log" | sort -u | wc -l | tr -d ' ')" -gt 1 || fail "the shadows did not change as things moved"
XB_TEST_LOGO=0 run -noanimate -shadows -csv "$test_dir/shade.csv" || fail "-noanimate -shadows failed"
test "$(count 'shade ')" = 2 || fail "the still picture had no shadows with -shadows"
grep 'logo/still.*highlights, solids 55% opaque, glass, shadows' "$test_dir/shade.csv" >/dev/null || fail "the still result does not say it had shadows"
XB_TEST_DEVICE=Sun:FFB XB_TEST_LOGO=0 run -shadows -csv "$test_dir/shade.csv" || fail "-shadows failed with transparent solids"
grep 'logo/animated.*solids 55% opaque, glass, shadows; in motion' "$test_dir/shade.csv" >/dev/null || fail "the result does not name both transparency and shadows"
for program in "$bench -demo" "$demo"; do
    rm -f "$log"
    XB_TEST_LOGO=40 XB_TEST_LOG="$log" $program -shadows >"$out" 2>&1 || fail "$program -shadows failed"
    test "$(count 'shade ')" = 40 || fail "$program -shadows drew no shadows"
    grep 'wall shadows' "$out" >/dev/null || fail "$program -shadows did not say so"
    rm -f "$log"
    XB_TEST_LOGO=40 XB_TEST_LOG="$log" $program >"$out" 2>&1 || fail "$program failed"
    test "$(count 'shade ')" = 0 || fail "$program drew shadows unasked"
    grep 'wall shadows' "$out" >/dev/null && fail "$program said it drew shadows unasked"
done

echo "logo tests passed"
