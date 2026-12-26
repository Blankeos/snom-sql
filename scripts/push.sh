#!/bin/sh
# Pushes main as Blankeos, whichever GitHub account is active on this Mac.
set -eu
cd "$(dirname "$0")/.."
GH_TOKEN="$(gh auth token --user Blankeos)" git -c credential.helper= -c credential.helper='!gh auth git-credential' push -q origin HEAD:main
