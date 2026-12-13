#!/bin/sh
# Virtual-time profile scheduling tests. Never sleeps for real profile minutes
# and never measures XGL performance. GPL-2.0-or-later; see COPYING.
set -eu

bench=${1:-./build/xglbench-profile-test}
test_dir=build/profile-test-$$
mkdir -p "$test_dir"
trap 'rm -rf "$test_dir"' 0
trap 'exit 1' 1 2 3 15

fail()
{
    echo "Profile test failed: $*" >&2
    if test -f "$test_dir/output"; then cat "$test_dir/output" >&2; fi
    exit 1
}

expect_fail()
{
    if "$bench" "$@" >"$test_dir/output" 2>&1; then
        fail "unexpected success: $*"
    fi
}

expect_fail -quick -medium -list
expect_fail -long -extralong -list
expect_fail -rest
expect_fail -rest -1
expect_fail -rest nan
expect_fail -rest inf
expect_fail -rest 1garbage

# A minimum rest under one second is refused and -norest named instead, so
# that running the board nearly nonstop always passes the question.
for short in .5 .999 0.5; do
    expect_fail -rest "$short" -list
    grep -- '-rest takes 1 second or more' "$test_dir/output" >/dev/null &&
        grep -- '-norest' "$test_dir/output" >/dev/null ||
        fail "-rest $short was refused without naming -norest"
    if "$bench" -rest "$short" -quick >"$test_dir/output" 2>&1; then
        fail "-rest $short ran"
    fi
    if grep 'Profile:' "$test_dir/output" >/dev/null; then fail "-rest $short started a report"; fi
done
for enough in 1 1.0 1.5 3600; do
    "$bench" -rest "$enough" -list >"$test_dir/output" 2>&1 || fail "-rest $enough was refused"
done

# Listing is read-only and selection is deterministic. Medium adds work to
# quick; long runs medium coverage at two sizes; extralong retains all cases.
XB_TEST_LOG="$test_dir/list.log" "$bench" -list >"$test_dir/default.list"
test ! -e "$test_dir/list.log" || fail "default listing opened the display"
for profile in quick medium long extralong; do
    "$bench" "-$profile" -list >"$test_dir/$profile.list"
    case "$profile" in quick) count=16 ;; medium|long) count=34 ;; *) count=240 ;; esac
    test "$(wc -l <"$test_dir/$profile.list" | tr -d ' ')" = "$count" ||
        fail "$profile selected the wrong number of cases"
    sort "$test_dir/$profile.list" >"$test_dir/$profile.sorted"
    uniq -d "$test_dir/$profile.sorted" >"$test_dir/$profile.duplicates"
    test ! -s "$test_dir/$profile.duplicates" || fail "$profile contains duplicate cases"
done
cmp "$test_dir/default.list" "$test_dir/quick.list" >/dev/null || fail "default is not quick"
cmp "$test_dir/medium.list" "$test_dir/long.list" >/dev/null || fail "long changed medium coverage"
comm -23 "$test_dir/quick.sorted" "$test_dir/medium.sorted" >"$test_dir/missing"
test ! -s "$test_dir/missing" || fail "medium dropped a quick comparison"
comm -23 "$test_dir/long.sorted" "$test_dir/extralong.sorted" >"$test_dir/missing"
test ! -s "$test_dir/missing" || fail "extralong dropped a long comparison"
"$bench" -quick -quick -list >"$test_dir/repeated.list"
cmp "$test_dir/repeated.list" "$test_dir/quick.list" >/dev/null || fail "repeated same profile changed selection"

# The short profiles put the questions still open about a board: triangle and
# call costs, lights up to eight, translucent water, clears, switches, one
# whole frame and two triangle sizes. The comparisons that chose the
# rendering path are settled and stay out of them.
for profile in quick medium long; do
    if grep -E '^texture-map/|^transparency-stress/|^lighting/|^texture/|^scene/|^pipeline/|^ui/' \
        "$test_dir/$profile.list" >/dev/null; then
        fail "$profile selected a settled comparison, native texturing or transparency stress"
    fi
    if grep -x 'probe/swap/thread' "$test_dir/$profile.list" >/dev/null; then
        fail "$profile selected the probe that needs a threaded build"
    fi
    for mesh in polygons polygons-8 strips-8; do
        grep -x "probe/mesh/$mesh" "$test_dir/$profile.list" >/dev/null ||
            fail "$profile lost mesh probe $mesh"
    done
    for light in unlit-color-points lit-lights-off-1 lit-point-1 lit-point-4 lit-point-8; do
        grep -x "probe/lighting/$light" "$test_dir/$profile.list" >/dev/null ||
            fail "$profile lost lighting probe $light"
    done
    for water in probe/water/blended-mesh transparency/opaque/far-to-near \
                 transparency/blended-zfreeze/far-to-near; do
        grep -x "$water" "$test_dir/$profile.list" >/dev/null || fail "$profile lost $water"
    done
    for other in overhead/color-depth-clear overhead/swap frame/cached/depth-1 \
                 fill/small/z-on fill/large/z-on; do
        grep -x "$other" "$test_dir/$profile.list" >/dev/null || fail "$profile lost $other"
    done
done
if grep -E '^probe/lighting/lit-point-16$|^probe/swap/interval$' "$test_dir/quick.list" >/dev/null; then
    fail "quick took on a medium case"
fi
for profile in medium long; do
    for added in probe/mesh/strips-32 probe/mesh/triangle-list probe/mesh/triangle-list-8 \
                 probe/mesh/strips-2 probe/mesh/strips-4 \
                 probe/lighting/unlit-normal-points probe/lighting/lit-directional-1 \
                 probe/lighting/lit-point-16 \
                 probe/state/lit-unlit-grouped probe/state/lit-unlit-alternating \
                 probe/swap/interval probe/swap/busy-6ms \
                 probe/persist/depth-only-clear probe/persist/viewport-clear \
                 overhead/depth-clear area/16px area/100px area/1024px; do
        grep -x "$added" "$test_dir/$profile.list" >/dev/null || fail "$profile omitted $added"
    done
done
# Order is priority: a run that meets its limit loses the last cases first.
awk '
    /^probe\/mesh\// { if (lights && NR <= 16) bad++; mesh=NR }
    /^probe\/lighting\// { if (!mesh) bad++; lights=NR }
    /^probe\/water\// { if (!lights) bad++; water=NR }
    /^fill\// { if (!water) bad++; fill=NR }
    /^probe\/state\// { if (!fill) bad++; state=NR }
    /^probe\/swap\// { if (!state) bad++; swap=NR }
    /^area\// { if (!swap) bad++; area++ }
    END { if (!mesh || !lights || !water || !fill || !state || !swap || area != 3 || NR != 34 || bad) exit 1 }
