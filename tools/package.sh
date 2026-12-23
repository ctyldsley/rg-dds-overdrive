#!/usr/bin/env bash
# Build the zip people download: the guided setup tool, the module and the tile app in one folder.
# Run build.sh and tile/build.sh first.
set -euo pipefail
cd "$(dirname "$0")/.."
V=$(sed -n 's/^version=//p' module/module.prop)
PY=${PYTHON:-python}
"$PY" - "$V" <<'PYEOF'
import sys, zipfile, hashlib, pathlib
v = sys.argv[1]
files = {
    'RG-DDS-Setup.bat': 'setup/RG-DDS-Setup.bat',
    'rgdds-setup.ps1': 'setup/rgdds-setup.ps1',
    'firmware.json': 'setup/firmware.json',
    f'rg-dds-overdrive-{v}.zip': f'out/rg-dds-overdrive-{v}.zip',
    'ddsod-tile.apk': 'out/ddsod-tile.apk',
    'LICENSE.txt': 'LICENSE',
}
out = pathlib.Path(f'out/RG-DDS-Setup-{v}.zip')
with zipfile.ZipFile(out, 'w', zipfile.ZIP_DEFLATED) as z:
    for name, src in files.items():
        z.write(src, f'RG-DDS-Setup/{name}')
print(out, out.stat().st_size, hashlib.sha256(out.read_bytes()).hexdigest())
PYEOF
