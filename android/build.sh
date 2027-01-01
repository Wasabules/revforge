#!/usr/bin/env bash
# Construit l'application Android, sans Gradle : android/build/revforge-voices.apk.
#
#   android/build.sh
#
# Il faut le SDK Android (ANDROID_HOME, ~/Android/Sdk par défaut) avec un NDK, des build-tools et une plateforme, Java 17 ou plus, et Python 3.
# Réglages facultatifs : ABIS ("arm64-v8a"), JOBS (6), NDK_VERSION, BUILD_TOOLS, PLATFORM.
# L'APK est signé avec la clé de débogage d'Android (~/.android/debug.keystore), ou une clé du même genre créée dans le dossier de construction :
# de quoi l'installer soi-même, pas le publier.
set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$(dirname "$here")"
build="$here/build"
sdk="${ANDROID_HOME:-$HOME/Android/Sdk}"
ndk="$sdk/ndk/${NDK_VERSION:-27.1.12297006}"
tools="$sdk/build-tools/${BUILD_TOOLS:-36.0.0}"
platform="$sdk/platforms/${PLATFORM:-android-36}/android.jar"
read -ra abis <<< "${ABIS:-arm64-v8a armeabi-v7a x86_64}"
jobs="${JOBS:-6}"
min_sdk=26
target_sdk=36

for needed in "$ndk/build/cmake/android.toolchain.cmake" "$tools/aapt2" "$tools/d8" "$tools/zipalign" "$tools/apksigner" "$platform"; do
  [[ -e "$needed" ]] || { echo "absent : $needed" >&2; exit 1; }
done

# La version est celle de la bibliothèque (revforge.h).
version_part() { sed -n "s/^#define REVFORGE_VERSION_$1 \([0-9]*\)$/\1/p" "$root/core/include/revforge.h"; }
major="$(version_part MAJOR)"; minor="$(version_part MINOR)"; patch="$(version_part PATCH)"

package="$build/package"
rm -rf "$package"
mkdir -p "$package/lib"

# ── Le code natif ──
for abi in "${abis[@]}"; do
  echo "── $abi"
  cmake -Wno-deprecated -S "$here" -B "$build/$abi" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE="$ndk/build/cmake/android.toolchain.cmake" -DANDROID_ABI="$abi" -DANDROID_PLATFORM="android-$min_sdk" \
    -DANDROID_STL=c++_static -DANDROID_ARM_MODE=arm -DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON > /dev/null
  cmake --build "$build/$abi" --target revforge_phone --parallel "$jobs"
  mkdir -p "$package/lib/$abi"
  "$ndk"/toolchains/llvm/prebuilt/*/bin/llvm-strip --strip-unneeded -o "$package/lib/$abi/librevforge_phone.so" "$build/$abi/librevforge_phone.so"
done

# ── Les ressources ──
echo "── ressources"
generated="$build/generated"
rm -rf "$generated"
mkdir -p "$generated/res" "$generated/java" "$generated/classes"
python3 "$here/presets_xml.py" "$root" "$generated/res"
"$tools/aapt2" compile --dir "$here/app/res" -o "$generated/res.zip"
"$tools/aapt2" compile --dir "$generated/res" -o "$generated/presets.zip"
"$tools/aapt2" link -I "$platform" --manifest "$here/app/AndroidManifest.xml" --java "$generated/java" \
  --min-sdk-version "$min_sdk" --target-sdk-version "$target_sdk" \
  --version-code "$((major * 10000 + minor * 100 + patch))" --version-name "$major.$minor.$patch" \
  -o "$generated/base.apk" "$generated/res.zip" "$generated/presets.zip"

# ── Le Java ──
echo "── java"
find "$here/app/java" "$generated/java" -name '*.java' > "$generated/sources.txt"
javac -nowarn -Xlint:all,-options,-serial -source 17 -target 17 -encoding UTF-8 -classpath "$platform" -d "$generated/classes" @"$generated/sources.txt"
find "$generated/classes" -name '*.class' > "$generated/classes.txt"
"$tools/d8" --release --min-api "$min_sdk" --lib "$platform" --output "$package" @"$generated/classes.txt"

# ── L'APK : les bibliothèques sans compression, alignées sur 16 Ko, pour que le système les lise sur place ──
echo "── apk"
unsigned="$generated/unsigned.apk"
cp "$generated/base.apk" "$unsigned"
python3 - "$unsigned" "$package" <<'PY'
import sys
import zipfile
from pathlib import Path

package = Path(sys.argv[2])
with zipfile.ZipFile(sys.argv[1], "a") as apk:
    for path in sorted(p for p in package.rglob("*") if p.is_file()):
        info = zipfile.ZipInfo(path.relative_to(package).as_posix(), (1981, 1, 1, 1, 1, 2))
        info.external_attr = 0o644 << 16
        stored = path.suffix == ".so"
        apk.writestr(info, path.read_bytes(), zipfile.ZIP_STORED if stored else zipfile.ZIP_DEFLATED)
PY
apk="$build/revforge-voices.apk"
"$tools/zipalign" -f -P 16 4 "$unsigned" "$apk"

keystore="$HOME/.android/debug.keystore"
if [[ ! -f "$keystore" ]]; then
  keystore="$build/debug.keystore"
  [[ -f "$keystore" ]] || keytool -genkeypair -keystore "$keystore" -storepass android -keypass android -alias androiddebugkey \
    -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=Android Debug,O=Android,C=US"
fi
"$tools/apksigner" sign --ks "$keystore" --ks-pass pass:android --key-pass pass:android --ks-key-alias androiddebugkey "$apk"
rm -f "$apk.idsig"

"$tools/zipalign" -c -P 16 4 "$apk"
"$tools/apksigner" verify "$apk"
echo "$apk ($(du -h "$apk" | cut -f1))"
