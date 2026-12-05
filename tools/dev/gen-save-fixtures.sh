#!/usr/bin/env bash
# ReImagined (Batch 6, 6.1): make the golden save-block fixtures that are missing.
#
#   tools/dev/gen-save-fixtures.sh [BIN_DIR]      (default build/linux/bin; build the game first)
#
# Runs the "savefixtures" smoke mode with RI_SAVE_FIXTURES_WRITE=1: for every registered save-extension block it
# writes tests/reimagined/fixtures/saveblocks/<tag>.v<version>.rixc for each version 1..current that has no file
# yet. Existing files are NEVER overwritten: an old version's fixture is the bytes that version shipped.
#
# When you add a block:       run this, commit the new fixture.
# When you bump a block (vN -> vN+1): the old fixture vN must already be in the folder (it is, if the block was
#   covered when vN shipped). Run this to add vN+1 from the new code. Older versions you never had a fixture for can
#   only be derived from the code that wrote them: add a { tag, version, bytes-to-drop } row to kLegacy in
#   uplink/src/reimagined/smoketest/savefixtures_smoke.cpp (blocks only grow at the end), or write the file by hand.
# The CI smoke step ("savefixtures") fails until every version of every block has its fixture and loads clean.
set -euo pipefail
cd "$(dirname "$0")/../.."
BIN_DIR=${1:-build/linux/bin}
export RI_SAVE_FIXTURES_WRITE=1
export RI_SAVE_FIXTURES="$PWD/tests/reimagined/fixtures/saveblocks"
mkdir -p "$RI_SAVE_FIXTURES"
tools/ci/smoke-linux.sh "$BIN_DIR" build/smoke-fixtures savefixtures
git status --short tests/reimagined/fixtures || true
