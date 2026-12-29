#!/usr/bin/env bash
# Verify a clean Codespaces lifecycle run without invoking either hook.
set -euo pipefail

usage() {
	printf 'Usage: bash %s SINCE_EPOCH CREATION_LOG SIMULATOR [restart PREVIOUS_MTIME]\n' "$0" >&2
	exit 2
}
if (($# < 3)) || [[ ! $1 =~ ^[1-9][0-9]{0,11}$ ]]; then
	usage
fi
restart=0
if (($# == 5)) && [[ $4 == restart && $5 =~ ^[1-9][0-9]{0,11}$ ]]; then
	restart=1
elif (($# != 3)); then
	usage
fi
since=$1
log=$2
binary=$3
from=$(date -u -d "@$since" +%Y-%m-%dT%H:%M:%S)

if ! LC_ALL=C awk -v from="$from" -v restart="$restart" '
    BEGIN { if (restart) stage = 2 }
    /^[0-9][0-9][0-9][0-9]-/ { recent = (substr($0, 1, 10) "T" substr($0, 12, 8)) >= from }
    !recent { next }
    /Running the postCreateCommand from devcontainer.json/ { if (restart) { stage = 0; exit 1 }; stage = 1; next }
    stage == 1 && /Linking Desertscape/ { stage = 2; next }
    /Running the postStartCommand from devcontainer.json/ { stage = stage == 2 ? 3 : 0; next }
    stage == 3 && /OK: 64-bit C\+\+14 and OpenMP compile, link and run\./ { stage = 4; next }
    stage == 4 && /Outcome: success/ { stage = 5; next }
    /failed with exit code/ { stage = 0 }
    END { exit(stage == 5 ? 0 : 1) }
' "$log"; then
	if ((restart)); then
		echo 'No successful restart evidence: need postStart and Doctor success without postCreate.' >&2
	else
		echo 'No successful clean lifecycle run found: need postCreate, a link, postStart, Doctor success, and a successful outcome.' >&2
	fi
	exit 1
fi

if [[ ! -x $binary ]]; then
	printf 'Simulator is missing or not executable: %s\n' "$binary" >&2
	exit 1
fi
modified=$(stat -c %Y -- "$binary")
if ((restart)); then
	if [[ $modified != "$5" ]]; then
		echo 'Simulator executable changed on restart.' >&2
		exit 1
	fi
	printf 'PASS: restart ran Doctor without postCreate or a new executable.\n'
	exit 0
fi
if ((modified < since)); then
	printf 'Executable predates the requested rebuild: %s\n' "$binary" >&2
	exit 1
fi
printf 'PASS: automatic postCreate linked the simulator and postStart passed Doctor.\n'
