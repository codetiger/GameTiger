#!/bin/sh
# Creates firmware/third_party/micropython again. This is needed after adding a name
# (MP_QSTR_...) to the files in firmware/src/python, and after changing the settings
# there. Needs git, make, python3 and a C compiler.
# Usage: micropython.sh [folder with the source code of MicroPython]
set -e
VERSION=v1.29.0
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUTPUT="$ROOT/firmware/third_party/micropython"
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT

if [ -n "$1" ]; then
    SOURCE=$(cd "$1" && pwd)
else
    SOURCE="$WORK/micropython"
    git -c advice.detachedHead=false clone -q --depth 1 -b $VERSION https://github.com/micropython/micropython "$SOURCE"
fi

mkdir -p "$WORK/build/gametiger"
cp "$ROOT"/firmware/src/python/*.[ch] "$ROOT/firmware/src/python/micropython.mk" "$WORK/build/gametiger"
cp "$ROOT/firmware/src/python/mpconfigport.h" "$WORK/build"
cat > "$WORK/build/embed.mk" <<'END'
USER_C_MODULES = .
include $(MICROPYTHON_TOP)/ports/embed/embed.mk
END
make -s -C "$WORK/build" -f embed.mk MICROPYTHON_TOP="$SOURCE" > "$WORK/log" 2>&1 || { tail -20 "$WORK/log"; exit 1; }

for folder in py extmod shared genhdr port; do
    rm -rf "${OUTPUT:?}/$folder"
    cp -R "$WORK/build/micropython_embed/$folder" "$OUTPUT/$folder"
done
# The address of the state is only known when Python starts, see mpconfigport.h
python3 - "$OUTPUT" <<'END'
import sys

def change(name, old, new):
    path = sys.argv[1] + "/" + name
    with open(path) as file:
        text = file.read()
    if text.count(old) != 1:
        sys.exit("Cannot change " + name + ", as MicroPython is different now")
    with open(path, "w") as file:
        file.write(text.replace(old, new))

change("py/runtime.c", "const mp_obj_module_t mp_module___main__ = {", "mp_obj_module_t mp_module___main__ = { // GameTiger: not const")
change("py/runtime.c", "    .globals = (mp_obj_dict_t *)&MP_STATE_VM(dict_main),\n", "")
change("py/runtime.c", "    mp_obj_dict_init(&MP_STATE_VM(dict_main), 1);\n",
    "    mp_obj_dict_init(&MP_STATE_VM(dict_main), 1);\n"
    "    mp_module___main__.globals = &MP_STATE_VM(dict_main); // GameTiger\n")
change("py/builtin.h", "extern const mp_obj_module_t mp_module___main__;", "extern mp_obj_module_t mp_module___main__; // GameTiger")
change("genhdr/moduledefs.h", "extern const struct _mp_obj_module_t mp_module___main__;", "extern struct _mp_obj_module_t mp_module___main__; // GameTiger")
END
cp "$SOURCE/LICENSE" "$OUTPUT/LICENSE"
echo "Created $OUTPUT"
