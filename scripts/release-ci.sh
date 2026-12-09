#!/usr/bin/env bash
set -euo pipefail
while (($#)); do
  case "$1" in
    --os) os=$2; shift 2 ;;
    --arch) arch=$2; shift 2 ;;
    --output) output=$2; shift 2 ;;
    *) echo "Unknown argument: $1" >&2; exit 2 ;;
  esac
done
: "${os:?}" "${arch:?}" "${output:?}"
mkdir -p "$output" package
for linkage in static shared; do
  shared=OFF
  [[ "$linkage" == shared ]] && shared=ON
  cmake -S . -B "build-$linkage" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS="$shared" \
    -DLIBFLAGS_BUILD_TESTS=OFF
  cmake --build "build-$linkage" --parallel
  cmake --install "build-$linkage" --prefix "$PWD/package/$linkage"
done
cp LICENSE package/
cp RELEASE.md package/README.md
if [[ "$os" == windows ]]; then
  (cd package && 7z a "$output/libflags-$os-$arch.zip" .)
else
  (cd package && zip -r "$output/libflags-$os-$arch.zip" .)
fi
