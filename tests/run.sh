#!/bin/sh
# SPDX-License-Identifier: MIT
# Runs every test through ./ebasic in a scratch directory and compares
# stdout+stderr with the matching .out file. Set UPDATE=1 to regenerate.

top=$(cd "$(dirname "$0")/.." && pwd)
eb=$(cd "$(dirname "${EBASIC:-$top/ebasic}")" && pwd)/$(basename "${EBASIC:-$top/ebasic}")
pass=0
fail=0

# *.bas are loaded and run, *.in are typed into the direct mode on stdin
for t in "$top"/tests/*.bas "$top"/tests/*.in; do
	name=$(basename "$t")
	name=${name%.*}
	dir=$(mktemp -d)
	case "$t" in
	*.bas) out=$("$eb" -d "$dir" "$t" </dev/null 2>&1; echo "[exit $?]") ;;
	*.in)  out=$("$eb" -d "$dir" <"$t" 2>&1; echo "[exit $?]") ;;
	esac
	rm -rf "$dir"
	if [ -n "$UPDATE" ]; then
		printf '%s\n' "$out" > "$top/tests/$name.out"
	fi
	if printf '%s\n' "$out" | diff -u "$top/tests/$name.out" - > /tmp/ebasic-test-$$.diff; then
		pass=$((pass + 1))
	else
		fail=$((fail + 1))
		echo "FAIL: $name"
		cat /tmp/ebasic-test-$$.diff
	fi
	rm -f /tmp/ebasic-test-$$.diff
done

# tests/*.py drive the interpreter through pseudo-terminals
if command -v python3 >/dev/null 2>&1; then
	for t in "$top"/tests/*.py; do
		if python3 "$t" "$eb"; then
			pass=$((pass + 1))
		else
			fail=$((fail + 1))
			echo "FAIL: $(basename "$t" .py)"
		fi
	done
fi

echo "$pass passed, $fail failed"
[ "$fail" = 0 ]
