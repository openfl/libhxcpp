#!/usr/bin/env bash
# The build tool reads file times to the second: Neko's stat gives whole
# seconds, and so does the runtime's on Windows. It took a source written in
# the same second as its object, after it, for an older one, so it compiled
# nothing, and the program printed the old value. A header a file depends on
# and a depend of its whole group were passed over the same way, and at the
# link, so was an object written after the program in the program's second.
# This builds same_second/Build.xml outside the compile cache. Its program
# prints a value from a depend of the group, one from a header and one from
# a source. In each case the objects and the program are dated as a build
# leaves them, and one input is written again with a new value 0.2 seconds
# after what was made from it, in that second: a source or header after its
# object, or an object after the program. The build after it must print the
# new value. Every build is followed by one with nothing changed, which must
# compile and link nothing, as before, where an object and the program share
# a second too.
# Usage: test/same_second/check.sh [extra build tool args, eg -DHXCPP_M64]
cd "$(dirname "$0")"
extra=("$@")
# An object in the cache is named by what it is compiled from
unset HXCPP_COMPILE_CACHE
rm -rf bin
mkdir -p bin
cd bin
failed=0
# Inputs are dated in the minute before this second, and objects in it
second=2020-01-01T12:00:00
before=2020-01-01T11:59:00

# write <folder> <group.h> <value.h> <value.cpp>: the sources, with the value
# each gives
write() {
  printf '#define GROUP %s\n' "$2" > "$1/group.h"
  printf '#define VALUE %s\n' "$3" > "$1/value.h"
  printf '#include "value.h"\nint header() { return VALUE; }\nint body() { return %s; }\n' "$4" > "$1/value.cpp"
}

# build <folder> <name>: builds there, with the log in <name>.log
build() {
  if ! (cd "$1" && haxelib run hxcpp Build.xml "${extra[@]}" > "$2.log" 2>&1); then
    echo "::error::$1: the $2 build failed"
    tail -20 "$1/$2.log"
    return 1
  fi
}

# expect <folder> <printed> <what>: the program must print that
expect() {
  local printed
  printed=$("$1/prog" | tr -d '\r')
  if [ "$printed" = "$2" ]; then
    echo "$1: $3: the program printed $2"
  else
    echo "::error::$1: $3: the program printed $printed, where it should print $2"
    failed=1
  fi
}

# The program's file, and its seconds
program() {
  if [ -f "$1/prog.exe" ]; then echo "$1/prog.exe"; else echo "$1/prog"; fi
}
seconds() {
  stat -c %Y "$1" 2>/dev/null || stat -f %m "$1"
}
objects() {
  find "$1/obj" -type f \( -name '*.obj' -o -name '*.o' \)
}

# again <folder>: a build with nothing changed must compile and link nothing
again() {
  local prog shared="" object
  prog=$(program "$1")
  for object in $(objects "$1"); do
    if [ "$(seconds "$object")" = "$(seconds "$prog")" ]; then
      shared=", where an object and the program share a second"
    fi
  done
  build "$1" again || { failed=1; return; }
  if grep -q "Compiling group\|Link:" "$1/again.log"; then
    echo "::error::$1: a build with nothing changed did this$shared:"
    grep "Compiling group\|Link:\| - " "$1/again.log"
    failed=1
  else
    echo "$1: a build with nothing changed did nothing$shared"
  fi
}

# fresh <folder>: the sources with every value 1, built
fresh() {
  mkdir "$1"
  cp ../Build.xml "$1/"
  cat > "$1/main.cpp" <<'EOF'
#include <stdio.h>
#include "group.h"
int header();
int body();
int main() { printf("%d %d %d\n", GROUP, header(), body()); return 0; }
EOF
  write "$1" 1 1 1
  build "$1" first || exit 1
  expect "$1" "1 1 1" "first build"
  again "$1"
}

# built <folder>: the inputs dated before the second, the objects in it and
# the program a second later, as a build leaves them
built() {
  touch -d "$before" "$1"/*.h "$1"/*.cpp
  objects "$1" | while read -r object; do touch -d "$second.1" "$object"; done
  touch -d "${second%:00}:02" "$(program "$1")"
}

# A source written again in its object's second
fresh source
built source
write source 1 1 2
touch -d "$before" source/*.h
touch -d "$second.3" source/value.cpp
build source second || exit 1
expect source "1 1 2" "value.cpp written in its object's second"
again source

# A header the file depends on
fresh header
built header
write header 1 2 1
touch -d "$before" header/group.h header/value.cpp
touch -d "$second.3" header/value.h
build header second || exit 1
expect header "1 2 1" "value.h written in value.cpp's object's second"
again header

# A depend of the whole group
fresh group
built group
write group 2 1 1
touch -d "$before" group/value.h group/value.cpp
touch -d "$second.3" group/group.h
build group second || exit 1
expect group "2 1 1" "group.h written in the objects' second"
again group

# At the link: value.cpp's object compiled again with a new value, after the
# program was linked in the same second. The program and its record of the
# link are kept from the first build, and the objects of the second
fresh link
prog=$(program link)
cp -p "$prog" link/first-prog
cp -p "$prog.hash" link/first-hash
built link
write link 1 1 2
touch -d "$before" link/*.h
touch -d "${second%:00}:01" link/value.cpp
build link second || exit 1
expect link "1 1 2" "value.cpp written after its object"
cp -p link/first-prog "$prog"
cp -p link/first-hash "$prog.hash"
touch -d "$before" link/*.h link/*.cpp
objects link | while read -r object; do touch -d "$second.1" "$object"; done
touch -d "$second.2" "$prog"
touch -d "$second.4" "$(objects link | grep 'value\.o')"
build link third || exit 1
expect link "1 1 2" "value.cpp's object written in the program's second, after it"
again link

exit $failed
