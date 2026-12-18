#!/bin/sh
# Run on native ARM64 Linux. Source archives may be cached in build/.
set -eu
cd "$(dirname "$0")/.."
[ "$(uname -s)-$(uname -m)" = Linux-aarch64 ] || { echo 'Use an ARM64 Linux build machine.' >&2; exit 1; }
version=$(cat VERSION)
archive=rgdsssh-$version-aarch64.zip
mkdir -p build dist
fetch() {
    name=${1##*/}
    if [ ! -f "build/$name" ]; then
        curl -fsSL --retry 3 -o "build/$name.tmp" "$1"
        mv "build/$name.tmp" "build/$name"
    fi
    echo "$2  build/$name" | sha256sum -c -
    tar -xf "build/$name" -C build
}
fetch https://www.leonerd.org.uk/code/libvterm/libvterm-0.3.3.tar.gz 09156f43dd2128bd347cbeebe50d9a571d32c64e0cf18d211197946aff7226e0
fetch https://matt.ucc.asn.au/dropbear/releases/dropbear-2026.91.tar.bz2 defa924475abf6bc1e74abc00173e46bfdc804bd47caafa14f5a4ef0cc76da34
db=build/dropbear-2026.91
(
    cd "$db"
    ./configure --disable-zlib --disable-syslog --disable-wtmp --disable-lastlog \
        --disable-utmp --disable-pututline --disable-pututxline --disable-loginfunc
    make -j4 PROGRAMS=dbclient
)
make -B -j4 DBCLIENT=./bin/dbclient VTERM=build/libvterm-0.3.3 check
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
app=$stage/rgdsssh
mkdir -p "$app/bin" "$app/fonts" "$app/licenses" "$app/assets"
cp VERSION LICENSE README.md launch.sh "$app/"
cp assets/icon.png "$app/assets/"
cp fonts/JetBrainsMono-Medium.ttf fonts/OFL.txt "$app/fonts/"
cp "$db/LICENSE" "$app/licenses/dropbear"
cp "$db/libtomcrypt/LICENSE" "$app/licenses/libtomcrypt"
cp "$db/libtommath/LICENSE" "$app/licenses/libtommath"
cp build/libvterm-0.3.3/LICENSE "$app/licenses/libvterm"
cp build/rgdsssh "$db/dbclient" "$app/bin/"
strip "$app/bin/"*
chmod 755 "$app/launch.sh" "$app/bin/"*
"$app/bin/dbclient" -V
(cd "$stage" && zip -q -X -r "$archive" rgdsssh)
mv "$stage/$archive" dist/
(cd dist && sha256sum "$archive" > "$archive.sha256" && cat "$archive.sha256")