' "$test_dir/long.list" || fail "long profile priority order changed"
cmp -s "$test_dir/quick.list" - <<LIST || fail "medium does not begin with quick"
$(sed -n 1,16p "$test_dir/medium.list")
LIST

"$bench" -quick -test texture-map/point/draw/depth-0 -list >"$test_dir/native.list"
grep -x 'texture-map/point/draw/depth-0' "$test_dir/native.list" >/dev/null ||
    fail "optional native texture case became inaccessible"

# A filter addresses the full registry, not just the selected profile subset.
"$bench" -quick -test lighting/matched/xgl-flat/point-4/depth-1 -list \
    >"$test_dir/filtered.list"
grep -x 'lighting/matched/xgl-flat/point-4/depth-1' "$test_dir/filtered.list" >/dev/null ||
    fail "explicit filter could not reach a case outside quick"
test "$(wc -l <"$test_dir/filtered.list" | tr -d ' ')" = 1 || fail "filter selected extra cases"
expect_fail -test -medium -quick -list
grep 'No test names match' "$test_dir/output" >/dev/null ||
    fail "a profile-looking filter value was parsed as a profile flag"

# Fine virtual-clock increments and short explicit samples finish the selected
# workloads quickly, with the shortest minimum rest -rest accepts.
for profile in quick medium long extralong; do
    XB_TEST_CLOCK_STEP=.001 XB_TEST_LOG="$test_dir/$profile.log" \
        "$bench" "-$profile" -triangles 8 -seconds .001 -warmup 0 -repeats 1 -rest 1 \
        >"$test_dir/output" 2>&1 || fail "$profile failed to complete short samples"
    grep "Profile: $profile" "$test_dir/output" >/dev/null || fail "missing $profile label"
    grep 'Nominal active + minimum rest:' "$test_dir/output" >/dev/null || fail "missing nominal estimate"
    grep '^open 320 240$' "$test_dir/$profile.log" >/dev/null || fail "$profile first resolution"
    case "$profile" in
        quick|medium)
            if grep '^resize ' "$test_dir/$profile.log" >/dev/null; then fail "$profile ran a second resolution"; fi
            ;;
        *) grep '^resize 640 480$' "$test_dir/$profile.log" >/dev/null || fail "$profile omitted its second resolution" ;;
    esac
    awk '/^clock-sleep / { if ($2 <= 0 || $2 > .100001) bad++; sleeps++ }
         END { if (!sleeps || bad) exit 1 }' "$test_dir/$profile.log" ||
        fail "$profile disabled mandatory rest or used uninterruptible sleep chunks"
    case "$profile" in quick) completed=16 ;; medium) completed=34 ;; long) completed=68 ;; *) completed=480 ;; esac
    grep "Completed $completed cases; 0 skipped/failed" "$test_dir/output" >/dev/null ||
        fail "$profile omitted short samples from its selection"
done

# Check the actual preset sample/repeat/warm-up defaults separately from the
# shortened selection tests above; nominal profile lengths are not promises.
for profile in quick medium long extralong; do
    case "$profile" in
        quick) settings='0.200 seconds/trial; 1 repeats; 0.020 seconds warm-up' ;;
        medium) settings='0.250 seconds/trial; 2 repeats; 0.030 seconds warm-up' ;;
        long) settings='0.400 seconds/trial; 2 repeats; 0.050 seconds warm-up' ;;
        extralong) settings='0.500 seconds/trial; 3 repeats; 0.100 seconds warm-up' ;;
    esac
    "$bench" "-$profile" -test submit/multi_polygon/batch-128 -triangles 8 \
        >"$test_dir/output" 2>&1 || fail "$profile defaults run"
    grep "$settings" "$test_dir/output" >/dev/null || fail "$profile sample defaults changed"
done

# Explicit timing, resolution and rest overrides work on either side of the
# profile flag. Profiles change defaults, never override an explicit value.
for order in before after; do
    case "$order" in
        before) set -- -sim-fps 60 -seconds .001 -warmup 0 -repeats 2 -rest 1 -winsize 192 128 -long ;;
        after) set -- -long -sim-fps 60 -seconds .001 -warmup 0 -repeats 2 -rest 1 -winsize 192 128 ;;
    esac
    XB_TEST_LOG="$test_dir/override-$order.log" \
        "$bench" "$@" -triangles 8 -test submit/multi_polygon/batch-128 \
        -csv "$test_dir/override-$order.csv" >"$test_dir/output" 2>&1 || fail "$order overrides failed"
    grep '0.001 seconds/trial; 2 repeats; 0.000 seconds warm-up' "$test_dir/output" >/dev/null ||
        fail "$order timing options were overridden by the profile"
    grep '^open 192 128$' "$test_dir/override-$order.log" >/dev/null || fail "$order size override"
    grep '^simulation-fps 60 0$' "$test_dir/override-$order.log" >/dev/null || fail "$order simulation override"
    if grep '^resize ' "$test_dir/override-$order.log" >/dev/null; then
        fail "$order size override was ignored"
    fi
done

# Rest occurs between completed cases, never in a trial or after the last
# case. The same virtual draw workload must produce the same measured times.
for rest in 1 2.5; do
    XB_TEST_LOG="$test_dir/rest-$rest.log" "$bench" -quick -test texture/ \
        -triangles 8 -seconds .001 -warmup 0 -repeats 1 -rest "$rest" \
        -csv "$test_dir/rest-$rest.csv" >"$test_dir/output" 2>&1 || fail "rest $rest run"
done
# Every rest, the one after setup included, lasts at least the minimum asked.
for rest in 1 2.5; do
    awk -v least="$rest" '
        /^lighting-configure / { cases++ }
        /^clock-sleep / {
            if (!((cases+0) in began)) began[cases+0] = $3 - $2
            ended[cases+0] = $3
        }
        # The pretend clock also moves a little on every reading, so allow for it.
        END { for (i=0; i<10; ++i) if (ended[i] - began[i] < least - .05) exit 1 }
    ' "$test_dir/rest-$rest.log" || fail "a rest was shorter than the -rest $rest asked for"
done
awk '
    /^lighting-configure / { cases++ }
    /^clock-sleep / {
        if (cases == 10 || $2 <= 0 || $2 > .100001) bad++
        rested[cases]=1; sleeps++
    }
    END {
        for (i=1; i<10; ++i) if (!rested[i]) bad++
        if (cases != 10 || !sleeps || bad) exit 1
    }
