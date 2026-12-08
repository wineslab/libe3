#!/bin/sh
# SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
# SPDX-License-Identifier: Apache-2.0
#
# Fail if a grammar changed and the generated Lua tables did not. The service models that
# live in other repositories are checked only when OAI_DIR points at a checkout.
set -eu
here=$(cd "$(dirname "$0")/.." && pwd)
root=$(cd "$here/../.." && pwd)
py="${PYTHON:-python3}"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

"$py" "$here/gen_schema.py" aper "$root/messages/asn1/V1/e3ap-1.0.0.asn1" "$tmp/e3ap_aper.lua" --root E3-PDU
"$py" "$here/gen_schema.py" proto "$root/messages/proto/V1/e3ap-1.0.0.proto" "$tmp/e3ap_pb.lua" --root E3Pdu
set -- libe3="$root"
only="simple"
if [ -n "${OAI_DIR:-}" ]; then
  set -- "$@" oai="$OAI_DIR"
  only="simple spectrum l1_kpm"
fi
roots=""
for r in "$@"; do roots="$roots --root $r"; done
# shellcheck disable=SC2086
"$py" "$here/gen_schema.py" sm "$here/sm_sources.json" $roots --out-dir "$tmp" --only $only >/dev/null

status=0
for f in "$tmp"/*.lua; do
  name=$(basename "$f")
  if ! diff -u "$here/schema/$name" "$f" >/dev/null 2>&1; then
    echo "stale: schema/$name differs from what gen_schema.py produces now" >&2
    diff -u "$here/schema/$name" "$f" | head -20 >&2 || true
    status=1
  fi
done
[ "$status" -eq 0 ] && echo "schema tables are up to date"
exit "$status"
