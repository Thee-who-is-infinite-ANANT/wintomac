#!/bin/sh
# Build build/Wintomac.app from app/Wintomac.swift. The app uses the converter in this checkout, so it records
# where the checkout is; rebuild it if you move the folder.
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
APP=$ROOT/build/Wintomac.app
mkdir -p "$APP/Contents/MacOS"
swiftc -O -parse-as-library -target arm64-apple-macos15.0 -o "$APP/Contents/MacOS/Wintomac" "$ROOT/app/Wintomac.swift"
PLIST=$APP/Contents/Info.plist
cat > "$PLIST" <<'EOF'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
  <key>CFBundleExecutable</key><string>Wintomac</string>
  <key>CFBundleIdentifier</key><string>dev.wintomac.app</string>
  <key>CFBundleName</key><string>Wintomac</string>
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>CFBundleShortVersionString</key><string>0.1</string>
  <key>LSMinimumSystemVersion</key><string>15.0</string>
  <key>NSHighResolutionCapable</key><true/>
  <key>WintomacRoot</key><string></string>
</dict></plist>
EOF
plutil -replace WintomacRoot -string "$ROOT" "$PLIST"
codesign -s - --force "$APP" 2>/dev/null
echo "[app] $APP"
