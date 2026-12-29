#!/usr/bin/env bash
# Verify a clean Codespaces lifecycle run without invoking either hook.
set -euo pipefail

usage() {
	printf 'Usage: bash %s snapshot SIMULATOR | SINCE_EPOCH CREATION_LOG SIMULATOR [restart SNAPSHOT]\n' "$0" >&2
	exit 2
}

require_executable() {
	if [[ ! -f $1 || ! -x $1 || -L $1 ]]; then
		printf 'Expected a regular executable: %s\n' "$1" >&2
		exit 1
	fi
}

inconclusive() {
	printf 'Inconclusive: %s\n' "$1" >&2
	exit 2
}

snapshot_pattern='^dev=[1-9][0-9]{0,19}:ino=[1-9][0-9]{0,19}:mtime=[1-9][0-9]{0,11}:born=[0-9]{23}:sha256=[0-9a-f]{64}$'
snapshot() {
	local file=$1 metadata digest after token born format='dev=%d:ino=%i:mtime=%Y:born=%w'
	local -x TZ=UTC0 LC_ALL=C
	require_executable "$file"
	metadata=$(stat -c "$format" -- "$file") || inconclusive 'Cannot read simulator identity.'
	digest=$(sha256sum <"$file") || inconclusive 'Cannot hash simulator.'
	after=$(stat -c "$format" -- "$file") || inconclusive 'Cannot recheck simulator identity.'
	require_executable "$file"
	[[ $metadata == "$after" ]] || inconclusive 'Simulator changed during snapshot.'
	# An unlink can recycle the inode immediately. Preserve all nine fractional
	# digits of UTC birth time (%W loses them on some versions of stat).
	born=${metadata##*:born=}
	born=${born% +0000}
	token="${metadata%:born=*}:born=${born//[- :.]/}:sha256=${digest%% *}"
	[[ $token =~ $snapshot_pattern ]] || inconclusive 'No usable simulator identity or digest.'
	printf '%s\n' "$token"
}

if (($# == 2)) && [[ $1 == snapshot ]]; then
	snapshot "$2"
	exit 0
fi
if (($# < 3)) || [[ ! $1 =~ ^[1-9][0-9]{0,11}$ ]]; then
	usage
fi
restart=0
if (($# == 5)) && [[ $4 == restart && $5 =~ $snapshot_pattern ]]; then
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

if ((restart)); then
	current=$(snapshot "$binary")
	IFS=: read -r device inode modified born digest <<<"$current"
	IFS=: read -r old_device old_inode old_modified old_born old_digest <<<"$5"
	# Inodes are comparable only on the same device. A remount can renumber it.
	[[ $device == "$old_device" ]] || inconclusive 'Simulator device changed across restart.'
	if [[ $inode != "$old_inode" || $born != "$old_born" || $modified != "$old_modified" || $digest != "$old_digest" ]]; then
		echo 'Simulator executable changed on restart.' >&2
		exit 1
	fi
	printf 'PASS: restart ran Doctor without postCreate or a new executable.\n'
	exit 0
fi
require_executable "$binary"
modified=$(stat -c %Y -- "$binary")
if ((modified < since)); then
	printf 'Executable predates the requested rebuild: %s\n' "$binary" >&2
	exit 1
fi
printf 'PASS: automatic postCreate linked the simulator and postStart passed Doctor.\n'
