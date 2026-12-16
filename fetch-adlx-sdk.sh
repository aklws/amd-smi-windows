#!/usr/bin/env bash
# Fetch AMD's ADLX SDK into vendor/ADLX (one-time).
# AMD's SDK license covers distributing your object code, not the SDK itself,
# so it is not committed to this repository.
set -euo pipefail
cd "$(dirname "$0")"

if [ -d vendor/ADLX/SDK ]; then
    echo "vendor/ADLX already present, skipping clone."
    exit 0
fi

mkdir -p vendor
git clone --depth 1 https://github.com/GPUOpen-LibrariesAndSDKs/ADLX vendor/ADLX
echo "ADLX SDK cloned into vendor/ADLX"