#!/bin/bash
# Checks what `Release stamp` writes, in a copy of the files it reads and writes.
# Usage, from anywhere: bash test/release_stamp/check.sh
set -u

ROOT=$(cd "$(dirname "$0")/../.." && pwd)
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
failures=0

check() {
   if [ "$2" = "$3" ]; then
      echo "ok   $1"
   else
      echo "FAIL $1"
      echo "       got:      $2"
      echo "       expected: $3"
      failures=$((failures + 1))
   fi
}

# The checkout itself. haxelib dev and haxelib git install a commit as it is,
# with no release in between, so the defines extraParams.hxml gives a build
# have to be the version haxelib.json gives in every commit
version=$(sed -n 's/.*"version": *"\([^"]*\)".*/\1/p' "$ROOT/haxelib.json")
here=$(tr -d '\r' < "$ROOT/extraParams.hxml")
for name in libhxcpp hxcpp; do
   check "the checkout's extraParams defines $name as haxelib.json's $version" \
      "$(printf '%s\n' "$here" | grep "Compiler.define(\"$name\",")" "--macro haxe.macro.Compiler.define(\"$name\",\"$version\")"
done

# A release commit of 6.0.1: the version in haxelib.json, in extraParams.hxml
# and in the top heading of Changes.md
sed 's/"version": "[^"]*"/"version": "6.0.1"/' "$ROOT/haxelib.json" > "$WORK/haxelib.json"
printf 'libhxcpp 6.0.1\n------------------------------------------------------------\n\n* A change\n' > "$WORK/Changes.md"
sed 's/,"[^"]*")/,"6.0.1")/' "$ROOT/extraParams.hxml" > "$WORK/extraParams.hxml"
cp "$WORK/extraParams.hxml" "$WORK/commit.hxml"
mkdir -p "$WORK/include"

out=$(cd "$WORK" && haxe -p "$ROOT/tools/release" --run Release stamp 2>&1)
check "stamp succeeds" "$?" "0"
check "stamp reports the version" "$(printf '%s\n' "$out" | tr -d '\r' | head -1)" "version=6.0.1"
check "HxcppVersion.h names the version" "$(grep -c '"6.0.1"' "$WORK/include/HxcppVersion.h")" "2"
# The package gets the commit's extraParams.hxml, so the tag and the package agree
check "stamp leaves extraParams.hxml as the commit has it" "$(cmp -s "$WORK/commit.hxml" "$WORK/extraParams.hxml" && echo same)" "same"

# A release commit that left extraParams.hxml behind, in either line or both,
# or lost a line: the release stops and says which line it needs
refused() {
   out=$(cd "$WORK" && haxe -p "$ROOT/tools/release" --run Release check 2>&1)
   check "check stops on $1" "$?" "1"
   check "and names the line $2 needs" \
      "$(printf '%s\n' "$out" | grep -cF -- "--macro haxe.macro.Compiler.define(\"$2\",\"6.0.1\")")" "1"
}
sed 's/"libhxcpp","6.0.1"/"libhxcpp","6.0.0"/' "$WORK/commit.hxml" > "$WORK/extraParams.hxml"
refused "a libhxcpp define of another version" libhxcpp
sed 's/"hxcpp","6.0.1"/"hxcpp","6.0.0"/' "$WORK/commit.hxml" > "$WORK/extraParams.hxml"
refused "an hxcpp define of another version" hxcpp
sed 's/,"6.0.1")/,"6.0.10")/' "$WORK/commit.hxml" > "$WORK/extraParams.hxml"
refused "a version that only starts the same" libhxcpp
grep -v '"hxcpp",' "$WORK/commit.hxml" > "$WORK/extraParams.hxml"
refused "a missing hxcpp define" hxcpp
{ cat "$WORK/commit.hxml"; echo '--macro haxe.macro.Compiler.define("hxcpp","6.0.0")'; } > "$WORK/extraParams.hxml"
refused "a second hxcpp define, which would be the one a build keeps" hxcpp

cp "$WORK/commit.hxml" "$WORK/extraParams.hxml"
(cd "$WORK" && haxe -p "$ROOT/tools/release" --run Release check > /dev/null 2>&1)
check "check passes once extraParams.hxml is the commit's again" "$?" "0"

exit $failures
