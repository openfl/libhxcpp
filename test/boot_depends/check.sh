#!/usr/bin/env bash
# An override added to a class of a program built with -D dll_export ran the
# method it overrides once the program was built again in place, or from the
# compile cache into an empty folder. Under dll_export every generated class
# is dllexport, so MSVC compiles a class's vftable into every object that
# includes its header, __boot__.obj among them. Haxe lists as depends of
# __boot__.cpp only the headers of the enums it boots, though it includes
# every type's header, so the build tool kept that object, and the cache
# served it again, with the class's old vftable. Under -D scriptable every
# method is virtual, so the override left the table's size as it was, and the
# linker took the first copy it met: the stale one, as Kid's objects come
# after __boot__.obj in the link.
# This builds Main, which calls who() through a Base on the Kid that Maker
# makes, then adds an override of who() to Kid and builds again: in place
# without a cache, and from a cache of its own into an empty folder. Each
# build must print what Kid's who() returns, and the second must compile
# __boot__.cpp again, as compilers that keep a vftable in one object print
# the right name either way.
# Usage: test/boot_depends/check.sh [extra haxe args, eg -D HXCPP_M64]
cd "$(dirname "$0")"
extra=("$@")
rm -rf bin
mkdir bin
failed=0

run() {
  if [ -f out/Main.exe ]; then out/Main.exe
  else out/Main
  fi
}

# build <name> <who>: builds Main in the current folder and checks that it
# prints who=<who>
build() {
  if ! haxe -cp src -m Main --cpp out -D scriptable -D dll_export=exports.info "${extra[@]}" > "$1.log" 2>&1; then
    echo "::error::the $1 build failed"
    tail -20 "$1.log"
    return 1
  fi
  local printed
  printed=$(run | tr -d '\r')
  if [ "$printed" != "who=$2" ]; then
    echo "::error::the $1 build printed \"$printed\", not who=$2"
    return 1
  fi
  echo "the $1 build printed who=$2"
}

# booted <name>: checks that the build compiled __boot__.cpp
booted() {
  if grep -qF __boot__.cpp "$1.log"; then
    echo "the $1 build compiled __boot__.cpp again"
  else
    echo "::error::the $1 build did not compile __boot__.cpp after Kid.h changed"
    return 1
  fi
}

# start <folder>: a folder of its own with Kid as it was
start() {
  mkdir "bin/$1"
  cp -r src "bin/$1/"
  cd "bin/$1"
}

unset HXCPP_COMPILE_CACHE
start in_place
build first base || exit 1
# The build tool reads dates to the second, and compiles again only an object
# older than its source or a depend
sleep 1
cp ../../changed/Kid.hx src/
build in_place kid || failed=1
booted in_place || failed=1
cd ../..

export HXCPP_COMPILE_CACHE="$PWD/bin/cache"
start cached
build cached_first base || exit 1
cp ../../changed/Kid.hx src/
rm -rf out
build cached_empty kid || failed=1
booted cached_empty || failed=1
exit $failed
