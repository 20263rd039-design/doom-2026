#!/bin/bash
# app.sh <doom binary> <folder>: makes DOOM.app there, so macOS can ask for the
# microphone in the game's own name.
set -e
A="$2/DOOM.app"; mkdir -p "$A/Contents/MacOS"
cat > "$A/Contents/Info.plist" <<'P'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleIdentifier</key><string>local.doom.vega</string>
<key>CFBundleName</key><string>DOOM</string>
<key>CFBundleExecutable</key><string>doom</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>CFBundleShortVersionString</key><string>2026</string>
<key>CFBundleVersion</key><string>1</string>
<key>LSMinimumSystemVersion</key><string>14.0</string>
<key>NSHighResolutionCapable</key><true/>
<key>LSApplicationCategoryType</key><string>public.app-category.action-games</string>
<key>NSAppTransportSecurity</key><dict><key>NSAllowsLocalNetworking</key><true/></dict>
<key>NSMicrophoneUsageDescription</key><string>Para que puedas hablar con Vega, tu compañera, mientras juegas.</string>
<key>NSSpeechRecognitionUsageDescription</key><string>Convierte en texto lo que le dices a Vega. Se hace dentro de tu Mac.</string>
</dict></plist>
P
cp "$1" "$A/Contents/MacOS/doom.new"; mv "$A/Contents/MacOS/doom.new" "$A/Contents/MacOS/doom"
# A fixed requirement: the microphone permission survives new versions.
codesign --force --sign - -r='designated => identifier "local.doom.vega"' "$A"
