#!/usr/bin/env python3
from pathlib import Path
import sys

path = Path(sys.argv[1])
text = path.read_text()
old = 'members = ["vnt-web", "vnt-ipc", "vnt-core", "vnt-jni", "vnt-desktop/src-tauri"]'
new = 'members = ["vnt-ipc", "vnt-core"]'
if old not in text:
    raise SystemExit("VNT workspace members block not found")
path.write_text(text.replace(old, new, 1))