' "$test_dir/rest-2.5.log" || fail "rest placement or event polling interval is incorrect"
awk -F, '
    FNR == 1 {
        file++
        for (i=1; i<=NF; ++i) { gsub(/"/, "", $i); col[$i]=i }
        record=col["record"]; name=col["test"]; status=col["status"]; total=col["total_ms"]
        next
    }
    $record == "summary" {
        if ($status != "ok" || $total <= 0) bad++
        if (file == 1) baseline[$name]=$total
        else {
            if (!($name in baseline) || $total < baseline[$name]*.999 ||
                $total > baseline[$name]*1.001) bad++
            compared++
        }
    }
    END { if (!record || !name || !status || !total || compared != 10 || bad) exit 1 }
' "$test_dir/rest-1.csv" "$test_dir/rest-2.5.csv" || fail "rest time leaked into reported throughput"

# Native UI formatting/layout/draw work belongs inside measured render and
# total time. Advancing only its mock draw clock must not affect scene-only
# controls, preparation, or presentation time.
for workload in ui frame scene; do
    case "$workload" in
        ui) selected=ui/ ;;
        frame) selected=frame/lighting/cpu-flat/quake-point-1/depth-1 ;;
        scene) selected=scene/lighting/cpu-flat/quake-point-1/depth-1 ;;
    esac
    for delay in 0 .05; do
        XB_TEST_CLOCK_STEP=.001 XB_TEST_UI_ADVANCE="$delay" \
            "$bench" -quick -winsize 320 240 -test "$selected" -triangles 8 \
            -seconds .001 -warmup 0 -repeats 1 -rest 1 \
            -csv "$test_dir/ui-time-$workload-$delay.csv" >"$test_dir/output" 2>&1 ||
            fail "$workload native UI timing sample failed"
    done
    awk -F, -v workload="$workload" '
        FNR == 1 {
            file++
            for (i=1; i<=NF; ++i) col[$i]=i
            record=col["record"]; name=col["test"]; status=col["status"]
            total=col["total_ms"]; render=col["render_ms"]; prep=col["prepare_ms"]; present=col["present_ms"]
            next
        }
        $record == "summary" {
            if ($status != "ok") bad++
            if (file == 1) {
                totals[$name]=$total; renders[$name]=$render; preps[$name]=$prep; presents[$name]=$present
            } else {
                expected=workload == "scene" ? 0 : 50
                delta=$total-totals[$name]
                if (delta < expected-.000001 || delta > expected+.000001) bad++
                delta=$render-renders[$name]
                if (delta < expected-.000001 || delta > expected+.000001 ||
                    $prep != preps[$name] || $present != presents[$name]) bad++
                compared++
            }
        }
        END {
            expected=workload == "ui" ? 3 : 1
            if (!record || !name || !status || !total || !render || !prep || !present || compared != expected || bad) exit 1
        }
    ' "$test_dir/ui-time-$workload-0.csv" "$test_dir/ui-time-$workload-.05.csv" ||
        fail "$workload native UI cost escaped rendering time or affected another phase"
done

# Opening consumes the fixed profile budget even with explicit sample/rest
# overrides. Once opening exhausts it, no workload should be configured.
if XB_TEST_OPEN_ADVANCE=70 XB_TEST_LOG="$test_dir/open-expiry.log" \
    "$bench" -quick -seconds .001 -warmup 0 -repeats 1 -rest 1 -triangles 8 \
    -csv "$test_dir/open-expiry.csv" >"$test_dir/output" 2>&1; then
    fail "explicit timing overrides removed the protective deadline"
fi
grep 'Profile time budget reached' "$test_dir/output" >/dev/null || fail "opening delay escaped the budget"
grep '16 selected cases not run' "$test_dir/output" >/dev/null || fail "opening expiry lost remaining cases"
if grep '^lighting-configure ' "$test_dir/open-expiry.log" >/dev/null; then
    fail "expired profile continued configuring workloads"
fi

# CSV coverage includes every selected case even if setup exhausts the budget.
# Blank timings distinguish never-attempted work from a measured zero.
awk -F, '
    NR == 1 {
        columns=NF
        for (i=1; i<=NF; ++i) col[$i]=i
        record=col["record"]; status=col["status"]; kind=col["failure_kind"]
        total=col["total_ms"]; render=col["render_ms"]; rate=col["triangles_per_second"]
        enqueue=col["enqueue_ms"]; drain=col["drain_ms"]
        complete=col["completed_facets_sec"]; updated=col["updated_color_light_items"]; cached=col["cached_color_light_items"]
        uprep=col["updated_prepare_ms"]; cprep=col["cached_prepare_ms"]
        current=col["native_current_bytes"]; peak=col["native_peak_bytes"]
        next
    }
    {
        if (NF != columns || $record != "summary" || $status != "not-run" ||
            $kind != "not-run" || $total != "" || $render != "" || $rate != "" ||
            $enqueue != "" || $drain != "" || $complete != "" || $updated != "" || $cached != "" ||
            $uprep != "" || $cprep != "" || $current != "" || $peak != "") bad++
        rows++
    }
    END { if (!record || !status || !kind || !total || !render || !rate || !enqueue || !drain || !complete || !updated || !cached || !uprep || !cprep || !current || !peak || rows != 16 || bad) exit 1 }
' "$test_dir/open-expiry.csv" || fail "unattempted cases missing or reported timing"

