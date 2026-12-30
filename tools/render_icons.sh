#!/bin/sh
# Regenerates assets/models/*.{obj,mtl}, renders them with Blender into assets/sprites/menu,
# and updates firmware/assets/generated/*.h with tools/sprite.py.
set -eu
cd "$(dirname "$0")/.."
BLENDER=${BLENDER:-$(command -v blender || echo /Applications/Blender.app/Contents/MacOS/Blender)}
PYTHON=${PYTHON:-python3}
"$PYTHON" tools/models.py
"$BLENDER" -b -P sdk/tools/render_models.py -- --models assets/models --output assets/sprites/menu settings about
"$BLENDER" -b -P sdk/tools/render_models.py -- --models assets/models --output assets/sprites/menu --small-only tiger wordmark
"$PYTHON" tools/sprite.py
