#!/bin/sh
# Copy the overlay (sdk/) into the SDK checkout on choso (C:\Users\cobanov\levye\sdk).
set -e
cd "$(dirname "$0")/.."
cd sdk
find . -type f | while read -r f; do
  scp -q "$f" "choso:levye/sdk/${f#./}"
  echo "-> ${f#./}"
done
