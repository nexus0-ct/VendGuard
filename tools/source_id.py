#!/usr/bin/env python3
"""Fingerprint the actual firmware inputs, including uncommitted changes."""
from pathlib import Path
import hashlib

root = Path(__file__).resolve().parents[1]
files = [p for p in (root / 'firmware').rglob('*') if p.is_file()
         and not any(x.startswith('build') for x in p.parts) and 'Drivers' not in p.parts]
files += [root / 'diagram.json', root / 'wokwi.toml']
h = hashlib.sha256()
for p in sorted(files):
    h.update(str(p.relative_to(root)).encode() + b'\0' + p.read_bytes())
print(('vg5-' if (root/'firmware/Vend').is_dir() else 'vg4-' if (root/'firmware/Board/runtime_rtos.c').exists() else 'vg3-') + h.hexdigest()[:16])
