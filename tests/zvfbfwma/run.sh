#!/usr/bin/env bash
# Builds target.c, runs it under spike without Zfh and checks the output with oracle.py. Then the controls: each
# instruction is illegal without its extension and at the SEWs it does not have, and an isa string that leaves out a
# required extension is refused.
set -uo pipefail
HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
SPIKE=${SPIKE:-"$HERE/../../build/spike"}
PK=${PK:-/opt/coprocessor-env/pk/riscv64-unknown-elf/bin/pk}
CROSS=${CROSS:-/opt/coprocessor-env/riscv/bin/riscv64-unknown-elf-gcc}
VARCH=${VARCH:-vlen:512,elen:64}
ALL=rv64gcv_zfbfmin_zvfbfmin_zvfbfwma
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
rc=0
$CROSS -O1 -march=$ALL -mabi=lp64d -o "$WORK/target" "$HERE/target.c" || exit 2
"$SPIKE" --isa=$ALL --varch="$VARCH" "$PK" "$WORK/target" > "$WORK/out.bin" \
  || { echo "target failed under $ALL"; exit 1; }
python3 "$HERE/oracle.py" "$WORK/out.bin" || rc=1

# control ISA INSTRUCTION WANT: what running the one instruction under ISA says
control() {
  local got
  got=$("$SPIKE" --isa="$1" --varch="$VARCH" "$PK" "$WORK/target" "$2" 2>&1)
  if [[ "$got" == *"$3"* ]]; then echo "ok   $2 under $1: $3"
  else echo "BAD  $2 under $1: wanted '$3', got '${got:0:120}'"; rc=1; fi
}
for insn in vv vf narrow widen move; do control $ALL $insn ran; done
for insn in e8 e32; do control $ALL $insn "illegal instruction"; done
for insn in vv vf; do control rv64gcv_zfbfmin_zvfbfmin $insn "illegal instruction"; done
for insn in narrow widen move; do control rv64gcv_zvfbfmin $insn "illegal instruction"; done
control rv64gcv_zfbfmin_zvfbfwma vv "requires 'zfbfmin' and 'zvfbfmin'"
control rv64gcv_zvfbfmin_zvfbfwma vv "requires 'zfbfmin' and 'zvfbfmin'"
[ $rc -eq 0 ] && echo "run.sh: PASS" || echo "run.sh: FAIL"
exit $rc
