#!/usr/bin/env bash
# HaxeFoundation/hxcpp#1469: trimming the compile cache, to HXCPP_CACHE_MB or
# by age, took an entry's use from its access and change times. Reusing an
# entry changes neither: an object up to date in the cache is linked from
# there, and Windows does not update access times. So entries every build
# reused looked as old as when they were compiled, and went first.
# This builds trim/Build.xml with a cache of its own, edits main.cpp and builds
# again, which reuses the rest in place, then dates every entry back to 2000,
# as if compiled long ago and never read since. Trimming to one day must keep
# all the last build used, so that build does nothing again, and remove the
# first main.cpp's object, which nothing has used since.
# Trimming also deleted each folder it found empty, and a build makes the
# folder of an object before the compiler writes in it, so a build that shared
# the cache failed to write there (C1083). So the trim a build does, and one by
# age, must leave empty folders, and trimming to a size must leave an object
# another build is making, under a name of its own, but not one left behind
# long ago. Clearing the cache must still remove the folders.
# Usage: test/compile_cache/trim.sh [extra build tool args, eg -DHXCPP_M64]
cd "$(dirname "$0")"
extra=("$@")
rm -rf bin/trim
mkdir -p bin/trim
cp trim/* bin/trim/
cd bin/trim
export HXCPP_COMPILE_CACHE="$PWD/cache"

# build <name> <value>: builds with a main.cpp of its own
build() {
  printf '#include <pre.h>\n\nint main() { return other() + libValue() - %s; }\n' "$2" > main.cpp
  if ! haxelib run hxcpp Build.xml "${extra[@]}" > "$1.log" 2>&1; then
    echo "::error::the build $1 failed"
    tail -20 "$1.log"
    exit 1
  fi
}

build first 1
build second 2
# trim_old <path>...: dates the files in the paths back to 2000 and trims to one
# day. Something else can read a file between the two, as macOS did in CI, and
# then it counts as used and is rightly kept, so this goes again when one left
# was read. One kept with its old dates is left for the checks to find
trim_old() {
  local try
  for try in 1 2 3 4 5; do
    # The records of what each build used keep their dates
    find "$@" -path cache/.used -prune -o -type f -exec touch -t 200001010000 {} +
    haxelib run hxcpp cache days 1 "${extra[@]}" > trim.log 2>&1 || { echo "::error::trimming failed"; cat trim.log; exit 1; }
    grep "Cache:" trim.log
    if [ -z "$(find "$@" -path cache/.used -prune -o -type f -newerat 2001-01-01 -print)" ]; then return; fi
    echo "something read a file dated back before the trim, so trimming again"
    sleep 1
  done
}
trim_old cache

failed=0
build again 2
if grep -q "Compiling group\|Creating\|Link:" again.log; then
  echo "::error::trimming removed what the last build used, so building it again did this:"
  grep "Compiling group\|Creating\|Link:" again.log
  failed=1
else
  echo "trimming kept what the last build used"
fi
build old 1
if grep -q "Compiling group" old.log; then
  echo "trimming removed the first main.cpp's object"
else
  echo "::error::trimming kept the first main.cpp's object, which nothing has used since"
  failed=1
fi

# expect <kept or removed> <path> <what trimmed>: checks an entry of the cache
expect() {
  local found=removed
  if [ -e "cache/$2" ]; then found=kept; fi
  if [ "$found" == "$1" ]; then
    echo "$3 $found $2"
  else
    echo "::error::$3 $found $2"
    failed=1
  fi
}

# cache_job <args>: runs a cache command
cache_job() {
  haxelib run hxcpp cache "$@" "${extra[@]}" > trim.log 2>&1 || { echo "::error::cache $* failed"; cat trim.log; exit 1; }
}

# Folders other builds have just made, and one whose only file is old. Without
# the time of the last trim, the build trims the cache first
mkdir -p cache/shared/61 cache/shared/aa cache/shared/pch01234567.tmp-01234567-0 cache/started
echo object > cache/shared/aa/new.obj
rm -f cache/.trimmed
build shared 1
for path in shared/61 shared/aa/new.obj shared/pch01234567.tmp-01234567-0 started; do
  expect kept $path "the build's trim"
done
mkdir -p cache/shared/61 cache/shared/pch01234567.tmp-01234567-0 cache/started cache/old/62
echo object > cache/old/62/old.obj
trim_old cache/old
expect removed old/62/old.obj "trimming by age"
for path in shared/61 shared/pch01234567.tmp-01234567-0 started old/62; do
  expect kept $path "trimming by age"
done

# Everything but the newest file, which is over the size, has to go
echo object > cache/shared/aa/made.tmp-01234567-0.obj
echo header > cache/shared/pch01234567.tmp-01234567-0/pre.pch
echo object > cache/shared/aa/left.tmp-01234567-1.obj
touch -t 200001010000 cache/shared/aa/left.tmp-01234567-1.obj
sleep 2
head -c 2000000 /dev/zero > cache/shared/aa/big.obj
# Something else can read what was left behind, as macOS did in CI: only the time
# it was written tells its age
touch -a cache/shared/aa/left.tmp-01234567-1.obj
cache_job resize 1
for path in aa/big.obj aa/made.tmp-01234567-0.obj pch01234567.tmp-01234567-0/pre.pch; do
  expect kept shared/$path "trimming to a size"
done
for path in aa/new.obj aa/left.tmp-01234567-1.obj; do
  expect removed shared/$path "trimming to a size"
done

cache_job clear
for path in shared started old trim_test; do
  expect removed $path "clearing"
done
exit $failed
