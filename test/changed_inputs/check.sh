#!/usr/bin/env bash
# The build tool compared an object only with its source and with the headers a
# depend named, and only by date. So a build kept the old object, and said
# nothing, after a change to another header, to a compiler flag or to a source
# whose new copy had an older date, and linked one that a stopped build had
# left cut short, or failed to. Each object keeps a record now of what it was
# compiled from, the headers as the compiler names them.
# This builds changed_inputs/Build.xml outside the compile cache, makes one
# change at a time, and checks what the program prints, which files the build
# compiled, and that it says why. Changes that do not matter, as a new date on
# the same header, must compile nothing.
# Usage: test/changed_inputs/check.sh [extra build tool args, eg -DHXCPP_M64]
cd "$(dirname "$0")"
extra=("$@")
# An object in the cache is named by what it is compiled from
unset HXCPP_COMPILE_CACHE
rm -rf bin
mkdir -p "bin/with space"
cd bin
failed=0
cp ../Build.xml .

fail() {
  echo "::error::$1"
  failed=1
}

# expect <what> <printed> <files> <reason> [args]: builds, and the program must
# print <printed>, the build compile <files>, in order of name, and say <reason>
expect() {
  local what="$1" printed="$2" files="$3" reason="$4" got compiled
  shift 4
  if ! haxelib run hxcpp Build.xml "${extra[@]}" "$@" > build.log 2>&1; then
    fail "$what: the build failed"
    tail -20 build.log
    return
  fi
  # Without the colors
  sed $'s/\x1b\\[[0-9;]*m//g' build.log > plain.log
  got=$(./prog | tr -d '\r')
  compiled=$(sed -n 's/^ \[[ 0-9]*\/[0-9]*\] - \([a-z_]*\)\.cpp.*/\1/p' plain.log | sort | tr '\n' ' ')
  compiled=${compiled% }
  if [ "$got" != "$printed" ]; then
    fail "$what: the program printed '$got', where it should print '$printed'"
  elif [ "$compiled" != "$files" ]; then
    fail "$what: the build compiled '$compiled', where it should compile '$files'"
  elif [ -n "$reason" ] && ! grep -qF "$reason" plain.log; then
    fail "$what: the build does not say '$reason':"
    grep " again: " plain.log
  elif [ -z "$reason" ] && grep -q " again: " plain.log; then
    fail "$what: the build gives a reason it should not:"
    grep " again: " plain.log
  else
    echo "$what: printed '$got', compiled '$compiled'"
  fi
}

cat > main.cpp <<'EOT'
#include <stdio.h>
#include "listed.h"
int value();
int other();
int pre_one();
int pre_two();
int main() { printf("%d %d %d %d %d\n", LISTED, value(), other(), pre_one(), pre_two()); return 0; }
EOT
printf '#define LISTED 1\n' > listed.h
printf '#include "outer.h"\n#ifndef FLAG\n#define FLAG 0\n#endif\nint value() { return INNER + FLAG; }\n' > value.cpp
printf '#include "the inner.h"\n' > outer.h
printf '#define INNER 1\n' > "with space/the inner.h"
printf 'int other() { return 1; }\n' > other.cpp
printf '#include "pre_inner.h"\n' > pre.h
printf '#define PRE 1\n' > pre_inner.h
printf '#include "pre.h"\nint pre_one() { return PRE; }\n' > pre_one.cpp
printf '#include "pre.h"\nint pre_two() { return PRE; }\n' > pre_two.cpp

expect "first build" "1 1 1 1 1" "main other pre_one pre_two value" ""
expect "nothing changed" "1 1 1 1 1" "" ""

# No depend names it, value.cpp includes it through outer.h, and it has a space
printf '#define INNER 2\n' > "with space/the inner.h"
expect "a header no depend names" "1 2 1 1 1" "value" "Compiling 1 file again: with space/the inner.h changed"

# The group depends on it, and only main.cpp includes it
printf '#define LISTED 2\n' > listed.h
expect "a header its group depends on" "2 2 1 1 1" "main" "listed.h changed"

printf '#define PRE 2\n' > pre_inner.h
expect "a header in the precompiled one" "2 2 1 2 2" "pre_one pre_two" "Compiling 2 files again: "

expect "a flag added" "2 7 1 2 2" "main other value" "the compiler flags changed: -DFLAG=5 was added" -DWANT_FLAG
expect "the same flags" "2 7 1 2 2" "" "" -DWANT_FLAG
expect "a flag removed" "2 2 1 2 2" "main other value" "the compiler flags changed: -DFLAG=5 was removed"

printf 'int other() { return 3; }\n' > other.cpp
touch -d 2001-01-01T00:00:00 other.cpp
expect "a source with an older date" "2 2 3 2 2" "other" ""

# The program dated ahead of what is compiled next, as when the clock is set
# back: it was not linked again
program=prog
[ ! -f prog.exe ] || program=prog.exe
touch -t 203001010000 "$program"
echo 'int other() { return 5; }' > other.cpp
expect "a program dated ahead" "2 2 5 2 2" "other" ""
echo 'int other() { return 3; }' > other.cpp
expect "and put back" "2 2 3 2 2" "other" ""

touch listed.h value.cpp
expect "the same content with a new date" "2 2 3 2 2" "" ""

# As a build that is stopped leaves them: the object cut short, and its record
# as it is until the object is done
object=$(find obj -name '*_other.*' ! -name '*.in')
head -c 20 "$object" > cut
cp cut "$object"
expect "an object cut short" "2 2 3 2 2" "other" "their objects are not as they were compiled"
printf '1 unfinished' > "$object.in"
expect "an object not finished" "2 2 3 2 2" "other" "the last build stopped before they were compiled"
rm "$object.in"
expect "an object with no record" "2 2 3 2 2" "other" "there is no record of what they were compiled from"

expect "nothing changed since" "2 2 3 2 2" "" ""

# A source that does not compile leaves no object, and is compiled when it does
printf 'int other() { return 4 }\n' > other.cpp
if haxelib run hxcpp Build.xml "${extra[@]}" > build.log 2>&1; then
  fail "a source with an error: the build should have failed"
fi
printf 'int other() { return 4; }\n' > other.cpp
expect "the error put right" "2 2 4 2 2" "other" ""

exit $failed
