#!/bin/sh
# PostToolUse (Edit|Write): clang-format the C++ file Claude just changed, so the
# code stays in the project's style (.clang-format) without a separate step.
file=$(python3 -c 'import json,sys; print(json.load(sys.stdin).get("tool_input",{}).get("file_path",""))' 2>/dev/null)
case "$file" in
    *.cpp|*.h) command -v clang-format >/dev/null 2>&1 && clang-format -i "$file" ;;
esac
exit 0
