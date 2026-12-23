#!/bin/bash
# Builds ACIDsquared and HEARTBREAK on your own Mac and installs them for Logic (for when GitHub's build queue is stuck).
# Needs Apple's free Command Line Tools (not the full Xcode). Everything else goes in ~/ACIDsquared-build, which you can delete afterwards.
#   bash build_on_mac.sh [branch]
set -euo pipefail
BRANCH="${1:-main}"
WORK="$HOME/ACIDsquared-build"
DEST="$HOME/Library/Audio/Plug-Ins/Components"

if ! xcode-select -p >/dev/null 2>&1; then
    echo "Apple's Command Line Tools are missing. Click INSTALL in the window that opens, wait until it is done, then run this command again."
    xcode-select --install || true
    exit 1
fi
mkdir -p "$WORK" "$DEST"
cd "$WORK"

CMAKE="$(command -v cmake || true)"
[ -z "$CMAKE" ] && [ -x "$HOME/.homebrew/bin/cmake" ] && CMAKE="$HOME/.homebrew/bin/cmake"
[ -z "$CMAKE" ] && [ -x /opt/homebrew/bin/cmake ] && CMAKE=/opt/homebrew/bin/cmake
if [ -z "$CMAKE" ]; then
    V=3.31.6
    if [ ! -d "cmake-$V-macos-universal" ]; then
        echo "Downloading CMake (the build tool)..."
        curl -fL --progress-bar -o cmake.tar.gz "https://github.com/Kitware/CMake/releases/download/v$V/cmake-$V-macos-universal.tar.gz"
        tar xzf cmake.tar.gz && rm cmake.tar.gz
    fi
    CMAKE="$WORK/cmake-$V-macos-universal/CMake.app/Contents/bin/cmake"
fi

echo "Getting the source..."
if [ -d acid/.git ]; then git -C acid fetch -q --depth 1 origin "$BRANCH" && git -C acid checkout -q --force FETCH_HEAD
else git clone -q --depth 1 -b "$BRANCH" https://github.com/emilioderoeck-png/acid.git acid; fi

echo "Building (a few minutes; the fan may spin up)..."
"$CMAKE" -S acid -B out -DCMAKE_BUILD_TYPE=Release > configure.log 2>&1 || { tail -20 configure.log; echo "Setting up failed: send these lines to Claude."; exit 1; }
"$CMAKE" --build out --config Release -j "$(sysctl -n hw.ncpu)" --target ACIDsquared_AU HEARTBREAK_AU > build.log 2>&1 || { grep -E "error|Error" build.log | head -20; echo "The build failed: send these lines to Claude."; exit 1; }

for P in ACIDsquared HEARTBREAK; do
    SRC="$(find out -type d -name "$P.component" -path "*AU*" | head -1)"
    [ -n "$SRC" ] || { echo "$P was not built"; exit 1; }
    codesign --force --deep --sign - "$SRC" 2>/dev/null
    rm -rf "${DEST:?}/$P.component"
    cp -R "$SRC" "$DEST/"
    echo "$P $(defaults read "$DEST/$P.component/Contents/Info" CFBundleShortVersionString) installed"
done
killall -9 AudioComponentRegistrar 2>/dev/null || true
echo "Done. Restart Logic: AU Instruments > AcidLab."
