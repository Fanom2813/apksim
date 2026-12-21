#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
app="${1:?absolute output path ending in ApkSim.app}"
[[ "$app" == /*/ApkSim.app && ! -e "$app" ]]
osacompile -o "$app" launch.applescript
cp logo.icns "$app/Contents/Resources/droplet.icns"
python3 - "$app/Contents/Info.plist" <<'PY'
import plistlib, sys
path = sys.argv[1]
with open(path, 'rb') as f:
    info = plistlib.load(f)
apk = 'com.android.package-archive'
info.update(
    CFBundleIdentifier='dev.apksim.opener', CFBundleName='ApkSim',
    CFBundleDisplayName='ApkSim', CFBundleIconFile='droplet.icns',
    CFBundleDocumentTypes=[dict(
        CFBundleTypeName='Android package', CFBundleTypeRole='Viewer',
        LSHandlerRank='Default', CFBundleTypeExtensions=['apk'], LSItemContentTypes=[apk])],
    UTImportedTypeDeclarations=[dict(
        UTTypeIdentifier=apk, UTTypeConformsTo=['public.data'],
        UTTypeDescription='Android package',
        UTTypeTagSpecification={'public.filename-extension':['apk'],
                                'public.mime-type':'application/vnd.android.package-archive'})])
with open(path, 'wb') as f:
    plistlib.dump(info, f)
PY
codesign --force --sign - "$app"
codesign --verify "$app"
