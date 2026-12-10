#!/bin/sh
# xglbench built with XB_NO_DEMO=1: no opening image, no -demo and none of
# their options; -nologo is still taken.
set -u
bench=${1:-./build/xglbench-nodemo-test}
dir=$(mktemp -d "${TMPDIR:-/tmp}/xglbench-nodemo.XXXXXX") || exit 1
trap 'rm -rf "$dir"' EXIT HUP INT TERM
fail() { echo "FAIL: $*" >&2; exit 1; }

help=$("$bench" -help) || fail "-help failed"
echo "$help" | grep -q "XB_NO_DEMO=1" || fail "the help does not say the picture is left out"
for option in -demo -animate -noanimate -sound -nosound -trans -notrans -glass -shadows \
              -flash -noflash -fps -autoreset -noautoreset -detail; do
    echo "$help" | grep -q -- "^ *$option " && fail "the help lists $option"
    "$bench" $option -list >/dev/null 2>&1 && fail "$option was taken"
done
"$bench" -nologo -list >/dev/null 2>&1 || fail "-nologo was refused"
"$bench" -logo 0 -list >/dev/null 2>&1 || fail "-logo 0 was refused"
XB_TEST_LOG="$dir/log" "$bench" -quick -test overhead/swap > "$dir/out" 2>/dev/null ||
    fail "a run failed"
grep "^logo" "$dir/log" >/dev/null 2>&1 && fail "a picture was drawn"
grep "logo/" "$dir/out" >/dev/null && fail "the report has a picture's row"
grep "^overhead/swap" "$dir/out" >/dev/null || fail "the run has no result"
echo "no-demo tests passed"
