#!/bin/bash
set -euo pipefail
umask 077
app="$1"
owner="$2"
mode="${3:-auto}"
case "$app" in /Applications/keyflip.app|/Applications/KeyFlip.app) ;; *) exit 0 ;; esac
[[ "$owner" =~ ^[0-9]+$ && ! -L "$app" ]] || exit 1
[[ "$(/bin/ps -p "$owner" -o comm=)" == "$app/Contents/MacOS/keyflip" ]] || exit 1

state="$HOME/Library/Caches/local.keyflip.mac"
mkdir -p "$state"
# The GUI owns one recurring timer; the file keeps relaunches from retrying all day.
stamp="$state/last-update-check"
now=$(/bin/date +%s)
last=$(/usr/bin/stat -f '%m' "$stamp" 2>/dev/null || echo 0)
[[ "$mode" == manual || $((now-last)) -ge 86400 ]] || exit 0
lock="$state/update.lock"
if ! mkdir "$lock" 2>/dev/null; then
  made=$(/usr/bin/stat -f '%m' "$lock" 2>/dev/null || echo "$now")
  (( now-made > 900 )) && rmdir "$lock" 2>/dev/null && mkdir "$lock" 2>/dev/null || exit 0
fi
touch "$stamp"
work=$(mktemp -d "$state/update.XXXXXXXX")
release='https://github.com/brlk33/keyflip/releases'
mounted=0
stage=
backup=
finished=0
cleanup() {
  if [[ -n "$backup" && -d "$backup" && "$finished" == 0 ]]; then
    [[ ! -e "$app" ]] || mv "$app" "$stage/rejected.app"
    if mv "$backup" "$app"; then /usr/bin/open -gj "$app" || true; fi
  fi
  if [[ "$mounted" == 1 ]]; then /usr/bin/hdiutil detach "$work/image" -quiet || true; fi
  [[ -z "$stage" || -d "$backup" ]] || rm -rf "$stage"
  rm -rf "$work"
  rmdir "$lock" || true
}
trap cleanup EXIT
download() {
  /usr/bin/curl --fail --silent --show-error --location --max-redirs 5 --connect-timeout 8 --max-time 60 \
    --proto '=https' --proto-redir '=https' --max-filesize "$3" --output "$2" "$1"
  [[ $(/usr/bin/stat -f '%z' "$2") -le "$3" ]]
}
download "$release/latest/download/update-v1.txt" "$work/meta" 512
download "$release/latest/download/update-v1.sig" "$work/signature" 256
[[ $(/usr/bin/stat -f '%z' "$work/signature") == 256 ]]
/usr/bin/openssl dgst -sha256 -verify "$app/Contents/Resources/keyflip-updates.pem" \
  -signature "$work/signature" "$work/meta" >/dev/null
{
  IFS= read -r version
  IFS= read -r mac
  IFS= read -r windows
  ! IFS= read -r extra && [[ -z "$extra" ]]
} < "$work/meta"
version_re='^([0-9]{1,6})\.([0-9]{1,6})\.([0-9]{1,6})$'
hex='^[0-9a-f]{64}$'
[[ "$mac" =~ $hex && "$windows" =~ $hex ]]
version_number() {
  [[ "$1" =~ $version_re ]] || return 1
  echo $((10#${BASH_REMATCH[1]}*1000000000000+10#${BASH_REMATCH[2]}*1000000+10#${BASH_REMATCH[3]}))
}
current=$(/usr/libexec/PlistBuddy -c 'Print CFBundleShortVersionString' "$app/Contents/Info.plist")
next_num=$(version_number "$version")
old_num=$(version_number "$current")
(( next_num > old_num )) || exit 0
download "$release/download/v$version/keyflip.dmg" "$work/update.dmg" 26214400
actual=$(/usr/bin/shasum -a 256 "$work/update.dmg")
[[ "${actual%% *}" == "$mac" ]]
mkdir "$work/image"
/usr/bin/hdiutil attach "$work/update.dmg" -nobrowse -readonly -mountpoint "$work/image" -quiet
mounted=1
stage=$(mktemp -d "/Applications/.keyflip-update.XXXXXXXX")
fresh="$stage/new.app"
/usr/bin/ditto "$work/image/KeyFlip.app" "$fresh"
validate() {
  /usr/bin/codesign --verify --strict "$fresh"
  [[ "$(/usr/libexec/PlistBuddy -c 'Print CFBundleIdentifier' "$fresh/Contents/Info.plist")" == local.keyflip.mac ]]
  [[ "$(/usr/libexec/PlistBuddy -c 'Print CFBundleShortVersionString' "$fresh/Contents/Info.plist")" == "$version" ]]
  "$fresh/Contents/MacOS/keyflip" --self-test
}
validate
# Never replace a signed install with a different identity. The explicitly
# created per-Mac KeyFlip identity can re-sign a vendor-verified release.
old_req=$(/usr/bin/codesign -dr - "$app" 2>&1 | /usr/bin/sed -n 's/^designated => //p')
[[ -n "$old_req" ]]
signature=$(/usr/bin/codesign -dv "$app" 2>&1)
if [[ "$signature" != *"Signature=adhoc"* ]] &&
   ! /usr/bin/codesign --verify --strict -R "=$old_req" "$fresh" 2>/dev/null; then
  local_id=$(/usr/bin/security find-identity -p codesigning "$HOME/Library/Keychains/login.keychain-db" |
    /usr/bin/awk '/"KeyFlip Local Code Signing"$/ { print $2; exit }')
  [[ "$local_id" =~ ^[0-9A-Fa-f]{40}$ ]]
  lower=$(printf %s "$local_id" | tr '[:upper:]' '[:lower:]')
  req='identifier "local.keyflip.mac" and certificate leaf = H"'${lower}'"'
  [[ "$old_req" == "$req" ]]
  /usr/bin/codesign --force --timestamp=none --keychain "$HOME/Library/Keychains/login.keychain-db" \
    --sign "$local_id" -r "=designated => $req" "$fresh"
  validate
  /usr/bin/codesign --verify --strict -R "=$old_req" "$fresh"
fi
# Re-check the installed app and its exact PID after slow IO.
[[ "$(/usr/libexec/PlistBuddy -c 'Print CFBundleShortVersionString' "$app/Contents/Info.plist")" == "$current" ]]
[[ "$(/bin/ps -p "$owner" -o comm=)" == "$app/Contents/MacOS/keyflip" ]]
kill -TERM "$owner"
for n in {1..25}; do
  kill -0 "$owner" 2>/dev/null || break
  /bin/sleep .2
done
if kill -0 "$owner" 2>/dev/null; then exit 1; fi
backup="$stage/previous.app"
mv "$app" "$backup"
mv "$fresh" "$app"
/usr/bin/open -gj "$app"
for n in {1..25}; do
  if /usr/bin/pgrep -f "^$app/Contents/MacOS/keyflip$" >/dev/null; then
    finished=1
    rm -rf "$backup"
    exit 0
  fi
  /bin/sleep .2
done
exit 1
