#!/bin/sh
# SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
# SPDX-License-Identifier: Apache-2.0
#
# Run the Wireshark dissector tests. Needs tshark, asn1tools, protobuf, protoc;
# pyzmq adds the real-libzmq check; OAI_DIR (an openairinterface5g checkout)
# adds the spectrum and L1-KPM service models.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
exec "${PYTHON:-python3}" "$here/run_tests.py" "$@"