# The fourth/fifth draw is inside the first timed trial after preview and one
# warm-up item. A blocking call can overrun the deadline, but its incomplete
# trial must never be accepted, including an overrun in the final required draw.
for draw in 4 5; do
    if XB_TEST_CLOCK_STEP=.001 XB_TEST_DRAW_ADVANCE=70 XB_TEST_DRAW_ADVANCE_AT="$draw" \
        XB_TEST_LOG="$test_dir/expiry-$draw.log" "$bench" -quick \
        -test submit/multi_polygon/batch-128 -seconds .001 -warmup 0 -repeats 1 -rest 1 \
        -triangles 8 -csv "$test_dir/expiry-$draw.csv" >"$test_dir/output" 2>&1; then
        fail "expired partial/final trial reported success"
    fi
    grep "^draw-advance $draw 70$" "$test_dir/expiry-$draw.log" >/dev/null || fail "timed overrun was not injected"
    grep 'profile time budget reached' "$test_dir/output" >/dev/null || fail "timed deadline reason lost"
    awk -F, '
        NR == 1 {
            for (i=1; i<=NF; ++i) { gsub(/"/, "", $i); col[$i]=i }
            record=col["record"]; status=col["status"]; reason=col["reason"]; kind=col["failure_kind"]
            next
        }
        {
            if ($record != "summary" || $status != "skipped" || $kind != "time-limit" || $reason !~ /profile time budget reached/) bad++
            rows++
        }
        END { if (!record || !status || !reason || !kind || rows != 1 || bad) exit 1 }
    ' "$test_dir/expiry-$draw.csv" || fail "timed-out partial work produced a measurement"
done

# An in-flight scene draw may return after the deadline. The caller must then
# stop before issuing the frame HUD, swap or another draw, including cleanup.
if XB_TEST_CLOCK_STEP=.001 XB_TEST_DRAW_ADVANCE=70 XB_TEST_DRAW_ADVANCE_AT=4 \
    XB_TEST_LOG="$test_dir/frame-expiry.log" "$bench" -quick \
    -test frame/lighting/cpu-flat/point-1/depth-0 -seconds .001 -warmup 0 \
    -repeats 1 -rest 1 -triangles 8 >"$test_dir/output" 2>&1; then
    fail "expired scene draw reported a completed frame"
fi
awk '
    /^draw-advance / { expired=1; injected++; if ($2 != 4 || $3 != 70) bad++; next }
    expired && /^frame-(draw|hud|swap) / { bad++ }
    /^close / { closed++ }
    END { if (injected != 1 || closed != 1 || bad) exit 1 }
' "$test_dir/frame-expiry.log" || fail "deadline allowed more rendering before close"
grep 'profile time budget reached' "$test_dir/output" >/dev/null || fail "expired frame lost its deadline reason"

# One frame slower than a second abandons that case alone, at its first draw
# (the preview) or at any later one. The run continues with the next case.
for draw in 1 4; do
    XB_TEST_CLOCK_STEP=.001 XB_TEST_DRAW_ADVANCE=2 XB_TEST_DRAW_ADVANCE_AT="$draw" \
        XB_TEST_LOG="$test_dir/slow-$draw.log" "$bench" -quick \
        -test submit/multi_polygon/batch-128,submit/triangle_list/batch-128 \
        -seconds .001 -warmup 0 -repeats 1 -rest 1 -triangles 8 >"$test_dir/output" 2>&1 ||
        fail "one slow case made the whole run fail"
    grep "^draw-advance $draw 2$" "$test_dir/slow-$draw.log" >/dev/null || fail "slow frame was not injected"
    grep 'one frame took 2\.[0-9]* s (limit 1 s); case abandoned' "$test_dir/output" >/dev/null ||
        fail "slow frame $draw was not abandoned"
    grep 'Completed 1 cases; 1 skipped/failed. Run finished.' "$test_dir/output" >/dev/null ||
        fail "slow frame $draw stopped the remaining cases"
    grep '1 time-limit discards' "$test_dir/output" >/dev/null || fail "slow frame $draw was misclassified"
    if grep 'profile time budget reached' "$test_dir/output" >/dev/null; then
        fail "slow frame $draw was reported as a profile deadline"
    fi
done

# What the report makes of the mesh probe, checked against pretended costs:
# a microsecond a point, 4.4 a call and .8 more for a triangle sent as a
# polygon. A triangle in a strip of k then takes 1 + 6.4 / k microseconds
# (k + 2 points and one call among k triangles), 3.82 as polygons and 3.02
# in a list, 256 to a call: strips of 2 take 4.20 and lose to both, strips of
# 3 would take 3.13 and beat the polygons only, strips of 4 take 2.60.
# Arguments: the three costs, the cases, and optionally a draw to hold up
# and the seconds to hold it.
mesh_probe()
{
    XB_TEST_CLOCK_STEP=.000001 XB_TEST_MESH_COST="$1" \
        XB_TEST_DRAW_ADVANCE_AT="${3:-0}" XB_TEST_DRAW_ADVANCE="${4:-0}" \
        "$bench" -medium -winsize 320 240 -test "$2" >"$test_dir/output" 2>&1 ||
        fail "mesh probe failed at costs $1"
}
mesh_line()
{
    grep -F -x "  $1" "$test_dir/output" >/dev/null || fail "mesh probe report lacks: $1"
}
mesh_probe '1 4.4 .8' probe/mesh
mesh_line 'Mesh probe, render microseconds a triangle (medians of the trials): polygons 3.82, polygons-8 4.35, triangle-list 3.02, triangle-list-8 3.55, strips-2 4.20, strips-4 2.60, strips-8 1.80, strips-32 1.20.'
mesh_line 'A polygon call costs about 4.4 microseconds beyond its triangles (8 against 256 to a call).'
mesh_line 'A triangle-list call costs about 4.4 microseconds beyond its triangles (8 against 256 to a call).'
mesh_line 'A strip call costs about 6.4 microseconds beyond its triangles (strips of 2 against strips of 4), and about 6.4 among longer strips (8 against 32).'
mesh_line 'Strips are quicker than polygons, 256 to a call, from 3 triangles to a strip.'
mesh_line 'Strips are quicker than a triangle list, 256 to a call, from 4 triangles to a strip.'
grep 'Completed 8 cases; 0 skipped/failed' "$test_dir/output" >/dev/null || fail "mesh probe lost a case"
# Three strip lengths: the longest pair is not reported apart, and lengths
# between 4 and 32 follow that one pair. A filter is a prefix, so the
# polygons bring their 8-to-a-call case with them.
mesh_probe '1 4.4 .8' probe/mesh/polygons,probe/mesh/strips-2,probe/mesh/strips-4,probe/mesh/strips-32
mesh_line 'A polygon call costs about 4.4 microseconds beyond its triangles (8 against 256 to a call).'
mesh_line 'A strip call costs about 6.4 microseconds beyond its triangles (strips of 2 against strips of 4).'
mesh_line 'Strips are quicker than polygons, 256 to a call, from 3 triangles to a strip.'
if grep 'triangle list\|triangle-list' "$test_dir/output" >/dev/null; then
    fail "an unmeasured list was compared"
fi
# One frame held up in the second trial of the polygons, the first case: by
# that trial and by the median strips of 2 are already quicker, by the other
# trial only strips of 3.
mesh_probe '1 4.4 .8' probe/mesh 50 .06
mesh_line "Strips are quicker than polygons, 256 to a call, from 2 triangles to a strip (from 2 by that case's slowest trial, from 3 by its quickest)."
mesh_line 'Strips are quicker than a triangle list, 256 to a call, from 4 triangles to a strip.'
grep '^  Variable timing: probe/mesh/polygons ' "$test_dir/output" >/dev/null ||
    fail "the uneven polygon trials were not reported"
# Calls dear enough that no measured strip pays, and calls that cost nothing.
mesh_probe '1 400 0' probe/mesh
mesh_line 'No strip of up to 32 triangles is quicker than polygons, 256 to a call.'
mesh_line 'No strip of up to 32 triangles is quicker than a triangle list, 256 to a call.'
mesh_probe '1 0 0' probe/mesh
mesh_line 'A polygon call costs about 0.0 microseconds beyond its triangles (8 against 256 to a call).'
mesh_line 'A strip call costs about 2.0 microseconds beyond its triangles (strips of 2 against strips of 4), and about 2.0 among longer strips (8 against 32).'
mesh_line 'Strips are quicker than polygons, 256 to a call, from 2 triangles to a strip.'
# A strip of one triangle is not measured, and the report says so when the
# fit reaches down to it.
mesh_probe '1 0 5' probe/mesh
mesh_line 'Strips are quicker than polygons, 256 to a call, from 1 triangle to a strip.'
mesh_line 'A strip of 1 is not measured: its time is carried down from strips of 2 and 4.'
mesh_line 'Strips are quicker than a triangle list, 256 to a call, from 2 triangles to a strip.'
if XB_TEST_MESH_COST='1 2' "$bench" -medium -winsize 320 240 -test probe/mesh/polygons \
    >"$test_dir/output" 2>&1; then
    fail "an incomplete test-only mesh cost was accepted"
fi

# What the report makes of the lighting and water probes, against pretended
# costs: 4 microseconds a triangle unlit, 2 more illuminated, 1.5 more for
# each light on, and a blended mesh that takes half as long again as the
# 3.82 of the same polygons opaque.
XB_TEST_CLOCK_STEP=.000001 XB_TEST_MESH_COST='1 4.4 .8' XB_TEST_LIGHT_COST='4 2 1.5 1.5' \
    "$bench" -medium -winsize 320 240 \
    -test probe/lighting,probe/mesh/polygons,probe/water,transparency/,overhead/swap \
    >"$test_dir/output" 2>&1 || fail "lighting and water probes failed at pretended costs"
mesh_line 'Lights probe, render microseconds a triangle (medians of the trials): unlit 4.00, lit with no light on 6.00, 1 point light 7.50, 4 point lights 12.00, 8 point lights 18.00, 16 point lights 30.00.'
mesh_line 'Each further point light adds, in microseconds a triangle: about 1.50 from 1 to 4, about 1.50 from 4 to 8, about 1.50 from 8 to 16.'
mesh_line 'Water probe: the same 2048 small triangles take 1.50x as long blended as opaque'
grep -E '^    \(11\.7[0-9]+ against 7\.8[0-9]+ ms; probe/water/blended-mesh against probe/mesh/polygons\)\.$' \
    "$test_dir/output" >/dev/null || fail "water probe times are not those of its two cases"
grep -E '^  Four large layers, each over more than half the window, take [0-9.]+x as long$' \
    "$test_dir/output" >/dev/null || fail "blended layers were not compared with opaque ones"
grep -E '^  Buffer switches alone come one every [0-9.]+ ms, [0-9.]+ a second: no frame$' \
    "$test_dir/output" >/dev/null || fail "buffer switches were not reported"
# A case that did not run is left out and the step is taken across it: a
# filter is a prefix, so one light brings sixteen with it, but not eight.
# A report without the probes says nothing of them.
XB_TEST_CLOCK_STEP=.000001 XB_TEST_LIGHT_COST='4 2 1.5 1.5' "$bench" -medium -winsize 320 240 \
    -test probe/lighting/unlit-color,probe/lighting/lit-point-1,probe/lighting/lit-point-4 \
    >"$test_dir/output" 2>&1 || fail "three lighting probes failed"
mesh_line 'Lights probe, render microseconds a triangle (medians of the trials): unlit 4.00, 1 point light 7.50, 4 point lights 12.00, 16 point lights 30.00.'
mesh_line 'Each further point light adds, in microseconds a triangle: about 1.50 from 1 to 4, about 1.50 from 4 to 16.'
"$bench" -quick -winsize 320 240 -triangles 8 -seconds .001 -warmup 0 -repeats 1 -rest 1 \
    -test submit/multi_polygon/batch-128 >"$test_dir/output" 2>&1 || fail "plain case failed"
if grep 'Lights probe\|Water probe\|Four large layers\|Buffer switches alone' "$test_dir/output" >/dev/null; then
    fail "a probe that did not run was reported"
fi
if XB_TEST_LIGHT_COST='1 2 3' "$bench" -medium -winsize 320 240 -test probe/lighting/lit-point-1 \
    >"$test_dir/output" 2>&1; then
    fail "an incomplete test-only light cost was accepted"
fi

# The summary sheet, against the same pretended costs: the last thing in the
# report, and the only thing with -summary, where the CSV is still whole.
sheet_row()
{
    awk -v a="$1 " -v b=" $2" -v c=" $3" -v d="$4" '
        BEGIN { last = d == "" ? c : d }
        index($0, a) == 1 && index($0, b) && index($0, c) &&
        substr($0, length($0) - length(last) + 1) == last { found = 1 }
        END { exit !found }' "$test_dir/output" || fail "summary row missing or wrong: $1"
}
# The sheet is for an 80-column terminal: no line of it reaches the last
# column, and none ends in spaces.
sheet_fits()
{
    sed -n '/^Summary for /,$p' "$test_dir/output" |
        awk 'length($0) > 79 || / $/ { bad = 1 } END { exit bad }' ||
        fail "a summary line is wider than 79 characters or ends in spaces: $1"
}
XB_TEST_CLOCK_STEP=.000001 XB_TEST_MESH_COST='1 4.4 .8' XB_TEST_LIGHT_COST='4 2 1.5 1.5' \
    "$bench" -medium -winsize 320 240 -csv "$test_dir/full.csv" \
    >"$test_dir/output" 2>"$test_dir/progress" || fail "medium run for the summary failed"
grep '^\[320x240\] probe/mesh/polygons$' "$test_dir/progress" >/dev/null || fail "progress lines lost"
test "$(grep -c '^Summary for ' "$test_dir/output")" = 1 || fail "one size did not give one summary"
grep -x 'Summary for 320x240 on Test:double (synthetic tests, not Quake FPS)' "$test_dir/output" \
    >/dev/null || fail "summary heading lacks the size or the device"
awk '/^Elapsed run time/ { e = NR } /^Summary for / { s = NR } END { exit !(e && s > e) }' \
    "$test_dir/output" || fail "summary is not after the test data"
test "$(tail -1 "$test_dir/output")" = '34 of 34 planned cases completed.' || fail "summary does not end the report"
if grep 'times the pixels' "$test_dir/output" >/dev/null; then fail "320x240 was called unlike the ZX's window"; fi
grep -x 'Measure                           This board           Sun ZX             ZX=1x' \
    "$test_dir/output" >/dev/null || fail "summary column headings missing or moved"
# The ZX's column is the long run of 0.9.48 on the SPARCstation 10: every
# row of it has a figure. A call's cost there is under half a microsecond,
# and blending is a share of each board's own opaque time, so neither has
# anything in the last column.
grep -x 'Sun ZX: in a SPARCstation 10 with two 60 MHz SM61s, measured at 320x240.' \
    "$test_dir/output" >/dev/null || fail "the ZX's machine is not named"
if sed -n '/^Summary for /,$p' "$test_dir/output" | grep 'not measured' >/dev/null; then
    fail "a row of the medium sheet has no ZX figure"
fi
sheet_row 'Small smooth triangles, unlit' '250,000/s, 4.00 us' '231,000/s, 4.33 us' ' 1.1x'
sheet_row 'The same in strips of 32' '833,000/s, 1.20 us' '312,000/s, 3.21 us' ' 2.7x'
sheet_row 'One drawing call' '4.4 us' '0.4 us' ''
sheet_row 'Illumination, no light on' '+2.00 us a triangle' '+1.92 us' ' 0.96x'
sheet_row 'Each point light' '+1.50 us a triangle' '+1.85 us' ' 1.2x'
sheet_row 'Change between lit and unlit' 'too small to measure' '509 us' ''
sheet_row 'Blending, four large layers' '1.00x opaque time' '1.24x opaque time' ''
sheet_row 'Frame: 2,048 triangles and HUD' 'ms to draw' '13.2 ms to draw' 'x'
sheet_row 'Clear, color and depth' 'ms' '0.51 ms' 'x'
sheet_row 'Clear, depth only' 'ms' '2.82 ms' 'x'
sheet_row "Buffer switches (display's rate)" 'ms' '66.4/s, 15.06 ms' ''
grep "^Buffer switches (display's rate)  *[0-9.]*/s, [0-9.]* ms  *66.4/s, 15.06 ms\$" "$test_dir/output" \
    >/dev/null || fail "buffer switch row lacks its rate"
grep '^Filling, 1,086-pixel triangles  *[0-9,.]* Mpixel/s  *26.4 Mpixel/s  *[0-9.>]*x*$' "$test_dir/output" \
    >/dev/null || fail "filling row missing or wrong"
sheet_fits "medium at 320x240"
sed -n '/^Summary for /,$p' "$test_dir/output" >"$test_dir/sheet"
XB_TEST_CLOCK_STEP=.000001 XB_TEST_MESH_COST='1 4.4 .8' XB_TEST_LIGHT_COST='4 2 1.5 1.5' \
    "$bench" -medium -winsize 320 240 -summary -csv "$test_dir/only.csv" \
    >"$test_dir/output" 2>"$test_dir/progress" || fail "-summary run failed"
# The sheet is also written beside the progress lines when the report goes
# elsewhere, and once only when both go to the same place.
cmp -s "$test_dir/output" "$test_dir/progress" || fail "-summary printed progress, or no sheet beside it"
grep '^Summary for 320x240' "$test_dir/progress" >/dev/null || fail "no sheet on the console with -summary"
XB_TEST_CLOCK_STEP=.000001 "$bench" -quick -winsize 320 240 >"$test_dir/both" 2>&1 || fail "run to one file failed"
test "$(grep -c '^Summary for 320x240' "$test_dir/both")" = 1 || fail "the sheet is written twice to one file"
XB_TEST_CLOCK_STEP=.000001 "$bench" -quick -winsize 320 240 >"$test_dir/report" 2>"$test_dir/console" ||
    fail "run to two files failed"
sed -n '/^Summary for /,$p' "$test_dir/report" >"$test_dir/sheet1"
sed -n '/^Summary for /,$p' "$test_dir/console" >"$test_dir/sheet2"
test -s "$test_dir/sheet1" && cmp -s "$test_dir/sheet1" "$test_dir/sheet2" ||
    fail "the console's sheet is not the report's"
grep '^\[320x240\] ' "$test_dir/console" >/dev/null || fail "no progress lines on the console"
grep '^\[320x240\] \|^Rest: ' "$test_dir/report" >/dev/null && fail "progress lines in the report"
test "$(head -1 "$test_dir/output")" = "xglbench $("$bench" -help | sed -n '1s/^xglbench \([^ ]*\) .*/\1/p'); profile medium" \
    || fail "-summary does not begin with the version and profile"
if grep '^Profile:\|^Test \|^Findings\|^Coverage\|^Validation\|render_ms' "$test_dir/output" >/dev/null; then
    fail "-summary printed more than the summary"
fi
sed -n '/^Summary for /,$p' "$test_dir/output" | cmp -s - "$test_dir/sheet" || fail "-summary sheet differs from the report's"
test "$(sed -n '2,3p' "$test_dir/output" | head -1)" = '' || fail "-summary heading is not followed by the sheet"
cmp -s "$test_dir/full.csv" "$test_dir/only.csv" || fail "-summary changed the CSV"
test "$(wc -l <"$test_dir/only.csv")" -gt 34 || fail "-summary CSV is not complete"
# Another window is said to be unlike the ZX's, and its depth clear is set
# beside what the ZX would take for that many pixels.
XB_TEST_CLOCK_STEP=.000001 XB_TEST_LIGHT_COST='4 2 1.5 1.5' "$bench" -medium -winsize 640 480 -summary \
    -test probe/lighting,overhead/ >"$test_dir/output" 2>&1 || fail "-summary at 640x480 failed"
grep '^This window has 4.0 times the pixels' "$test_dir/output" >/dev/null || fail "larger window not noted"
sheet_row 'Clear, depth only' 'ms' '11.29 ms' 'x'
sheet_row 'Each point light' '+1.50 us a triangle' '+1.85 us' ' 1.2x'
sheet_fits "640x480"
if grep 'strips of\|One drawing call\|Filling' "$test_dir/output" >/dev/null; then
    fail "a summary row was made from cases that did not run"
fi
# One light alone is set against illumination with none; a run with none of
# the sheet's cases says so; both sizes give a sheet each.
XB_TEST_CLOCK_STEP=.000001 XB_TEST_LIGHT_COST='4 2 1.5 1.5' "$bench" -medium -winsize 320 240 -summary \
    -test probe/lighting/unlit-color,probe/lighting/lit-lights-off-1,probe/lighting/lit-point-1 \
    >"$test_dir/output" 2>&1 || fail "-summary with one light failed"
sheet_row 'Each point light' '+1.50 us a triangle' '+1.85 us' ' 1.2x'
# The ZX's frame had 2,048 triangles and its strips were of 32 and of 8: a
# frame of another count has nothing beside it, and strips of 8 have their own.
XB_TEST_CLOCK_STEP=.000001 XB_TEST_MESH_COST='1 4.4 .8' "$bench" -medium -winsize 320 240 -triangles 256 -summary \
    -test frame/cached/depth-1,probe/mesh/strips-8 >"$test_dir/output" 2>&1 || fail "-summary of a smaller frame failed"
sheet_row 'Frame: 1,024 triangles and HUD' 'ms to draw' 'not measured' ''
sheet_row 'The same in strips of 8' 'us' '314,000/s, 3.18 us' 'x'
sheet_fits "a smaller frame"
# A board that draws strips in no time at all has no rate, and the row fits.
XB_TEST_CLOCK_STEP=.000001 "$bench" -medium -winsize 320 240 -summary \
    -test probe/mesh/strips-32 >"$test_dir/output" 2>&1 || fail "-summary of instant strips failed"
sheet_row 'The same in strips of 32' 'too small to measure' '312,000/s, 3.21 us' ''
sheet_fits "instant strips"
# The widest window, the most triangles and a slow board still fit.
XB_TEST_CLOCK_STEP=.001 XB_TEST_LIGHT_COST='400 200 150 150' "$bench" -medium -winsize 4096 4096 \
    -triangles 16384 -summary -seconds .001 -warmup 0 -repeats 1 >"$test_dir/output" 2>&1 || true
grep '^Summary for 4096x4096 ' "$test_dir/output" >/dev/null || fail "no summary at the largest window"
grep '^Measure ' "$test_dir/output" >/dev/null || fail "the largest window gave no summary rows"
sheet_fits "4096x4096 with 16,384 triangles"
"$bench" -quick -winsize 320 240 -triangles 8 -seconds .001 -warmup 0 -repeats 1 -rest 1 -summary \
    -test submit/multi_polygon/batch-128 >"$test_dir/output" 2>&1 || fail "-summary of a plain case failed"
grep -x 'None of the cases this sheet draws on completed at this size.' "$test_dir/output" >/dev/null \
    || fail "an empty summary was not said to be empty"
test "$(tail -1 "$test_dir/output")" = '1 of 1 planned cases completed.' || fail "-summary lost the count of cases"
XB_TEST_CLOCK_STEP=.000001 "$bench" -long -summary -seconds .001 -warmup 0 -repeats 1 -rest 1 \
    -test overhead/color-depth-clear >"$test_dir/output" 2>&1 || fail "-summary at two sizes failed"
test "$(grep -c '^Summary for ' "$test_dir/output")" = 2 || fail "two sizes did not give two summaries"
grep -x 'Summary for 640x480 on Test:double (synthetic tests, not Quake FPS)' "$test_dir/output" \
    >/dev/null || fail "second size has no summary"

# -rest 0 is -norest: the same cases, the same question first, and no run
# on any answer but yes; and with another -rest it is refused as -norest is.
"$bench" -quick -list >"$test_dir/with.list" || fail "quick list"
for none in 0 0.0; do
    "$bench" -quick -rest "$none" -list >"$test_dir/norest.list" || fail "-rest $none list"
    cmp -s "$test_dir/with.list" "$test_dir/norest.list" || fail "-rest $none changed the cases"
    if echo n | "$bench" -quick -rest "$none" -winsize 320 240 -test overhead/swap \
        >"$test_dir/output" 2>"$test_dir/progress"; then
        fail "-rest $none ran after the answer n"
    fi
    grep '^-norest: the board will draw nonstop' "$test_dir/progress" >/dev/null &&
        grep '^Continue? \[y/N\] ' "$test_dir/progress" >/dev/null || fail "-rest $none did not warn and ask as -norest does"
done
expect_fail -rest 0 -rest 2 -list
expect_fail -rest 2 -rest 0 -list

# -norest does not rest at all, after setup or after a case, whatever the
# profile's rest and however long a case took; cases and trials are the
# profile's own. Without it the same run rests after each.
for profile in quick medium long; do
    "$bench" "-$profile" -list >"$test_dir/with.list" || fail "$profile list"
    "$bench" "-$profile" -norest -list >"$test_dir/norest.list" || fail "$profile -norest list"
    cmp -s "$test_dir/with.list" "$test_dir/norest.list" || fail "-norest changed the $profile cases"
done
# The edge probes are cases like any other once named: six, each timed.
XB_TEST_CLOCK_STEP=.000001 "$bench" -quick -winsize 640 480 -test probe/edges/ \
    >"$test_dir/output" 2>"$test_dir/progress" || fail "edge probe run failed"
grep '^Coverage: 6 planned; 6 passed' "$test_dir/output" >/dev/null || fail "edge probes did not all pass"
grep -x '\[640x480\] probe/edges/view-half-pixel' "$test_dir/progress" >/dev/null ||
    fail "an edge probe was not announced"
XB_TEST_CLOCK_STEP=.000001 XB_TEST_LIGHT_COST='60 30 12 12' "$bench" -medium -winsize 320 240 \
    -test probe/lighting/ >"$test_dir/output" 2>"$test_dir/progress" || fail "medium lighting run failed"
grep -x 'Settings: 512 base triangles; 0.250 seconds/trial; 2 repeats; 0.030 seconds warm-up; queue 2' \
    "$test_dir/output" >/dev/null || fail "medium settings are not the profile's"
test "$(grep -c '^Rest: ' "$test_dir/progress")" = 9 || fail "medium lighting run did not rest nine times"
grep '^Coverage: 9 planned; 9 passed' "$test_dir/output" >/dev/null || fail "medium lighting cases did not all pass"
grep -x 'Rest: 2.50 seconds' "$test_dir/progress" >/dev/null || fail "medium rest is not the profile's"
awk '/^Rest: / && $2 + 0 > 2.6 { long = 1 } END { exit !long }' "$test_dir/progress" \
    || fail "a long case was not followed by twice its time"
echo y | XB_TEST_CLOCK_STEP=.000001 XB_TEST_LIGHT_COST='60 30 12 12' XB_TEST_LOG="$test_dir/norest.log" \
    "$bench" -medium -norest -winsize 320 240 \
    -test probe/lighting/ >"$test_dir/output" 2>"$test_dir/progress" || fail "-norest run failed"
# It says first that the board will not be rested, and asks.
grep '^-norest: the board will draw nonstop for the whole run, about 5 seconds of$' "$test_dir/progress" \
    >/dev/null || fail "-norest did not warn, or not with the drawing time"
grep '^Continue? \[y/N\] ' "$test_dir/progress" >/dev/null || fail "-norest did not ask"
if grep 'Continue?' "$test_dir/output" >/dev/null; then fail "the question went into the report"; fi
grep -x 'Settings: 512 base triangles; 0.250 seconds/trial; 2 repeats; 0.030 seconds warm-up; queue 2' \
    "$test_dir/output" >/dev/null || fail "-norest changed the trials"
if grep '^Rest: ' "$test_dir/progress" >/dev/null; then fail "-norest rested"; fi
if grep '^clock-sleep ' "$test_dir/norest.log" >/dev/null; then fail "-norest slept between cases"; fi
test "$(grep -c '^\[320x240\] probe/lighting/' "$test_dir/progress")" = 9 || fail "-norest did not run the nine cases"
grep '^Coverage: 9 planned; 9 passed' "$test_dir/output" >/dev/null || fail "-norest cases did not all pass"
grep '^No rest after setup or between cases, with -norest' "$test_dir/output" >/dev/null \
    || fail "-norest is not stated in the report"
grep '^Nominal active + minimum rest: 4\.8 seconds' "$test_dir/output" >/dev/null \
    || fail "-norest estimate still counts rests"
grep '^Time limit: 180 seconds' "$test_dir/output" >/dev/null || fail "-norest changed the time limit"
if grep 'Custom trial/rest settings' "$test_dir/output" >/dev/null; then fail "-norest reported as custom timing"; fi
expect_fail -norest -rest 2 -list
expect_fail -rest 2 -norest -list
# Only y goes on: n, an empty line, anything else and no answer at all do
# not run, open nothing and write no CSV. Without -norest nothing is asked.
for answer in n '' x no; do
    if echo "$answer" | XB_TEST_LOG="$test_dir/refused.log" "$bench" -quick -norest \
        -csv "$test_dir/refused.csv" >"$test_dir/output" 2>"$test_dir/progress"; then
        fail "-norest ran after the answer '$answer'"
    fi
    grep -x 'Not run.' "$test_dir/progress" >/dev/null || fail "refusal '$answer' not reported"
    test ! -s "$test_dir/output" || fail "refused -norest printed a report"
    test ! -f "$test_dir/refused.csv" || fail "refused -norest wrote a CSV"
    test ! -f "$test_dir/refused.log" || fail "refused -norest opened the device"
done
if "$bench" -quick -norest </dev/null >"$test_dir/output" 2>"$test_dir/progress"; then
    fail "-norest ran with nobody to answer"
fi
grep -x 'Not run.' "$test_dir/progress" >/dev/null || fail "no answer was not taken as no"
for answer in y Y yes ' y'; do
    echo "$answer" | "$bench" -quick -norest -triangles 8 -seconds .001 -warmup 0 -repeats 1 \
        -test submit/multi_polygon/batch-128 >"$test_dir/output" 2>"$test_dir/progress" \
        || fail "-norest did not run after the answer '$answer'"
    grep '^Coverage: 1 planned; 1 passed' "$test_dir/output" >/dev/null || fail "answer '$answer' did not run the case"
done
echo y | "$bench" -quick -norest -summary -triangles 8 -seconds .001 -warmup 0 -repeats 1 \
    -test submit/multi_polygon/batch-128 >"$test_dir/output" 2>"$test_dir/progress" || fail "-norest -summary failed"
grep '^Continue? \[y/N\] ' "$test_dir/progress" >/dev/null || fail "-norest -summary did not ask"
test "$(sed -n 1p "$test_dir/output" | cut -c1-9)" = 'xglbench ' || fail "-norest -summary printed more than the sheet"
"$bench" -quick -triangles 8 -seconds .001 -warmup 0 -repeats 1 -rest 1 \
    -test submit/multi_polygon/batch-128 </dev/null >"$test_dir/output" 2>"$test_dir/progress" \
    || fail "a run with rests failed without an answer"
if grep 'Continue?\|-norest' "$test_dir/progress" >/dev/null; then fail "a run with rests asked the question"; fi

# Extralong has a larger finite deadline and keeps protective rest. Setup plus
# its rest interval can exceed shorter profiles while still fitting extralong.
XB_TEST_OPEN_ADVANCE=200 "$bench" -extralong -winsize 320 240 -triangles 8 \
    -test submit/multi_polygon/batch-128 -seconds .001 -warmup 0 -repeats 1 -rest 1 \
    >"$test_dir/output" 2>&1 || fail "extralong inherited a shorter profile deadline"
grep 'Completed 1 cases; 0 skipped/failed' "$test_dir/output" >/dev/null || fail "extralong was truncated"
grep 'Time limit: 2700 seconds' "$test_dir/output" >/dev/null || fail "extralong omitted its finite limit"

# Explicit tiny samples and zero optional rest cannot disable the 45-minute
# ceiling. Even the full profile stops before configuring work after expiry.
if XB_TEST_OPEN_ADVANCE=2701 XB_TEST_LOG="$test_dir/extra-expiry.log" \
    "$bench" -extralong -seconds .001 -warmup 0 -repeats 1 -rest 1 -triangles 8 \
    >"$test_dir/output" 2>&1; then
    fail "extralong expired opening was allowed to continue"
fi
grep 'Time limit: 2700 seconds' "$test_dir/output" >/dev/null || fail "extralong overrides changed the ceiling"
grep 'Profile time budget reached' "$test_dir/output" >/dev/null || fail "extralong remained unbounded"
grep '480 selected cases not run' "$test_dir/output" >/dev/null || fail "extralong expiry lost unrun cases"
if grep '^lighting-configure ' "$test_dir/extra-expiry.log" >/dev/null; then
    fail "expired extralong profile configured a workload"
fi

# The first rest, after setup, simulates Escape. Cancellation is polled before
# any workload starts, rather than waiting through the full rest interval.
if XB_TEST_CANCEL_ON_REST=1 XB_TEST_LOG="$test_dir/cancel.log" \
    "$bench" -quick -triangles 8 >"$test_dir/output" 2>&1; then
    fail "cancellation during a rest reported normal completion"
fi
grep '^rest-cancel ' "$test_dir/cancel.log" >/dev/null || fail "rest did not poll cancellation"
if grep '^lighting-configure ' "$test_dir/cancel.log" >/dev/null; then fail "cancellation started a workload"; fi
test "$(grep -c '^clock-sleep ' "$test_dir/cancel.log")" = 1 || fail "cancellation waited through the entire rest"
grep 'interrupted' "$test_dir/output" >/dev/null || fail "cancellation in a rest was not reported"

echo 'Profile tests: selection, defaults, overrides, nominal durations, real rest scheduling, mandatory rest, mesh, lighting and water probe findings, the summary sheet alone and at the end, -norest and its question, slow-frame and deadline rejection and cancellation passed'
