#!/usr/bin/env bash
# Has ElevenLabs speak what the town's people say: see Tools/make_town_voices.py for what it takes.
# The tool itself reads the key from .env.local. It is never printed and never written anywhere else.
set -euo pipefail

PROJECT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
VENV="${ASHMARKET_VOICES_VENV:-$HOME/.cache/ashmarket-sim/voices-venv}"

if [[ ! -x "$VENV/bin/python" ]]; then
	python3 -m venv "$VENV"
fi

# whatever the tools need that the environment has not got yet
"$VENV/bin/python" -c "import elevenlabs, dotenv" 2>/dev/null || "$VENV/bin/pip" install -q -r "$PROJECT_DIR/Tools/requirements.txt"

# and what the measuring of a voice needs (Tools/check_voice_band.py); ffmpeg does the reading
"$VENV/bin/python" -c "import numpy" 2>/dev/null || "$VENV/bin/pip" install -q numpy

# Choosing a voice also asks the listeners (Tools/check_town_voices.py), which want another python: the one in
# ASHMARKET_CHECK_PYTHON, or ~/.cache/ashmarket-sim/voicecheck-venv/bin/python. Without it voices are chosen on their band
# and body alone and no line is read back. It is made like this, and changes nothing in the Kimodo environment it stands on:
#   K=~/Repos/DigitalHumanStudio/.runtime/kimodo/venv; V=~/.cache/ashmarket-sim/voicecheck-venv
#   "$(readlink -f $K/bin/python)" -m venv $V
#   $K/bin/python -c "import site; print(site.getsitepackages()[0])" > "$($V/bin/python -c 'import site; print(site.getsitepackages()[0])')/kimodo_overlay.pth"
#   $V/bin/pip install librosa torchmetrics onnxruntime soundfile
#   $V/bin/pip install --no-deps torchaudio==2.9.1 --index-url https://download.pytorch.org/whl/cu128

if [[ ! -f "$PROJECT_DIR/.env.local" ]]; then
	echo "There is no .env.local with an ElevenLabs key in it: run npx -y @elevenlabs/cli@latest onboard init" >&2
	exit 1
fi

exec "$VENV/bin/python" -B -u "$PROJECT_DIR/Tools/make_town_voices.py" "$@"
