#!/usr/bin/env bash
# Measures the frame rate of each place of the town in the frozen play copy, off screen, in real time, at 1920 x 1080:
# the player standing where the place begins, for half a minute. Nothing opens on the screen. Only worth reading with the
# graphics card free (no editor, no test run, no Mixar).
#
#   Tools/measure_town_frame_rate.sh                    every place
#   Tools/measure_town_frame_rate.sh kiln bookroom      those places (the names GUT_MODE takes; "street" is Pool Street)
#   GUT_MARKS=drought=1 Tools/measure_town_frame_rate.sh pump     with marks set
#   GUT_ARGS="-ResX=960 -ResY=540" Tools/measure_town_frame_rate.sh square     with more on the game's command line
#                                                       (a smaller picture at the same rate: it is not the graphics card)
#
# Each line: the place, how many people stand in it, then a figure for every five seconds (frames a second, and the
# slowest frame of those five seconds in milliseconds). The first figure includes the place being made ready.
set -uo pipefail

PROJECT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BASE="${GUT_PLAY_BASE:-$HOME/.cache/ashmarket-sim}"
COPY_DIR="$BASE/play"

if [[ -f "$BASE/play-b/FROZEN_AT" && ( ! -f "$BASE/play/FROZEN_AT" || "$BASE/play-b/FROZEN_AT" -nt "$BASE/play/FROZEN_AT" ) ]]; then
	COPY_DIR="$BASE/play-b"
fi

PLACES=("$@")
[[ ${#PLACES[@]} -eq 0 ]] && PLACES=(street square main row tin call yard pump dam flats bones kiln bookroom)

MARKS="${GUT_MARKS:-gate.out=1}"

# somebody's game, an editor or a test run is already going: the figures would mean nothing, and it is not this tool's to stop
if ps -eo comm | grep -q "^UnrealEditor"; then
	echo "Unreal is running already (a game, an editor or a test run). Nothing is measured." >&2
	exit 1
fi

for MODE in "${PLACES[@]}"; do
	T0=$(date +%s)

	# (the start scripts hand over to the game itself, so this is the game's own process, and the only one stopped below)
	if [[ "$MODE" == "street" ]]; then
		"$PROJECT_DIR/Tools/play_frozen.sh" -GutNoSave -RenderOffscreen -nosound -GutFrameRate -forcelogflush "-GutMarks=$MARKS" ${GUT_ARGS:-} >/dev/null 2>&1 &
	else
		GUT_MODE="$MODE" "$PROJECT_DIR/Tools/play_frozen.sh" -GutNoSave -RenderOffscreen -nosound -GutFrameRate -forcelogflush "-GutMarks=$MARKS" ${GUT_ARGS:-} >/dev/null 2>&1 &
	fi

	GAME=$!

	LOG=""

	for _ in $(seq 1 45); do
		sleep 4
		LOG=$(find "$COPY_DIR/Saved/Logs" -name "Ashmarket*.log" ! -name "*CRC*" -newermt "@$T0" -exec grep -l "LogTown: Street: [A-Z].*people" {} + 2>/dev/null | head -1)
		[[ -n "$LOG" ]] && break
	done

	if [[ -z "$LOG" ]]; then
		echo "$MODE: the place was not seen to open"
	else
		sleep 32
		PEOPLE=$(grep "LogTown: Street: [A-Z][a-zA-Z' ]*, [0-9]* people" "$LOG" | tail -1 | sed -E 's/^.*Street: //')
		RATES=$(grep "Frame rate:" "$LOG" | sed -E 's/^.*Frame rate: ([0-9]+) a second, slowest frame ([0-9]+) ms/\1 (\2 ms)/' | tr '\n' ' ')
		echo "$MODE: $PEOPLE: $RATES"
	fi

	# only the game this started
	kill "$GAME" 2>/dev/null

	for _ in $(seq 1 20); do
		kill -0 "$GAME" 2>/dev/null || break
		sleep 2
	done
done
