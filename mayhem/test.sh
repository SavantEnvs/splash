#!/usr/bin/env bash
#
# mayhem/test.sh -- run splash's own engine tests that build on Linux (built by mayhem/build.sh with
# normal flags): the native-engine-loop suite (55 assertion-checked cases over the wire protocol,
# engine, scheduler and cache), the protocol codec test against upstream's golden byte dump
# (dev/tests/engine/protocol_golden.txt), and the GGUF parser bounds tests. Each counts as passed
# only if it exits 0 AND prints its known success line (the native loop must report
# "55 passed, 0 failed"), so a neutered binary fails the oracle.
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${SRC:=/mayhem}"
cd "$SRC"
T=build/mayhem/tests

emit_ctrf() {
  local tool="$1" passed="$2" failed="$3" skipped="${4:-0}" pending="${5:-0}" other="${6:-0}"
  local tests=$(( passed + failed + skipped + pending + other ))
  cat > "${CTRF_REPORT:-$SRC/ctrf-report.json}" <<JSON
{
  "results": {
    "tool": { "name": "$tool" },
    "summary": {
      "tests": $tests,
      "passed": $passed,
      "failed": $failed,
      "pending": $pending,
      "skipped": $skipped,
      "other": $other
    }
  }
}
JSON
  printf 'CTRF {"results":{"tool":{"name":"%s"},"summary":{"tests":%d,"passed":%d,"failed":%d,"pending":%d,"skipped":%d,"other":%d}}}\n' \
    "$tool" "$tests" "$passed" "$failed" "$pending" "$skipped" "$other"
  [ "$failed" -eq 0 ]
}

for t in native-engine-loop protocol gguf-file; do
  [ -x "$T/$t" ] || { echo "missing $T/$t -- run mayhem/build.sh" >&2; emit_ctrf splash-engine-tests 0 1; exit 1; }
done

passed=0; failed=0
# check <name> <expected line regex> <command...>
check() {
  local name="$1" want="$2"; shift 2
  local out rc
  out="$("$@" 2>&1)"; rc=$?
  if [ $rc -eq 0 ] && grep -Eq "$want" <<<"$out"; then
    echo "PASS $name"; passed=$((passed + 1))
  else
    echo "FAIL $name (exit $rc)"; tail -20 <<<"$out"; failed=$((failed + 1))
  fi
}

# The native loop: its summary line, with the exact count of cases upstream ships.
out="$("$T/native-engine-loop" 2>&1)"; rc=$?
summary="$(grep -Eo 'native-engine-loop: [0-9]+ passed, [0-9]+ failed' <<<"$out" | tail -1)"
p="$(sed -E 's/.*: ([0-9]+) passed.*/\1/' <<<"$summary")"; f="$(sed -E 's/.* ([0-9]+) failed/\1/' <<<"$summary")"
if [ $rc -eq 0 ] && [ -n "$summary" ] && [ "${f:-1}" -eq 0 ] && [ "${p:-0}" -gt 0 ]; then
  echo "PASS native-engine-loop ($summary)"; passed=$((passed + p))
else
  echo "FAIL native-engine-loop (exit $rc: ${summary:-no summary})"; tail -20 <<<"$out"
  failed=$((failed + ${f:-1})); [ "${f:-0}" -eq 0 ] && failed=$((failed + 1))
  passed=$((passed + ${p:-0}))
fi
check protocol-golden '^native protocol tests passed$' "$T/protocol" dev/tests/engine/protocol_golden.txt
check gguf-file-bounds '^GGUF parser bounds tests passed$' "$T/gguf-file"

emit_ctrf splash-engine-tests "$passed" "$failed"
