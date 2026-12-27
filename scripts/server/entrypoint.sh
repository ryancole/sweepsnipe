#!/bin/bash
# Starts the dedicated server. Settings come from the environment, so hosting can change them without a new image.
set -euo pipefail

url="${MAP:-/Game/Maps/Drydock}"
if [[ "${BOTS:-0}" != 0 ]]; then
	url+="?Bots=${BOTS}?BotDifficulty=${BOT_DIFFICULTY:-Normal}"
fi
# Ends the server once it has had no players for this long. Unset or 0: never.
if [[ "${EMPTY_EXIT_SECONDS:-0}" != 0 ]]; then
	set -- "-EmptyExitSeconds=${EMPTY_EXIT_SECONDS}" "$@"
fi

# Ends the server after this long, whoever is playing. Unset or 0: never.
limit=()
if [[ "${MAX_LIFE_SECONDS:-0}" != 0 ]]; then
	limit=(timeout --kill-after=30 "${MAX_LIFE_SECONDS}")
fi

# Named for its configuration: SweepSnipeServer (Development) or SweepSnipeServer-Linux-Shipping.
binaries=(/opt/server/SweepSnipe/Binaries/Linux/SweepSnipeServer*)
for binary in "${binaries[@]}"; do
	if [[ -f "$binary" && -x "$binary" && "$binary" != *.* ]]; then
		echo "Starting $(basename "$binary") $url on UDP port ${PORT:-7777}"
		# exec, so the server itself gets the signal to stop.
		exec "${limit[@]}" "$binary" SweepSnipe "$url" "-port=${PORT:-7777}" -log -unattended "$@"
	fi
done
echo "No server binary in /opt/server" >&2
exit 1
