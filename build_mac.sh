#!/usr/bin/env bash
set -euo pipefail

# Build script for native macOS NuonuoPet.app (Apple Silicon + Intel Universal or local arch).
# Usage:
#   ./build_mac.sh              # Build for current Mac architecture & create NuonuoPet.app
#   ./build_mac.sh --universal  # Build Universal binary (arm64 + x86_64) for distribution

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$SCRIPT_DIR"

UNIVERSAL=0
if [[ "${1:-}" == "--universal" ]]; then
    UNIVERSAL=1
fi

mkdir -p build

echo "[1/3] Running portable C++17 unit tests..."
clang++ -std=c++17 -O2 -Wall -Wextra -o build/test_pet_state tests/test_pet_state.cpp
./build/test_pet_state

echo "[2/3] Compiling native macOS Objective-C++ app..."
APP_DIR="NuonuoPet.app"
rm -rf "$APP_DIR"
mkdir -p "$APP_DIR/Contents/MacOS" "$APP_DIR/Contents/Resources"

ARCH_FLAGS=()
if [[ "$UNIVERSAL" -eq 1 ]]; then
    ARCH_FLAGS=(-arch arm64 -arch x86_64)
    echo "      Target: Universal (arm64 + x86_64)"
else
    echo "      Target: Native ($(uname -m))"
fi

clang++ -std=c++17 -O2 -Wall -Wextra -ObjC++ -fobjc-arc \
    -mmacosx-version-min=11.0 \
    "${ARCH_FLAGS[@]}" \
    src/main_mac.mm \
    -framework Cocoa \
    -framework CoreGraphics \
    -framework CoreText \
    -framework QuartzCore \
    -o "$APP_DIR/Contents/MacOS/NuonuoPet"

echo "[3/3] Packaging NuonuoPet.app bundle & icon..."
cp -R assets "$APP_DIR/Contents/Resources/assets"
cp quotes.txt "$APP_DIR/Contents/Resources/quotes.txt"

# Build native macOS AppIcon.icns from assets/nuonuo_icon.png (fallback: idle_sit.png)
ICON_SRC="assets/nuonuo_icon.png"
if [[ ! -f "$ICON_SRC" ]]; then
    ICON_SRC="assets/idle_sit.png"
fi
if command -v sips >/dev/null 2>&1 && command -v iconutil >/dev/null 2>&1 && [[ -f "$ICON_SRC" ]]; then
    ICONSET="build/AppIcon.iconset"
    rm -rf "$ICONSET"
    mkdir -p "$ICONSET"
    for sz in 16 32 128 256 512; do
        sips -z "$sz" "$sz" "$ICON_SRC" --out "$ICONSET/icon_${sz}x${sz}.png" >/dev/null 2>&1 || true
        dbl=$((sz * 2))
        sips -z "$dbl" "$dbl" "$ICON_SRC" --out "$ICONSET/icon_${sz}x${sz}@2x.png" >/dev/null 2>&1 || true
    done
    iconutil -c icns "$ICONSET" -o "$APP_DIR/Contents/Resources/AppIcon.icns" 2>/dev/null || true
fi

cat > "$APP_DIR/Contents/Info.plist" << 'EOF'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleDevelopmentRegion</key>
    <string>zh_CN</string>
    <key>CFBundleExecutable</key>
    <string>NuonuoPet</string>
    <key>CFBundleIconFile</key>
    <string>AppIcon</string>
    <key>CFBundleIdentifier</key>
    <string>com.nuonuo.pet</string>
    <key>CFBundleInfoDictionaryVersion</key>
    <string>6.0</string>
    <key>CFBundleName</key>
    <string>糯糯桌宠</string>
    <key>CFBundleDisplayName</key>
    <string>糯糯桌宠</string>
    <key>CFBundlePackageType</key>
    <string>APPL</string>
    <key>CFBundleShortVersionString</key>
    <string>1.0.0</string>
    <key>CFBundleVersion</key>
    <string>1</string>
    <key>LSMinimumSystemVersion</key>
    <string>11.0</string>
    <key>LSUIElement</key>
    <true/>
    <key>NSHighResolutionCapable</key>
    <true/>
</dict>
</plist>
EOF

# Ad-hoc sign so macOS Gatekeeper / local launch runs cleanly
if command -v codesign >/dev/null 2>&1; then
    codesign --force --deep --sign - "$APP_DIR" >/dev/null 2>&1 || true
fi

echo "Done! Built $APP_DIR (run with: open NuonuoPet.app)"
