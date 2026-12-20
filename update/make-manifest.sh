#!/bin/bash
set -euo pipefail
[[ $# == 3 && "$1" =~ ^[0-9]{1,6}\.[0-9]{1,6}\.[0-9]{1,6}$ ]]
cd "$2"
key="$3"
mac=$(/usr/bin/shasum -a 256 keyflip.dmg)
win=$(/usr/bin/shasum -a 256 keyflip-setup.exe)
printf '%s\n%s\n%s\n' "$1" "${mac%% *}" "${win%% *}" > update-v1.txt
/usr/bin/openssl dgst -sha256 -sign "$key" -out update-v1.sig update-v1.txt
