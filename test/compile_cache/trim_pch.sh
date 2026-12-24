#!/usr/bin/env bash
# MSVC links an object compiled with a precompiled header only with the object
# made with that very header: made again, even from the same source, a header
# gets a new signature. Trimming the compile cache took a header for older than
# the objects compiled with it, as they are compiled after it, so it could
# remove the header and keep them. The next build made the header again, took
# the objects for up to date, and failed to link (LNK2011 and LNK1120), as did
# every build after it that used one of them.
# This builds trim/Build.xml with a cache of its own and trims that, through a
# build with a low HXCPP_CACHE_MB or by age, with the header dated before its
# objects. Every build must link and run, trimming must keep the cache near its
# limit, and with MSVC no object may be left without the header it was compiled
# with. Then it removes the header alone, as an older build tool's trim does:
# every object compiled with it has to be compiled again, once. GCC and clang
# objects do not need their header once compiled, so there only the builds and
# the size are checked.
# Usage: test/compile_cache/trim_pch.sh [extra build tool args, eg -DHXCPP_M64 or -Demscripten]
cd "$(dirname "$0")"
extra=("$@")
rm -rf bin/trim_pch
mkdir -p bin/trim_pch
cp trim/* bin/trim_pch/
cd bin/trim_pch
touch -t 201901010000 *
export HXCPP_COMPILE_CACHE="$PWD/cache"
unset HXCPP_CACHE_MB
failed=0

fail() {
  echo "::error::$1"
  failed=1
}

run() {
  if [ -f prog.js ]; then node prog.js
  else ./prog
  fi
}

# build <name> <value> [build tool args]: builds and runs a main.cpp of its own
build() {
  local name=$1 value=$2
  shift 2
  printf '#include <pre.h>\n\nint main() { return other() + libValue() - %s; }\n' "$value" > main.cpp
  # A source newer than its object is compiled again whatever its header
  touch -t 201901010000 main.cpp
  rm -f prog prog.exe prog.js
  if ! haxelib run hxcpp Build.xml "${extra[@]}" "$@" > "$name.log" 2>&1; then
    fail "the build $name failed"
    grep -a "error\|LNK" "$name.log" | head -5
    return 1
  fi
  run
  local code=$?
  if [ $code != $(( (3 - value) & 255 )) ]; then
    fail "the build $name's program gave $code"
    return 1
  fi
  echo "$name: built and ran"
}

# Whether the build <name> compiled <file>
compiled() { sed $'s/\x1b\\[[0-9;]*m//g' "$1.log" | grep -q " - $2 "; }

# The signatures of the headers that the MSVC objects in the files named need or are
signatures() { cat "$@" /dev/null 2> /dev/null | grep -a -o '__@@_PchSym_@00@[A-Za-z0-9_]*@[A-Za-z0-9_]*' | sort -u; }

# together <when>: no object in the cache may need a header that is not there
together() {
  [ -n "$msvc" ] || return
  local missing
  missing=$(comm -23 <(signatures cache/trim_test/??/*.obj) <(signatures cache/trim_test/pch*/pre.obj))
  if [ -n "$missing" ]; then fail "$1, objects are left without the header they were compiled with"
  else echo "$1, every object left has its header"; fi
}

# old_header: dates the header long before its objects, with no record of a
# build that used them, as when a build failed or its target uses others since
old_header() {
  rm -rf cache/.used
  touch -t 202001010000 cache/trim_test/pch*/*
}

build first 3 || exit 1
# Clang-cl makes an object with the header too, but its objects do not need it
msvc=
if [ -n "$(signatures cache/trim_test/pch*/pre.obj)" ]; then msvc=1; fi

# The objects and the filler take all of the 6 MB, and the header goes over it
limit=6
old_header
mkdir -p cache/filler/aa
head -c $((limit * 1024 * 1024)) /dev/zero > cache/filler/aa/filler.obj
touch -t 202101010000 cache/filler/aa/filler.obj
rm -f cache/.trimmed
build trimmed 3 -DHXCPP_CACHE_MB=$limit
together "after trimming to a size"
if [ -n "$msvc" ] && grep -q "Compiling group\|Creating" trimmed.log; then
  fail "trimming to a size removed what was used last"
fi
rm -f cache/filler/aa/filler.obj

old_header
haxelib run hxcpp cache days 1 "${extra[@]}" > days.log 2>&1 || fail "cache days failed"
together "after trimming by age"
build aged 3
if [ -n "$msvc" ] && grep -q "Compiling group\|Creating" aged.log; then
  fail "trimming by age removed a header whose objects are in use"
fi

# With the header and its objects the oldest, all but the newest 6 MB goes
old_header
touch -t 202001010001 cache/trim_test/??/*
mkdir -p cache/filler/aa
for i in 1 2 3 4 5 6 7 8 9; do head -c 1000000 /dev/zero > cache/filler/aa/filler$i.obj; done
haxelib run hxcpp cache resize $limit "${extra[@]}" > resize.log 2>&1 || fail "cache resize failed"
together "after trimming the oldest"
# One file may go over the limit
size=$(( $(find cache -type f -exec cat {} + | wc -c) / 1024 ))
largest=$(( $(find cache -type f -exec wc -c {} \; | sort -n | tail -1 | awk '{print $1}') / 1024 ))
if [ $size -gt $((limit * 1024 + largest)) ]; then fail "trimming to $limit MB left $size KB"
else echo "trimming to $limit MB left $size KB, the largest file $largest KB"; fi
rm -rf cache/filler

# The header alone removed: the build with another main.cpp makes it again and
# must compile other.cpp again, and the first main.cpp, which that build did
# not use, must be compiled again by the next
build again 3
touch -t 202001010001 cache/trim_test/??/*
rm -rf cache/trim_test/pch*
build other 2
if [ -n "$msvc" ] && ! compiled other other.cpp; then fail "other.cpp was not compiled with the header made again"; fi
build back 3
if [ -n "$msvc" ] && ! compiled back main.cpp; then fail "main.cpp was not compiled with the header made again"; fi
if compiled back other.cpp; then fail "other.cpp was compiled again, with its header as it was"; fi
build still 3
if grep -q "Compiling group\|Creating" still.log; then fail "a build with nothing changed compiled again"; fi
together "after the header was removed"
exit $failed
