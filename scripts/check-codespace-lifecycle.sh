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
    # Never inherit freshness from the previous line. Codespaces uses UTC and CRLF.
    /^[[:space:]]*$/ { next }
    stage == "passed" && /^=+\r?$/ { next }
    {
        # Compare UTC timestamps including fractional seconds, without the Z suffix.
        stamp = substr($0, 1, 10) "T" substr($0, 12, index($0, "Z") - 12)
        if (!sub(/^[0-9][0-9][0-9][0-9]-[01][0-9]-[0-3][0-9][ T][0-2][0-9]:[0-5][0-9]:[0-5][0-9]([.][0-9]+)?Z: /, "") || stamp < from) {
            stage = ""
            next
        }
        sub(/\r$/, "")
    }
    # Only another up supersedes a completed run. Any postCreate rules out restart.
    /^(\$[[:space:]]+)?devcontainer[[:space:]]+up([[:space:]]|$)/ {
        from = stamp  # Even a fresh check cannot predate this invocation.
        stage = restart ? "start" : "create"
        delete tools
        next
    }
    /^Running the postCreateCommand from devcontainer[.]json/ {
        if (restart) { stage = ""; exit }
        stage = stage == "create" ? "link" : ""
        next
    }
    stage == "passed" { next }
    # Polling may see the outcome before exit. Other commands share the exit marker.
    /^devcontainer process exited/ {
        stage = stage == "exit" && $0 == "devcontainer process exited with exit code 0" ? "passed" : ""
        next
    }
    /^(\$[[:space:]]+)?devcontainer([[:space:]]|$)/ { stage = ""; next }
    /^FAIL:|failed with exit code/ { stage = ""; next }
    stage == "link" && $0 == "Linking Desertscape" { stage = "start"; next }
    /^Running the postStartCommand from devcontainer[.]json/ {
        stage = stage == "start" ? "probe" : ""
        next
    }
    $0 == "OK: 64-bit C++14 and OpenMP compile, link and run." {
        stage = stage == "probe" ? "tools" : ""
        next
    }
    stage == "tools" && /^OK: (node|pi|rg|fd) \(mise\): [^[:space:]]/ { tools[$2] = 1; next }
    /^Outcome:/ {
        managed = tools["node"] && tools["pi"] && tools["rg"] && tools["fd"]
        stage = stage == "tools" && managed && /^Outcome: success([[:space:]]|$)/ ? "exit" : ""
    }
    END { exit(stage == "passed" ? 0 : 1) }
' "$log"; then
	if ((restart)); then
		echo 'No successful restart evidence: need postStart and managed Doctor without postCreate in one successful devcontainer up with exit code 0.' >&2
	else
		echo 'No successful clean lifecycle run found: need postCreate, a link, postStart and managed Doctor in one successful devcontainer up with exit code 0.' >&2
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
