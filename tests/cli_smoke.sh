#!/usr/bin/env bash
# Smoke test: pipe a full session into the real sahuji binary and check the result.
# Usage: tests/cli_smoke.sh path/to/sahuji
set -euo pipefail

BIN="$(cd "$(dirname "$1")" && pwd)/$(basename "$1")"
DATA="$(mktemp -d)"
trap 'rm -rf "$DATA"' EXIT
export SAHUJI_DATA_DIR="$DATA"

# `timeout` is GNU coreutils; macOS may only have `gtimeout` or neither.
if command -v timeout >/dev/null 2>&1; then TO="timeout"
elif command -v gtimeout >/dev/null 2>&1; then TO="gtimeout"
else TO=""; fi
run() { if [ -n "$TO" ]; then "$TO" 10 "$BIN"; else "$BIN"; fi; }

fail() { echo "FAIL: $*"; echo "----- output -----"; echo "$OUT"; exit 1; }

# Admin: first-time password, add two products, back out.
OUT=$(printf '%s\n' 2 password1 password1 password1 \
    1 101 "Noodles" 01-11-26 15 20 60 13 0 \
    1 102 "Milk 1L" 28-11-26 70 90 3 0 0 \
    0 exit | run)
grep -q "Product added! Selling price: 22.60" <<<"$OUT" || fail "add product"

# Customer + purchase.
OUT=$(printf '%s\n' 1 CIT-77 "Hari" 41 n exit | run)
CID=$(grep -o 'Customer ID generated: [0-9]*' <<<"$OUT" | grep -o '[0-9]*$') || fail "customer id"

OUT=$(printf '%s\n' 3 y "$CID" 101 5 102 1 checkout 200 250 exit | run)
grep -q "Amount must be at least 203.00" <<<"$OUT" || fail "short cash accepted"
grep -q "Purchase successful!" <<<"$OUT" || fail "checkout"
grep -Eq "^TOTAL +203\.00$" <<<"$OUT" || fail "receipt total"
grep -q "Change *47.00" <<<"$OUT" || fail "change"
[ -f "$DATA/receipts/bill-000001.txt" ] || fail "receipt file"

# Stock and bill persisted.
grep -q "^101,Noodles,01-11-26,15,20,55,13,0$" "$DATA/products.dat" || fail "stock not deducted: $(cat "$DATA/products.dat")"
[ "$(wc -l <"$DATA/bills.dat")" -eq 2 ] || fail "bills.dat should have 2 lines"

# EOF must terminate the program (it used to spin forever).
OUT=$(printf '' | run) || fail "binary did not exit on EOF"
grep -q "Thank you for using the app!" <<<"$OUT" || fail "EOF exit message"

echo "cli_smoke: OK"
