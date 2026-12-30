
libhxcpp 6.2.3 (unreleased)
------------------------------------------------------------

* Fixed a switch on a Dynamic in a cppia script taking the case of a number for a value that is no number: case 1 took "1" and true, case 0 took false, a case of a String took false, as "" and any text that does not begin with a number read as 0, and case 2.5 took "2.5", interpreted and under the JIT. The cases were compared with Dynamic's own ==, which reads both sides as numbers when either is one. They are compared now as compiled code compares them, and as the == of a script does: a case that is a String with the value as text, any other by kind and value. An Int64 in a Dynamic takes the case of the number it holds, as it did and as == has it, where compiled code takes none. Under the JIT, a toString of the value's own that threw, called for a case that is a String or wherever a Dynamic becomes a String, unwound through jitted code, which has no way to be unwound: it is caught and thrown again where the script can catch it
* Fixed the cppia JIT giving a wrong value where a script takes an enum value it holds in a Dynamic for a String, Float, Int or Bool: 2.5 * (Red : Dynamic) gave a wrong number, var s:String = (Red : Dynamic) gave no text or ended the program, and so did a function whose return value is added to a String, as in log += f(1) where f returns such an enum value. The JIT wrote the value only where an object was wanted. It gives the enum's text now, or 0 for a number, as the interpreter and compiled code do
* Fixed the cppia JIT adding 1 or 0 for a Bool that += adds to a field of a Dynamic: with o.text = "s", o.text += b gave s1 where the interpreter and compiled code give strue
* Fixed a cppia script assigning to an item of an Array<Dynamic> with an operator, as a[i] *= 2, where the item is null or past the end: the JIT threw "Null Object Reference", where the interpreter took the null, and &=, |=, ^=, <<= and >>= read through the null in both. A null counts as 0 there now, as in compiled code
* Fixed the cppia JIT failing to compile a script with a throw where a value is wanted, as in switch (throw e) or an enum constructor's argument: the whole script then did not run, with "Bad move target" or a crash. Haxe also writes one for a field of a null it can see, as (null : Dynamic).a
* Fixed the cppia JIT giving 1 or 0 for the value of an assignment of a Bool where a Dynamic takes it, as in d = shown = true, where a Dynamic d held 1, Std.isOfType(d, Bool) was false and its text was 1. An assignment of an Int, a Float or a String was right, and so was the interpreter. A Bool that Haxe knows as one, taken for a String through a Dynamic, as in var s:String = (a > b : Dynamic), gave 1 or 0 interpreted, true or false under the JIT, and null there for a compare. It gives true or false in both now, as a Bool in a Dynamic does. Compiled code still gives 1 or 0 for it
* Fixed a cppia script giving a text for a null and a number: with counts a Dynamic that has no apples yet, counts.apples += 1 made it null1, and so did none + 1, 1 + none and list[0] += 1 for a null in a Dynamic. Where Haxe knows one side to be an Int or a Float, compiled code counts anything but a String on the other as a number, 1 for true and 0 for null or an object, and so does cppia now. Only the JIT did, and only for some fields found by name. Two Dynamics still give the text, as in compiled code
* Fixed a cppia script losing what it assigns to a Float local, interpreted, where the value comes to what the local held before and has assigned something else to it on the way: after var x = 1.0; x = (x += 1) - 1 the local held 2, and seed = (seed = seed * 31) % 10 could keep the product. The assignment was left out when it did not change the value from before. This came with 6.0.0, and the JIT was right
* Fixed a cppia script's safe cast of null to a class, an enum or an array throwing "Invalid Cast", interpreted and under the JIT: cast(null, Sprite) gives null, as in compiled code. A null still fits no interface there, also as in compiled code
* Fixed two enum values being compared by other rules than the values that they hold: Held(0) and Held(null) for a Held(v:Dynamic) read through a null and ended the program, and Held(0) was equal to Held("true") and Held([1]). An argument is the same where == holds for the two, in ==, Type.enumEq, indexOf and all that compares enum values
* Fixed a haxe.ds.WeakMap with a value under a null key ending the program at the next collection: map.set(null, value) stored it, and get and exists found it, but the collector asked whether the key was still alive at address 0. A null key is no object that can die, so its value stays until it is removed or the map goes, as in an ObjectMap
* Fixed a cppia script reading an array out of another array, a Dynamic or a type parameter as an array of another kind than it is: with an Array<Array<Int>> cast to Array<Array<Dynamic>>, a loop over the rows and what they hold found nothing, and with an Array<Array<Dynamic>> cast to Array<Array<Int>> the numbers were wrong. Haxe writes no cast there, and generated C++ converts the array as it stores it in a variable of the other type. A script does so too now, where it stores such an array, gives it to a function, returns it or uses it: an Array<Dynamic> is a view of the same elements, and any other kind holds them converted. Where the kind is known nothing is checked.
* Fixed a cppia script reading and writing past the storage of an array it gives a type the array does not have, as var floats:Array<Float> = untyped bytes does: Haxe checks nothing there, and the runtime took the script's word for what an element is, so with 4 bytes floats[2] read and wrote 8 bytes from the 16th on, though 2 is below the length. An Int read as an object crashed. Such an array is converted where the script takes it now, as the note above says. Interpreted and under the JIT, every use of an array also compares the array's own type with the one the script gives it, and throws "Invalid Cast" where they still differ, or where the object is no array: reads and writes of an element, length, the methods, and the functions haxe.io.Bytes reads and writes its array with. Between an array of a type and an Array<Dynamic> Haxe converts, which works as before. A blit converts the array it copies from under the JIT too, as it did interpreted. In a loop that does little else the check costs up to 0.5 ns an access under the JIT, where an 8 by 8 matrix product takes 16% longer. Interpreted, a loop that reads the length each turn takes about 1 ns longer a turn, and nothing else stood out
* Fixed the cppia JIT crashing where a script reads an element of an Array<haxe.Int64> that belongs to the host, which it took for an array of objects. Its elements, length, join, toString, reverse and resize work now, interpreted and under the JIT. The other methods and writes, most of which crashed or stored an object's address as the number, throw "Invalid Cast"

libhxcpp 6.2.2
------------------------------------------------------------

* Fixed a build keeping objects made from what has since changed, which only a clean put right: outside the compile cache, the build tool compared an object with its source and the headers that depends name, by date. A change to any other header, to a compiler flag or define in a build file, or to the compiler, and a source replaced by one with an older date, compiled nothing and said nothing, and the program ran the old code, crashed where a class had changed, or failed to link. A build stopped while it compiled or linked could leave an object or a program cut short that the next one took for finished. Each object keeps a record beside it now, as its name with .in added, of the command, the compiler and every file it was compiled from, the headers as the compiler names them, and is compiled again when any of them differs. The build says why, as in "Compiling 34 files again: include/ui/Window.h changed". Files are compared by what they hold, so a new date alone, as a branch switched and back gives, compiles nothing. A header that a group depends on has only the files that include it compiled again, where it had the whole group. A program is linked again when an object was compiled from something else, or a library has another date or size, where only a newer file counted, so a library replaced by an older version, or a clock set back, no longer leaves the old program. The first build with this version compiles objects made by an earlier one again, once. With the compile cache, objects are named by their source, flags, compiler and depends, as before

libhxcpp 6.2.1
------------------------------------------------------------

* Fixed the incremental collector (HXCPP_GC_INCREMENTAL) following a pointer to an object freed 17 collections before, which stopped a program whose heap grew quickly, as a game's does while it loads. A dead object's start bit is cleared by a sweep before its mark id comes round again after 16 collections, but the sweep went through a share of the blocks there were at each collection, so on a heap that nearly doubled meanwhile it took more than 16 to come back to a block. A stale value on a stack that pointed at such an object then passed for a reference to a live one. Each block has a turn of its own now, every 12 collections
* Fixed a heap census with the incremental collector (HXCPP_GC_INCREMENTAL) finishing a cycle that was part done, where it has to start over: what the cycle had marked went uncounted, and its marking threads counted the rest in one table with no lock, which corrupted the C++ heap and could stop the program.
* Fixed a cppia script setting the length of an array or a String, which let it read and write past the storage: untyped a.length = 100000, += or ++ on an Array of Int, Float, Bool, String or a class wrote the length itself and allocated nothing, and every check of a position compares with that length, interpreted and under the JIT. The length of a String in a Dynamic could be set the same way, for every variable that held it. Haxe declares both lengths read-only, which untyped gets past, and a script that writes one fails to load now, with "Could not link a write to Array.length, which is read-only", as one that wrote an Array<Dynamic>'s did with "Bad Set expr". This includes untyped a.length = 0, which emptied an array: a.resize(0) does that. Reading a length is as fast as before
* Fixed the cppia JIT storing a[i] = x, for i past the end, and a.push(x) in place, past the storage, on an array that a host made with cpp.NativeArray.setUnmanagedData: such an array has no room to grow in, which its allocated size of -1 says, and the JIT took that for the largest size there is. The array moves to storage of its own first now, as it did interpreted and in compiled code

libhxcpp 6.2.0
------------------------------------------------------------

* Fixed the incremental collector (HXCPP_GC_INCREMENTAL) stopping a threaded program with "Memory exhausted" while its heap was a few megabytes, as the gc stress test did with 8 threads under ASan and in 2 of 59 one-second runs with 32 threads on Windows. A thread that needed more blocks than the free list had room for asked for a collection to rebuild the list, but while another thread ran an incremental slice its request only waited that slice out, and a slice marks without rebuilding the list. Such a thread asks again now until a collection rebuilds it
* Fixed an interpreted cppia script reading an element of an Array<Dynamic> as an Int where it wanted a Float, as += on a Float variable or field does: with b = [1, 3.5], s += b[1] added 3, a sum of [1, 2, 3.5] gave 6, and a whole Float past the Int range, as 2147483648.0, came out as -2147483648. What pop and shift give was read the same way. The JIT and compiled code read the Float, and so did the interpreter where the compiler casts the element to Float, as for a Float variable, argument or return. Such an element is read as a Float now, and a null as 0, as compiled code reads a Dynamic
* Fixed a conditional or a switch used as a value in a cppia script having a Dynamic's type where its branches, or its cases and default, all give an Int, a Float or a String: an operator takes its form from its operands' types, so a compare on one, as (c ? a : b) < 1e6, boxed the value and compared Dynamics each time, an addition took its Dynamic form, and a multiplication of Ints was done in Floats, which made 3 * 2147483647 through a conditional 6442450941 where compiled code gives 2147483645. Such a conditional or switch has its branches' type now, a Bool staying a Bool, and so the compare takes 1.5 ns a turn under the JIT where it took 9.2, and 36 ns interpreted where it took 54. Where the branches give different types, one gives no value or a switch has no default, it has a Dynamic's type, as before. A block used as a value now says whether the Int its last expression gives is a Bool, as it gives that expression's type
* Fixed a program built with dll_export running the method an override replaced, after the class gained the override and the program was built again in place, or from the compile cache into an empty folder: under dll_export MSVC compiles the vftable of each class a file includes into that file's object, and Haxe lists as depends of src/__boot__.cpp only the headers of the enums it boots, so the build tool kept a __boot__.obj with the class's old vftable, and the linker could take that copy. The build tool now adds each header __boot__.cpp includes from the haxe group's include folder to its depends, so it compiles again when one changes, as for a new field or override. A change to a method's body alone compiles only that class's file, as before
* Reflect.fields of an anonymous object lists the fields it got at run time in the order they were first added, after a literal's own fields, as JavaScript, Python, PHP and Haxe's interpreter list them and as AS3 lists an Object's properties: they came in the order of a hash table, and in compiled code before the literal's fields, so the same object listed its fields in different orders compiled and in a cppia script. Setting a field again keeps its place, and a field deleted and added again goes to the end. Compiled code lists a literal's own fields in the order the generated code sorts them in, by hash, as before, and a cppia script, which adds a literal's fields one by one, as declared. Reflect.copy, haxe.Json.stringify, haxe.DynamicAccess.keys and the objects haxe.Json.parse makes follow the same order. Std.string of an object and the keys of a StringMap keep theirs. Each key of the field map keeps the order it was added in, in what was padding on 64-bit, so objects do not grow there, and reading and setting a field cost what they did. Adding a field costs about 3% more, and Reflect.fields about 5% more for 8 fields and 13% for 64
* Fixed the build tool keeping an object or a program made from an older input when the input was written again in the same second, after it: the build tool reads file times to the second, as Neko's stat and the runtime's on Windows give them, and took an input with its output's time for an older one. A source, a header it depends on or a depend of its group saved just after its object was compiled was not compiled again, and an object compiled just after the program was linked was not linked, so the program ran the old code with nothing to show it. An input with its output's time is now taken as newer, unless the output keeps a record, made as it was built, of what that input held then and it still holds it: an object outside the compile cache keeps one beside it, as its name with .tie added, and a link in its .hash file. So a build with nothing changed still compiles and links nothing where an object and the program share a second, as they often do. Objects and libraries in the compile cache are named by what they are made from, and are taken as before
* Added hxcpp.FunctionArgs.count(f), the number of parameters a function value declares, for a runtime of a language that reads it or drops the arguments a function does not take, as AS3's Function.length and calls do: Haxe has no way to ask, and hxcpp kept the number without showing it. It answers for a method closed over its object, a static or local function taken as a value, an enum constructor and the closure Reflect.field gives, of compiled classes and of cppia script classes, interpreted and under the JIT, with optional parameters counted. It is -1 for a function that takes any number of arguments, as one Reflect.makeVarArgs makes, for a value that is not a function and for null. Calls do not change: one with the wrong number of arguments behaves as before. The default of a dynamic method, for which Haxe writes no count, answered -1 in compiled code, and so did CFFI's val_fun_nargs for it; it answers its count now. A build that uses the class needs -lib hxcpp or -lib libhxcpp, as hxcpp.gc.Incremental does, and a cppia script that uses it needs a host of this version
* Added hxcpp.FunctionArgs to every host for cppia scripts, one built with -D scriptable and -lib hxcpp or -lib libhxcpp, and to the Cppia host that comes with libhxcpp, whether the host's code names the class or not: no host had it, as Haxe compiles only the classes a build names, so a script that looked it up with Type.resolveClass, to load on hosts without it too, never found it. Dead code elimination keeps it there. A program that is not scriptable gets nothing added
* Fixed the cppia JIT reading a String or Float given to contains, remove, indexOf, lastIndexOf, unshift or insert of an Array<String> or Array<Float> in place in a temporary of the script's code: temporaries keep 4-byte alignment, so on 64-bit one after an Int, as insert's position or the left of n() + a.indexOf(s), sits at an odd multiple of 4, which is undefined behaviour, reported by UBSan, and a fault on a CPU that requires alignment. The helpers copy the value out now, as the JIT's others do
* Fixed a cppia script's local functions being equal when they came from one place in the source and had the same this, whatever values they had captured, interpreted and under the JIT: with function adder(n) return x -> x + n, adder(1) == adder(2) was true, and so were Reflect.compareMethods and an Array's contains and indexOf, in host code too, so removing one listener of a list could remove another, and a list that keeps each listener once kept only the first. A local function is now equal to itself alone, as in compiled code. A method taken as a value is equal to the same method of the same object, as before
* Updated mbedTLS to 3.6.8 (from 3.6.7), which fixes security issues in the TLS 1.3 and 1.2 code that sys.ssl uses: a server could bring a client through a TLS 1.3 handshake without a key exchange (CVE-2026-115490), and a client could resume a TLS 1.3 ticket under TLS 1.2 to get past client certificates (CVE-2026-93831), change the server name after a HelloRetryRequest (CVE-2026-116375), or use up a server's memory (CVE-2026-115491, CVE-2026-93843). The issue with sessions resumed between hosts of one server that ask for different client certificates (CVE-2026-93776) does not arise with sys.ssl.Socket, whose hosts share one setting. An encrypted PKCS#8 private key of more than 10 million PBKDF2 iterations is now refused
* Fixed a build failing with "Cannot open compiler generated file" (C1083) when another build sharing its HXCPP_COMPILE_CACHE trimmed the cache, as a build does once in ten minutes: trimming deleted every folder it found empty, and a build makes an object's folder before its compiler writes there. Trimming, by a build, by cache resize and by cache days, removes files only now and leaves empty folders, and only cache clear removes folders. Trimming to a size also leaves what another build is still making, unless it was left behind a day ago, and goes on when another build moves a file while it looks through the cache, where it stopped with "Error cleaning cache"
* Fixed an EReg match over part of a string that starts or ends inside a surrogate pair, as an emoji is held in, taking in the other half: ~/((.?)\2)/ig.split("a😀b") never returned, nor did replace and map, and new EReg(".?(?=.b)", "").matchSub(s, 2) gave a matchedPos of length -1. split, replace and map step on by one unit after an empty match, so the next match can start on the second half, and PCRE2 went back over the whole pair, to before the start. With HXCPP_PCRE_JIT a match over a part that ended inside a pair ran one unit past its end. A half that the part cuts off is now matched as a lone surrogate is, as one character, U+FFFD, which a pattern with the whole character does not match, and the results that were right stay the same. With disable_unicode_strings, where a String holds UTF-8, the same split hung on a match that started inside a character of 2 to 4 bytes, and a subject that was not valid UTF-8 was given to PCRE2 as it was, which is undefined: each byte that is not part of a whole character in the part searched is now matched as one character there, the control character SUB (U+001A). \K in a group that a lookahead calls, as in (?=ab(?1))|(\K), could also give a negative length, and gives an empty match at the end of the match now
* Fixed the generational and the incremental collector (HXCPP_GC_GENERATIONAL, HXCPP_GC_INCREMENTAL) freeing the default closure of a dynamic method while its object still held it, and then crashing in a later collection or a call of the method. Haxe stores that closure with a plain assignment, with none of the write barrier other fields get, so when allocating the closure started a collection, or a slice of one, that marked the object before the closure was in it, nothing marked the closure. The closure makes the barrier itself now, as it is constructed. The default collector was not affected
* Fixed a macOS arm64 build with HXCPP_PCRE_JIT failing with "Must target Big Sur or newer" unless MACOSX_DEPLOYMENT_TARGET was set to 11.0 or later: PCRE2's JIT needs macOS 11 there, the oldest that runs on Apple silicon, and the toolchain targets 10.9. PCRE2 is compiled for 11.0 in such a build
* Fixed builds with the compile cache failing to link on MSVC (LNK2011, LNK1120) after the cache was trimmed to HXCPP_CACHE_MB or by age: trimming could remove a precompiled header and keep objects compiled with it, as they are compiled after it and so looked used later. The next build made the header again, which MSVC signs anew each time, took the objects for up to date, and could not link them, nor could any later build that used one. A header counts as used whenever one of its objects is now, so it is trimmed after them, and a cached object older than its header is compiled again, which mends a cache already in that state. The cached name of an MSVC object compiled with a precompiled header now ends with the header's folder, so those objects compile once more after updating. Other compilers' objects do not need their header once compiled, and nothing changes there
* Fixed haxe.io.Bytes reading and writing past the array behind it: getDouble, getFloat, setDouble, setFloat and getString compare a position with Bytes.length and then use the array's memory, and the length can be set through a Dynamic, as var d:Dynamic = bytes; d.length = 1 << 20; does, and the size they add to the position can pass the largest Int, as bytes.getDouble(0x7fffffff) does. So a program, or a cppia script that uses nothing but Bytes, could read and write other memory of the process. __hxcpp_memory_get_double and the other functions that read or write a value in a buffer, and __hxcpp_string_of_bytes, which getString and cpp.Lib.stringReference call, now check the position against the array's own length and throw "Index Out of Bounds", in compiled code and in cppia, interpreted and under the JIT. Code that calls them with a position outside the array, as a Lime typed array in a release build does for an index past its buffer, gets that error where it read or wrote whatever was there. In a loop that does nothing else the check costs compiled code up to 0.4 ns a call. The functions that take no buffer and use the memory __hxcpp_memory_select chose check nothing, as before
* Fixed a cppia script reading and writing past the storage of an array under the JIT with haxe.ds.Vector or haxe.io.Bytes.fastGet: Haxe reads and writes a Vector's elements with unsafeGet and unsafeSet, as fastGet reads a byte, and the JIT did not check their position, so v[i] outside a Vector<Int>, Float, Bool, String or of a class read or wrote whatever memory was there. Such a read gives the type's zero now, 0, false or null, as it did interpreted, and such a write does nothing and gives the value, as a[-1] = x does. A write past the end grew the array when interpreted, and does not now. Under the JIT it costs up to 0.4 ns an access. Compiled code checks nothing there, as before
* Fixed the cppia JIT throwing "Null Object Reference" for a write to an element of a Vector<Dynamic> that was null, as every element of a new one is: it took the write for one like v[i] += x, which reads the element first
* Fixed sys.io.FileOutput.writeBytes, and _hx_std_file_write that it calls, going on past the end of the buffer when the position and the length add up to more than the largest Int, as output.writeBytes(bytes, 1, 0x7fffffff) does: the check compared their sum, which was negative, with the buffer's size. On Windows the write failed as a whole and threw, and elsewhere it could put memory after the buffer in the file. Nothing is written now and the call gives 0, as for any other range outside the buffer

libhxcpp 6.1.0
------------------------------------------------------------

* Fixed a cppia script's String where a host method takes a Bool, an Int or a Float, as a Dynamic type parameter lets through, as OpenFL's Vector<Dynamic>.push("two") does: the interpreter read a String variable as 0, so "1" was false where compiled code makes it true, and the JIT could not compile the function that made the call, which threw "Bad String conversion type" or "Bad int convert". A script now reads the String as compiled code reads it through a Dynamic, interpreted and jitted
* Fixed the collector on Android freeing live objects that a thread held only in a callee-saved register while it paused or waited, which crashed the thread when it next used one. The x86_64, x86 and ARMv7 builds read no registers, as the way to read them was chosen from a list of systems that left Android out, and the ARM64 build read them with setjmp, which on Android scrambles each one with a random number. The way is now chosen by the compiler's target on every system with GCC or Clang
* Fixed cpp.Lib.load("std", ...) and cpp.Lib.load("regexp", ...) crashing on Windows, whatever the primitive, where Neko's folder is on PATH, as Haxe's installer leaves it: the loader found Neko's own std.ndll and regexp.ndll and called their entry point, which needs a running Neko VM and read through a null pointer. A library that exports Neko's entry point without the hx_set_loader that every library built against hxcpp's CFFI exports is now unloaded before anything in it runs, the search goes on, and if nothing else is found the error names the file and says it is a Neko VM library. Compiled code and cppia, interpreted and under the JIT, were affected. A search path with a folder in it, the loader's ./ among them, is also looked for from the working folder on Windows now, as it is with dlopen elsewhere: LoadLibraryW looked for any relative path along the whole DLL search path, which is how ./std.ndll reached Neko's folder (libhxcpp #518)
* Fixed the process ending with std::terminate where the platform cannot detach a thread, as on Switch with devkitA64, whose pthread_detach returns ENOSYS: std::thread::detach threw and the std::thread, still joinable, was destroyed, at the first Thread.create or when the collector, the file closer, the process reaper, the profiler or telemetry started a thread. The thread is kept and runs to its end as it would detached, and the runtime says once on stderr that finished threads will not be reclaimed, which only the platform can do (libhxcpp #502)
* Fixed a String in a Dynamic, taken as an Int, giving different results on different platforms for a number past the Int range: "10000000000" gave 2147483647 on Windows and 1410065408 on Linux and macOS. It went through the C library's atoi, whose result there is undefined. Such a number saturates to the Int range on every platform now, as a decimal one does in Std.parseInt, in compiled code and in cppia. Numbers in the range, and text with no number, convert as before
* Fixed a cppia call to a host function with the wrong number of arguments leaving the type of its result unset: an addition, comparison, negation or switch on the result, as thing.add(1, 2) + 1, read that type while the module linked, which is undefined, before the load failed naming the call. The fuzz job's UBSan build reported it. The call takes its type from the host's signature when it is made
* Fixed builds that share one HXCPP_COMPILE_CACHE with other defines, as a cppia host with HXCPP_DEBUGGER and one without, linking each other's libraries when they ran at the same time: a cached group linked as a library, as the runtime, hxcpp-cppia and hxcpp_sqlite are, went to one file for each toolchain and project, so a build could link the other's, and fail on its debugger symbols or crash, link one half written, or fail to open it (LNK1104). One after the other, each build linked it again. The library's name now comes from its objects and how it is linked, and it is linked under a name of the build's own and then moved into place, so each build links its own and builds with the same objects share one. Libraries under the old names are no longer used, and trimming the cache removes them in time. Stock hxcpp names the library the same way
* Fixed builds that share one HXCPP_COMPILE_CACHE with the same defines, as two projects built at once, failing when they ran at the same time from a cache without their objects: each compiler wrote a cached object or precompiled header in place, so one build failed to write it while another did, as hxcpp.h's did with "Could not create PCH" (C1083), or compiled or linked with one half written, or one another build deleted after its own write failed. Two builds making the cache's own directories at once also failed with "Could not create compiler cache directory". Each object and precompiled header is now made under a name of the build's own and moved into place whole, the header with its object in one directory, and when two builds make the same one, the first in place is kept. Stock hxcpp writes them in place too
* Fixed a checkout of libhxcpp, as haxelib dev and haxelib git install it, defining libhxcpp and hxcpp as 6.0.0 whatever its version: extraParams.hxml named 6.0.0 in every commit, and a release corrected it only in the package it built. So (libhxcpp >= version("6.0.2")) was false in a build against a checkout of 6.1.0, and against the commit a release tag names, and a C++ build against one warned that Haxe generated this code for hxcpp 6.0.0. extraParams.hxml names the version haxelib.json gives in every commit now: a test holds the two together, and a release stops when they differ instead of correcting the line in its package
* Fixed Sys.args() on Windows losing letters outside ASCII in a console program: main is given its arguments in the ANSI code page, and they were read as UTF-8. A letter of the code page, as the e acute of a Western one, came out as U+FFFD, and a letter the code page lacks was a "?" before the program started. An argument could end in the wrong place too: for a character it lacks Windows writes the nearest it has, which for a full width quote (U+FF02) is a quote. The arguments are now the C runtime's written as UTF-8 where the ANSI command line holds every character, and are split from the wide command line by the same rules where it does not, where a program linked with setargv.obj gets no wildcards expanded; a command line of ASCII is left as it was. A cppia script run by Cppia.exe gets the same arguments
* Added hxcpp.ssl.DigestStream, a digest that takes its input in pieces, so a program can hash a large file a block at a time instead of holding all of it in memory, as sys.ssl.Digest.make needs. new DigestStream(SHA256) starts one, update(bytes, pos, len) adds a range of bytes, and finish() returns the digest, the same as Digest.make gives for the whole input, with the same algorithms. A stream that is never finished is freed by the collector, and a bad algorithm or range, or a call after finish, throws. A build that uses it needs -lib hxcpp or -lib libhxcpp, as hxcpp.gc.Incremental does, and links the ssl library without any sys.ssl class
* Added HXCPP_NATIVE_EXCEPTION_STACK, so that a release build can say where an exception came from: without HXCPP_STACK_TRACE, CallStack.exceptionStack() was empty, and an error that reached a handler, as a Null Object Reference does, gave no clue to where it was thrown, while HXCPP_STACK_TRACE costs every call. With the define, hx::Throw, which every Haxe throw and every null check goes through, compiled and in cppia, keeps the native return addresses of its thread, up to 64, and exceptionStack() gives them innermost first as "module::0xaddress", which CallStack.toString shows as "Called from module.0xaddress". The address is the one in the module's file, before ASLR moved it, so addr2line, atos or llvm-symbolizer name the function from the program's symbols, which can be kept apart from what ships, as a PDB or a split debug file. On Windows, Linux, Android and Apple platforms; elsewhere the stack stays empty. Only a throw costs more: on 64-bit Windows 0.6 µs more for one 2.4 µs long, and 2.9 µs more 31 calls deep, where it takes 13 µs; on Linux with GCC 1.5 µs more for 1.6 µs, and 8.5 µs more for 21 µs 31 calls deep. HXCPP_STACK_TRACE still gives its Haxe stack when both are set
* Fixed Emscripten builds ignoring the C++ standard: the toolchain added --std=c++11 after the build tool's own -std, so HXCPP_CXX_STANDARD, HXCPP_CPP14, HXCPP_CPP17 and cxx_standard did nothing there and every file, the precompiled header included, compiled as C++11. Each file gets the standard it asks for now, C++11 by default as before, so an Emscripten build compiles everything once more after updating. The GCW Zero toolchain had the same flag (HaxeFoundation/hxcpp#1232)
* Fixed Objective-C++ ignoring the C++ standard: it compiled as C++11 whatever HXCPP_CXX_STANDARD, HXCPP_CPP14, HXCPP_CPP17 or cxx_standard asked for, and with -D objc, which makes every generated file .mm, so did all of a program's Haxe code while the runtime followed the setting. Objective-C++ follows the C++ standard now, and Objective-C the C one, a file's own cxx_standard or c_standard included; objcxx_standard, objc_standard, HXCPP_OBJCXX_STANDARD and HXCPP_OBJC_STANDARD still set them apart (HaxeFoundation/hxcpp#1250)
* Fixed builds with the compile cache failing on clang once a header's date changed but not its content, as after a fresh clone, a branch switched and back or a restored CI cache: the cached precompiled header is found by content, and clang refused it with "has been modified since the precompiled header was built" at the first file that had to compile, on macOS, iOS, Android, Emscripten and Linux with clang. A cached precompiled header keeps the dates of the headers it was made from now, and is made again when one differs, later or earlier (HaxeFoundation/hxcpp#1466)
* Fixed the compile cache removing what builds still use when it trims to HXCPP_CACHE_MB, or with "cache days": it took an entry's last use from its access and change times, which reusing it changes neither, as an object up to date in the cache is linked from there and Windows does not update access times. So objects every build reused looked as old as when they were compiled, went first, and were compiled again. Each target now lists in the cache's .used folder what its last build took from the cache, reused or not, and trimming takes that list's date as their last use; no object's date changes, so a build with nothing to do still links nothing. "cache details" shows that date (HaxeFoundation/hxcpp#1469)
* Fixed builds on a Windows ARM64 machine using the x86-hosted MSVC, which Windows runs emulated in 32 bits and which can run out of memory on a precompiled header: setup asked for it for ARM64 desktop and WinRT builds, through Visual Studio's VsDevCmd and through HXCPP_MSVC_VER's vcvars scripts alike. The ARM64-hosted compiler is used now when it is installed, else the x64-hosted one, which runs emulated with a 64-bit address space, and the x86-hosted one only when neither is. CI runs the core suites on Windows ARM64 (HaxeFoundation/hxcpp#1400)
* Fixed a Haxe exception that no catch takes ending the process without its error: one thrown in a callback the OS or a library calls, through a noexcept function or a destructor, from the HXCPP_CATCH_SEGV handler, or out of the function of a thread Haxe did not start, ends the process through std::terminate, where GCC's runtime printed only "terminate called after throwing an instance of 'Dynamic'", LLVM's "libc++abi: terminating due to uncaught exception of type Dynamic", and MSVC's nothing at all. The runtime's terminate handler now prints it as main's catch does, its stack and then "Error : " and the message, says it escaped through native code, shows it in a message box in a program linked for the Windows subsystem and logs it on Android, then calls the handler that was there before. MSVC's runtime keeps a handler for each thread, so there it covers the threads the collector has known
* Fixed a null object ending the process under the cppia JIT where the interpreter throws Null Object Reference, in the length of an Array<Dynamic>, a write to a field of a Dynamic or of a structure, as o.x = 1, o.x++ and o.x += 1, and an index of a Dynamic, read or written: jitted code handed the object to native code unchecked. With HXCPP_CHECK_POINTER each ended the process. With HXCPP_CATCH_SEGV alone, as the Cppia host has, each threw the fault handler's hxSehException on Windows, and a run that made several ended after the first. Jitted code checks the object first now, so each is a Null Object Reference that the script can catch
* Added HXCPP_CPPIA_CHECK_POINTER, which turns on the null checks cppia makes for a script without the checks HXCPP_CHECK_POINTER adds to compiled code: a script's use of a null object is then a Null Object Reference that the script can catch, interpreted and under the JIT, where a host with neither define ends the process. HXCPP_CHECK_POINTER includes it, so a build with that define, or with neither, is what it was. A null that a script passes to a host function is still that function's to check
* Fixed haxe.CallStack.exceptionStack() giving none of a cppia script's calls for an exception that left the script under the JIT: a host that caught what a script threw and did not catch, or what host code the script called threw, found the stack empty of the script's functions, where the same script interpreted gave each of them, the innermost first. Compiled script code hands an exception on as a pending one, each function adding its call as it returns, and where the exception left compiled code it was thrown with hx::Throw, which starts the stack again. It goes on with hx::Rethrow now. An exception whose throw set no stack, as a C++ exception that is not Haxe's and that a call from compiled code caught, starts its stack there as before.

* The cppia JIT compiles a script's local functions, the closures written inside a function or an initializer, as it compiles class functions, when each is first called. No class holds them, so they were never compiled: under the JIT their bodies ran in the interpreter, whether jitted code called them or the host called them back. Jitted code calling a closure is 1.9x faster (closure_call), and the host calling one back 2.5x (native_callback). HXCPP_CPPIA_EAGER_JIT compiles them as the module loads, with the rest (HaxeFoundation/hxcpp#1213)
* A cppia script calling one of its closures, or a bound method held as a value, passes the arguments and takes the result as they are when the function takes the same types, interpreted and under the JIT. Each argument was boxed into a Dynamic for __run and unboxed into the function's frame, and the result boxed and unboxed again, which allocated for most Ints and every Float. Calling a closure that takes and returns an Int is 1.8x faster under the JIT and 1.2x interpreted (closure_call). An argument of another type, more arguments than the function takes, and host functions are boxed as before
* The cppia JIT reads an element of an array of objects, such as an Array of a script class, in place when the element is wanted as an object, as it reads one wanted as anything else. It called a helper that went through the array's virtual __GetItem and built a Dynamic of the element, which an object element does not need. Under the JIT, virtual calls through an array of objects are 1.4x faster (virtual_call) and allocation that reads one 1.2x (alloc_objects). Arrays of Ints, Bools, Floats and Strings still box their elements through __GetItem
* Jitted cppia code calls a script closure whose function takes its arguments and gives its result as they are, and is compiled, as it calls a known function: one check of the closure and its function's signature, its captured variables put in the frame, and a call of the compiled code. The general way through a helper, which compiled the function on its first call and boxed what did not match, is left for everything else. Calling a closure that takes and returns an Int is 1.6x faster under the JIT (closure_call), 0.61x of HashLink 1.16's JIT where it was 0.38x
* Jitted cppia code calling a host method or property accessor on a script class that extends a host class calls the host's method directly, as a super call does, when the object is of that host class and no script class overrides the method. It went through the stub the host generates and the host class's virtual method, which checks the script vtable for an override before it runs the host's. Updating script objects through a host display object's properties, as BunnyMark's loop does, is 1.4x faster under the JIT (bunny_update). Script overrides, inherited ones and a host subclass's own still run
* A cppia script calling a host static function the host gives it no binding for, as with any method of an abstract over a host type such as openfl.Vector, whose implementation class is private, passes the arguments and takes the result as they are. It called the function's Dynamic wrapper, boxing every Int, Float and Bool on the way in and the result on the way out, and converted an Array argument with a dynamic_cast. In a scriptable build, each static function's wrapper now registers a typed entry, made from the function's own C++ signature, that a script links to as it links to a binding, and an Array of the element type wanted is passed without the cast. Calls by name are 5.9x faster under the JIT and 2x interpreted (call_by_name), 0.73x of HashLink 1.16's JIT where they were 0.12x. A scriptable host is larger by about 2% for the entries; other builds are unchanged
* Host code calling a cppia script closure, in a scriptable build, passes Int, Float, Bool and String arguments as they are, interpreted and under the JIT. Haxe 4 makes a function value a Dynamic, so a call such as callback(i) boxed each argument into a Dynamic for __run, which the closure unboxed into its frame. Dynamic::operator(), and the Variant a field of an anonymous structure or a Dynamic is read as, now take those arguments as their own types and call hx::callFunction, a typed call in the new hx/TypedCall.h (HXCPP_TYPED_CALLS), which runs a script closure whose function takes exactly those types through its compiled code, as jitted code calling a closure directly runs it. Any other function value, and any argument a closure takes as another type, is boxed as __run had it, so every closure gets the same values, and calls with only objects keep the old overloads. The host calling back a closure that takes and returns an Int is 1.5x faster under the JIT and 1.1x interpreted (native_callback), 0.30x of HashLink 1.16's JIT where it was 0.20x. The result is still boxed, since generated code uses it as a Dynamic, and is now about a third of such a call. No class changes its layout: code compiled against the older headers, such as a prebuilt static library, keeps calling through __run until it is rebuilt
* Array.sort of Ints, Floats, Bools and the other plain values calls a cppia script comparator that takes two values of the element type with the values as they are, interpreted and under the JIT, in a scriptable build. Sort boxed each value once and called the comparator with the boxes, which the script unboxed again for every comparison. It now sorts the values themselves through hx::callFunction, in the same steps, so the comparator is asked about the same pairs in the same order and the array ends in the same order, whatever it answers, and an Int result is read as it is. Sorting with a script comparator is 2.0x faster under the JIT and 1.3x interpreted (host_sort), 0.43x of HashLink 1.16's JIT where it was 0.22x. A comparator that takes other types, a host function as the comparator, and arrays of objects, Strings and Int64s sort as before
* A cppia closure copies the variables it captures into the frame of each call, and out of the frame that makes it, from a list its function keeps of where each one sits and how big it is, set when the function links, with a move of that size. For each capture it went from the closure to its function, to the function's captured variables, to the variable for its offsets and size, and then called memcpy. Jitted code calling a closure that captures a variable is 13% faster (closure_call), 0.65x of HashLink 1.16's JIT where it was 0.57x, and the host calling one back 5% (native_callback). Interpreted calls are level
* Host code calling a compiled cppia closure back through hx::callFunction, as Dynamic::operator() and Array.sort do in a scriptable build, takes a path that does only what that call needs: the arguments pushed, the captured variables copied and the result written in line, and the compiled code called. It shared one function with the general path, and called out to copy the captures, to write the result and to box it. Under the JIT, the host calling back a closure that takes and returns an Int is 15% faster (native_callback), 0.34x of HashLink 1.16's JIT, and sorting with a script comparator 10% (host_sort). Interpreted calls are level
* Jitted cppia code calls a host instance method that takes up to three Ints, Bools, Floats or objects, and gives one of those or nothing, through a typed entry that takes the object and the arguments in registers, in a scriptable build. It went through the method's script stub, which took the arguments from the script frame and wrote the result back there, by way of a helper that catches what the stub throws. Each instance method's Dynamic wrapper (HX_DEFINE_DYNAMIC_FUNC) now makes two entries: one calling the method virtually, as the stub does, and one calling the class's own, as the stub for a super call does, which a C++ class with pure virtual methods does not get. A scriptable class gives the runtime its methods' entries as it registers, and an entry leaves what the method throws for the script, as the helper does. Updating script objects through a host display object's properties, as BunnyMark's loop does, is 1.56x faster under the JIT (bunny_update), 0.77x of HashLink 1.16's JIT where it was 0.5x, and an OpenFL-shaped frame 7% faster (openfl_frame). Interpreted calls, methods with a String or more than three arguments, and code built against older headers take the stub as before. A scriptable host is larger by about 1.4% for the entries
* Jitted cppia code calls a host static function that takes up to four Ints, Bools, Floats or objects, and gives one of those or nothing, through a typed entry that takes the arguments in registers, in a scriptable build, whether the host gives the script a binding for it or the script calls it by name. Each static function's Dynamic wrapper registers the entry with the function's typed stub. Script-to-native calls are 1.26x faster under the JIT (native_call), ahead of HashLink 1.16's JIT, and calls by name 1.41x (call_by_name), 0.79x of HashLink's JIT where they were 0.56x
* Where every way a host call can go is a typed entry, jitted cppia code keeps the object and the result in registers: a call with no arguments evaluates its object straight into the register the entry takes it in, the result is converted from the register the entry gives it in, and the context's frame, which only a stub reads, is left alone. Each went through the script frame, and the object was read back from it twice. Updating script objects through a host display object's properties is a further 1.18x faster under the JIT (bunny_update), and script-to-native calls 1.17x (native_call)
* An Int or a Float that a Dynamic holds is boxed with the allocator's fast path in line, where new reached it through calls the compiler left out of line, and Ints from -1 to 1023, not 255, share boxes made once. A whole Float still boxes as an Int from -1 to 255 only, so Type.typeof and Std.isOfType see the same types. The host calling back a script closure that returns an Int is 1.18x faster under the JIT and 1.08x interpreted (native_callback, whose results run from 0 to 2046, so about half are shared boxes). Every boxed Int and Float in Haxe 4 code takes the shorter path
* Jitted cppia code calling a script closure checks in line that the value is one, that its function takes the arguments and gives the result as the call has them, that the function is compiled and that its frame fits the stack, and puts this and the captured variables into the frame in line, a word or 4 bytes at a time from a list of moves the function keeps, before it calls the compiled code. It called a helper for all of that on every call, and the native call was most of what the helper cost. Jitted code calling a closure that captures a variable is 10% faster (closure_call). Calls from host code and interpreted calls are level
* Array.sort with a cppia script comparator calls it as a run of typed calls, hx::TypedCallRun in hx/TypedCall.h: what each comparison checked, that the comparator is a script closure taking the values as they are and compiled, and that its frame fits, is checked once, and each comparison then puts the two values and the captured variables in the frame and runs the compiled code. Sorting with a script comparator is 1.15x faster under the JIT (host_sort). Interpreted sorts are level
* Jitted cppia code reads the value of an Int or a Float box in line where a Dynamic is an operand: converted to an Int or a Float, in the checked cast to Int or Float Haxe 4.3.7 writes around a Dynamic operand of -, * and /, and in %, compares and +. Each called a helper, which made a virtual call on the box or, for a compare and +, boxed the other operand and went through Dynamic's operator, and % on a Dynamic called fmod. Haxe 4.3.7 gives a script's closure calls a Dynamic result, so (sum + f(i) % 1000) & 0xffffff took fmod for every call. % on Ints in boxes divides as Ints, with fmod's sign on a remainder of 0, compares take two Ints as Ints and other numbers as Floats, and + adds two Ints with a wrap and other numbers as Floats, as Dynamic's own operators do; null, Bools, Strings, Int64s and other objects take the helpers as before. Jitted code using a closure's result in arithmetic is 1.25x to 1.33x faster (closure_expr). closure_call, native_callback and int_loop under the JIT, and closure_expr interpreted, are level
* A jitted cppia call of a script closure whose result is wanted as a Dynamic, as Haxe 4.3.7 writes any closure call whose result is an operand of an operator, fib(n - 1) + fib(n - 2), or goes into a Dynamic, calls the closure's compiled code directly when its function takes the arguments as they are, whatever it returns, and boxes the result as the general way does. Such calls of closures returning an Int, a Float, a Bool or a String went the general way. With the boxes read in line, this is 1.96x faster under the JIT (closure_expr)
* Jitted cppia code keeps a function's own Int and Float locals in saved registers, as many as the platform leaves after the scratch registers, the most used first and uses in loops counting most; its arguments, and any variable a closure shares, stay in the frame. Every local lived in its frame slot, so a loop's counters and sums were stored and loaded back on every use. A compound assignment works on the register in place unless finding its value writes the same local. Under the JIT, int_loop is 1.31x faster, 1.37x HashLink 1.16's JIT where it was 1.05x, float_array 1.20x, virtual_call 1.37x, closure_call 1.09x and native_call 1.36x; bunny_update is 3% slower. 32-bit x86 and builds with HXCPP_DEBUGGER or HXCPP_STACK_SCRIPTABLE, whose debugger reads the frame, keep every local in it, and x86-64 outside Windows keeps Floats there, as its calling convention saves no float register
* A jitted cppia operator reads its operands where they are when it can: a constant as an immediate or from where it is kept, and an Int or Float local or field of this in its register or slot, the left found into a scratch register when the right takes no code to find, and read in place after a right that writes no local. Each left operand went through a temporary on the stack, and each constant into a register first. Under the JIT, float_array is a further 1.31x faster, int_loop 1.09x, 1.50x HashLink 1.16's JIT, virtual_call 1.17x, closure_call 1.15x, 0.93x of HashLink's where it was 0.81x, and bunny_update 1.07x
* Jitted cppia code declares only the scratch registers it uses. A function making a native call on a 64-bit platform declared four more as shadow space, which sljit already keeps on 64-bit Windows, and there saved and restored two callee-saved registers on every call for them and kept three locals in registers instead of five. Under the JIT, virtual_call is a further 1.08x faster, float_array 1.05x and closure_call 1.03x, 0.96x of HashLink 1.16's JIT
* Host code calling a compiled cppia script closure, through hx::callFunction as Dynamic::operator() does or a run of typed calls as Array.sort does, goes through an entry the JIT makes for the function and the kinds of the call's arguments and result, on the first such call: it puts the arguments, this and the captured variables in the frame with moves at known offsets, calls the compiled code, and writes the result, boxing it where the call wants an object. One C++ function did that for every closure, reading each argument's kind and each capture's place as it went and calling the compiled code through a pointer, which was nearly half of each comparison in a sort. Sorting Ints with a script comparator under the JIT is 1.81x faster (host_sort), 1.06x of HashLink 1.16's JIT where it was 0.58x, and the host calling a closure back 4% (native_callback). A call on a stack that has to grow first, or whose result is converted another way, goes the typed call's way as before.
* A Float in a Dynamic, taken as an Int, gives what Std.int gives on every platform now, in compiled code and in cppia: truncated in the Int range, wrapped through 64 bits past it, and 0 for NaN, the infinities and anything past 64 bits. It was a plain (int) cast past the range, and a hardware conversion under the JIT, so 1e10 gave -2147483648 on x86 and 2147483647 on arm64. A Float field read through a Dynamic object converts the same way, and so does Std.int under Emscripten, which used the plain cast past the range as well

* A cppia module can give the result type of each call through a function value, which Haxe 4 writes with none, in a resource named __cppia_call_types: "1 <count> <type id>...", the CALLs in the order they are written, as hxc writes it unless -D no-cppia-call-types (dimensionscape/hxc#9). Each such call then has that type, Int, Bool, Float or String, so the operators around it work on that type instead of on a Dynamic, and under the JIT a closure whose function gives it is called for it directly. A result of another type, which only an unsafe cast allows, is converted to the call's type first, as generated C++ converts a Dynamic it assigns; where an object is wanted the closure's own result is used, as in C++. A module without the resource, or with one whose count is not its calls', runs as before, and a module with it still loads on stock hxcpp and older libhxcpp, which carry it as data. Arithmetic on a closure's result, as in (sum + f(i) % 1000) & 0xffffff, is 2.0x faster under the JIT with the resource (closure_expr), 0.74x of HashLink 1.16's JIT where it was 0.37x
* hx/TypedCall.h has a typed call for each call through a function value whose arguments are up to four Ints, Floats or Bools and whose result is one of those or nothing, ::hx::callScript_<arguments><result>, named by a letter for each type, i, f, b, and v for no result: sum + callback(i) can be written sum + ::hx::callScript_ii(callback, i), as hxc writes such calls in host code built with libhxcpp, unless -D no-cpp-typed-calls (dimensionscape/hxc#8). Each is hx::callFunction with those types, so a script closure taking exactly them runs through its compiled code with the values as they are, its result too, and any other function value runs through __run, its result converted as generated code converts a Dynamic. The host calling back a closure that takes and returns an Int is 1.57x faster under the JIT when built that way (native_callback), 0.65x of HashLink 1.16's JIT where it was 0.41x. Haxe 4.3.7's own output does not call them
* A build that uses libhxcpp, as -lib hxcpp or -lib libhxcpp, gets the define libhxcpp_typed_calls, which says the typed calls of function values in hx/TypedCall.h (::hx::callScript_ii and the rest) are there, so a compiler can write calls through function values with Int, Float and Bool arguments and results as those. hxc does when it sees the define, unless -D no-cpp-typed-calls; Haxe 4.3.7 ignores it. Stock hxcpp, and builds that do not use the library, do not get it. The release tool keeps the line when it stamps extraParams.hxml
* A typed call from host code to a cppia script closure whose function has a compiled run entry for it goes to the entry from a short function of its own; the rest of the typed call, which made every call push eight registers and keep a 216-byte frame, is out of line. The host calling back a closure that takes and returns an Int is 1.07x faster under the JIT (native_callback)
* Host code calling a cppia script closure through hx::callFunction, as Dynamic::operator() and hxc's ::hx::callScript_ helpers do, calls the function's compiled run entry itself when it has one for the call, instead of going through the runtime's typed call: the runtime publishes where a closure keeps its function and where a function keeps its match code and first run entry (hx::scriptClosureEntry in hx/TypedCall.h), and an entry that does not make the call leaves it to the runtime, which grows the stack or throws as before. The host calling back a closure that takes and returns an Int is a further 1.23x faster under the JIT (native_callback), 0.83x of HashLink 1.16's JIT where it was 0.65x with hxc's typed calls. Code built against older headers keeps calling the typed call
* The cppia JIT takes an Int % a constant divisor other than 0 and -1, as in i % 1000, with the dividend straight in the register the division takes and the divisor as an immediate, without the check for 0 and -1 and the stack temporaries both operands went through. Arithmetic on a closure's result with % is 1.10x faster under the JIT (closure_expr)
* A run of typed calls (hx::TypedCallRun), as Array.sort makes with a script comparator, keeps its fallback call, for a closure that cannot go straight to compiled code, out of line, so the comparisons that host code inlines stay small. Sorting Ints with a script comparator is 1.19x faster under the JIT (host_sort), 0.94x of HashLink 1.16's JIT where it was 0.84x
* Host code calling a cppia script closure with a typed call, through hx::callFunction as Dynamic::operator() and hxc's ::hx::callScript_ helpers do, or in a run of typed calls as Array.sort makes, runs the function's own body compiled as the call's entry: its start takes the arguments, copies this and the captured variables and makes the frame, and its end writes the result and puts the context back. The entry the JIT made for each function and kind of call did that work and then called the function's compiled code, which saved its registers and found its frame a second time. A frame the stack has no room for is still left to the typed call, which grows the stack. Under the JIT, the host calling back a closure that takes and returns an Int is 1.20x faster (native_callback), 1.01x of HashLink 1.16's JIT where it was 0.84x, and sorting Ints with a script comparator 1.28x (host_sort), 1.22x of HashLink's where it was 0.95x
* A jitted cppia call through a local declared with a function literal that nothing writes again, as in var f = function(x) ... or x -> ..., calls the literal's compiled code directly. Once a module is linked the runtime knows every write of every local, so such a local can only hold closures of that function, and the same goes for a closure's own copy of it. Each call checked that the value was a script closure, its signature, that its function was compiled and that its frame fit, then copied its captured variables in a loop over the function's list; now the signature is checked once, while compiling, the literal compiles with the function that calls it, and its captured variables are copied with moves known then. Only the check that the frame fits stays. A local that is assigned, incremented or declared again, a call that gives the literal other arguments than it takes, and builds with the debugger, which can write any local, go the general way as before. Modules built by Haxe 4.3.7 get it as they are. Under the JIT, arithmetic on a closure's result is 1.68x faster (closure_expr), 1.39x of HashLink 1.16's JIT where it was 0.83x, and a closure changing a captured variable 1.49x (closure_call), 1.43x of HashLink's where it was 0.96x
* A cppia script's calls to the functions of a private host class, of the class behind an abstract, and of Math are typed calls now, as its calls to a public class's functions always were. The Haxe compiler writes script functions for public classes only, so a call that an inline function of a public abstract or class puts into a script, as vector[i] = x on an openfl.Vector does, was made by name: the function was looked up each time the call ran, and every argument was boxed. A host built with -D scriptable now makes a typed entry for each such function from its C++ signature, and cppia links to it. The update loop of OpenFL's BunnyMark with 10,000 bunnies took 0.68 ms a frame under the JIT and takes 0.14, and took 1.64 ms interpreted and takes 1.04; a host with Lime and OpenFL grows by 704 KB, 2.6%. Results do not change. Calls through a private interface, and to a name that is overloaded in C++, are still made by name, and the new __scriptable_cppia_calls_by_name() lists the host functions that the scripts loaded so far call that way (docs/CppiaHostCalls.md)

libhxcpp 6.0.4
------------------------------------------------------------

* Fixed a String's or a typed Array's indexOf and lastIndexOf not compiling when the start is read from a Dynamic field, as in text.indexOf(" ", o.start): since 6.0.0 an Int start has an overload of its own, and the hx::Val of a field read converts to both an Int and a Dynamic, so the call was ambiguous (C2668 on MSVC, "call to member function 'indexOf' is ambiguous" on clang). Such a start goes to the Dynamic overload again, as every start did before 6.0.0, and an Int start is still not boxed

libhxcpp 6.0.3
------------------------------------------------------------

* Fixed 6.0.2's enum checks refusing every value of an enum whose class was never registered, such as an extern enum written by hand in C++ with HX_DO_ENUM_RTTI: a switch on such a value, a typed catch of it or a cast to it threw Invalid Cast. Such an enum takes any enum value again, as it did before 6.0.2, and the enums Haxe generates still check for their own (Haxe's unit.issues.Issue10830)
* Fixed the C++ build tool, built with haxe compile-cpp.hxml in tools/hxcpp, not compiling since 6.0.0: ThreadPool.hx declared the class that ends a compile thread's job before one of its imports, which Haxe refuses with "import and using may not appear after a declaration". The neko build tool, hxcpp.n, was unaffected, and run.n uses a C++ build tool only once one is built, so only rebuilding it failed. CI now type-checks it (libhxcpp #471)
* Fixed a cppia cast to a class or interface whose value goes unused, cast(o, SomeInterface) as a statement, checking nothing under the JIT: a cast that fails ran on, where the interpreter and compiled code throw. Haxe's TestCasts.testInterfaces makes such casts in closures, which the JIT now compiles. The JIT leaves out only the unused casts that cannot fail
* Fixed the collector marking and moving the variables a cppia closure captures in place in the closure: a closure packs its captures at 4-byte offsets, so on 64-bit a String or object captured after an Int, as text in var count = 1; var text = "x"; function() return count + text, sits at an odd multiple of 4, which is undefined behaviour, reported by UBSan, and a fault on a CPU that requires alignment. Each capture is copied out to be marked or visited now, and written back if the moving collector moved it. Interpreted and jitted closures were both affected
* Fixed the cppia interpreter reading an argument's slot in place in the script frame when it fills in the argument's default value, and writing a Float or Dynamic default the same way: a frame keeps 4-byte alignment, so on 64-bit an argument after an Int, as b in f(a:Int, ?b:String = "x"), sits at an odd multiple of 4, which is undefined behaviour, reported by UBSan, and a fault on a CPU that requires alignment. The slots are copied in and out now, as the interpreter's other frame accesses have been since 6.0.0. The JIT, which compiles defaults into the function, was not affected
* Fixed Semaphore.tryAcquire(-1) waiting for ever where any other negative timeout returns at once, so a timeout worked out in whole seconds as deadline - now could wait with no limit once the deadline had passed. It was kept for Haxe 5.0.0-preview.1's Lock.wait() (libhxcpp #461), but preview.1's Lock waits through the runtime's own lock, which still takes a negative timeout as no limit, as Haxe 4's does. Only Haxe 5 nightlies from March to November 2026, which libhxcpp does not support, passed -1 to the semaphore; later ones call acquire() for no timeout. Every negative timeout returns at once now, as with stock hxcpp on Linux and macOS (HaxeFoundation/haxe#13114)
* Fixed a thread spinning on Haxe 5.0.0-preview.1's haxe.atomic.AtomicInt or AtomicBool, as in while (flag.load() == 0) {}, stopping every collection, and so every other thread, for as long as it spun: preview.1 passes the address of an Int field to the _hx_atomic_* functions, which took it as a volatile int *, the runtime's form that never stops. An int * stops for a pending collection now, as Haxe 4's cpp.Pointer has since libhxcpp #455, and the runtime's own spinlocks keep the volatile form (HaxeFoundation/hxcpp#1443)
* Fixed undefined behaviour in HXCPP_GC_MOVING when a compaction moved an object that has an id, as an ObjectMap key does: the move inserted the new address into the id table, then erased the old entry through an iterator found before the insert, which a rehash during the insert leaves invalid. The old entry is erased first now (HaxeFoundation/hxcpp#1468)
* Fixed cpp.NativeSocket's host_to_string_ipv6, socket_connect_ipv6 and socket_bind_ipv6 reading 16 bytes from an address array of any length: a shorter one was read past its end, so it formatted, connected to or bound whatever followed it in memory, and a null one crashed. An array that is not 16 bytes long now gives null from host_to_string_ipv6, as it already did from host_reverse_ipv6, and connect and bind throw "Invalid IPv6 address". sys.net.Host always passes 16 bytes (HaxeFoundation/hxcpp@a8a5724f)
* haxe.Int64.isInt64 is false for an Int now, as on the other targets, in compiled code and in cppia: isInt64(100) was true, and so was isInt64(1.0), since a whole Float boxes as an Int. This changes what code that used isInt64 to accept any integer sees, and it should test Std.isOfType(value, Int) as well. Std.isOfType(value, cpp.Int64) changed with it, as Haxe 4.3 and later implement isInt64 with it, and cpp.Int64Struct.is, which Haxe 4.2 uses. Std.isOfType(value, Int) is still true for an Int64 that fits (HaxeFoundation/hxcpp#1461)
* A thread that allocates or collects inside a GC-free zone while another thread collects, as native code that misses an exit from one can, now ends the program with "Critical Error: Allocating or collecting from a GC-free thread while another thread collects - was ExitGCFreeZone missed?". In a release build it waited for ever, with no message: the collector neither waits for a thread in a zone nor releases it. Debug builds already reported any allocation in a zone (HaxeFoundation/hxcpp#1468)
* Fixed sys.ssl.Certificate.loadFile and loadPath reporting certificates that did not parse as an unrelated mbedTLS error: mbedTLS counts them, and the count was read as an error code, so one threw "ERROR - Generic error" and two a BIGNUM file error. They throw "Could not parse 2 certificates in <file>" now, and for a directory "certificates or files", as mbedTLS also counts a file that holds none (HaxeFoundation/hxcpp@45adede6)
* Fixed cppia's interpreter running a var statement with no declarations, which a malformed file can hold, from the first element of its empty list: undefined behaviour, on which a standard library that checks indexing stops the program (HaxeFoundation/hxcpp@a8a5724f)
* A cppia script reads and writes a host class's static object fields, such as a singleton, a static Array or a static function, directly again below API level 500, which includes Haxe 5.0.0-preview.1, instead of looking each up by name: a loop that reads one host static Array and stores another runs 1.8 times as fast interpreted and 12 times as fast under the JIT. Host statics of other types and object fields already were direct; API level 500 keeps the lookup, which a typed function needs (HaxeFoundation/hxcpp#1365)

libhxcpp 6.0.2
------------------------------------------------------------

* Fixed a typed catch of one enum catching a value of any enum in compiled code, and Std.isOfType(v, SomeEnum), v is SomeEnum and cast(v, SomeEnum) taking one too: a generated enum has no class id of its own, so each of these tested the one that every enum value has. With catch (e:A) before catch (e:B), a thrown B reached the A branch, a catch of A alone caught it, Std.isOfType(B.OnlyB, A) was true and cast(B.OnlyB, A) returned the value instead of throwing. cppia did the same, interpreted and under the JIT, when the type was an enum of the host. Each now compares the value's enum with the one named, as Haxe's interpreter does, so a value of another enum passes to the next catch, Std.isOfType is false and the cast throws. A program that caught every enum with a catch of one of them now sees the others pass it. The check is in the headers, so code compiled against the old ones, such as a prebuilt static library, keeps the old answer until it is rebuilt (libhxcpp #491, HaxeFoundation/haxe#12151)
* Fixed the cppia JIT reading the arguments of a host enum's constructor in place in the script frame, and writing the new value back the same way: a frame keeps 4-byte alignment, so on 64-bit those slots can sit at an odd multiple of 4, which is undefined behaviour, reported by UBSan, and a fault on a CPU that requires alignment. A jitted script reached it by building a host enum value with arguments, HostEnum.With(1), where the frame before them held an odd number of 4-byte slots. The helper now copies the slots in and out, as the JIT's other helpers have since 6.0.0

libhxcpp 6.0.1
------------------------------------------------------------

* Fixed a Bool that a cppia script puts in a Map reading back as 1: the Haxe standard library's setBool for scripts stores it through the Int setter, so read as a Dynamic the value was 1 or 0, Std.isOfType(value, Bool) was false, map.get(key) == true was false and toString printed 1, interpreted and under the JIT, for String, Int and object keys. It is stored as a Bool, as compiled code stores it, so a script now reads true or false where it read 1 or 0 (libhxcpp #485, HaxeFoundation/haxe#13246)
* Fixed a 32-bit float joined straight to a String printing 15 significant digits where a Float prints the shortest digits that read back: "" + bytes.getFloat(0) printed 0.333333343267441, and the same value held in a Float first 0.3333333432674408, which cppia already printed for both. Native code now prints such a float as the Float of its value, so output made that way, Lime's Matrix3.toString among it, can show more digits than it did (libhxcpp #486)

libhxcpp 6.0.0
------------------------------------------------------------

* Updated the cppia JIT's sljit from 0.93 with local patches to 0.95, commit 39c508d1 (2026-09-30) of github.com/zherczeg/sljit, the commit hxcpp vendors (HaxeFoundation/hxcpp#1434), with none of our patches: upstream sljit covers what they fixed (the arm64 load and store base register of libhxcpp #271, MAP_JIT and write protection on Apple Silicon of #266, 16-byte stack alignment at calls on 32-bit x86, the Windows ARM64 cache flush), and the JIT compares Floats with sljit's NaN-aware comparisons instead of patching its argument checks. On 32-bit x86 this changes the calling convention of the script stubs Haxe generates into a scriptable host: CPPIA_CALL, in hx/Object.h, was fastcall there and is now the C convention, as on every other platform, because sljit no longer calls with fastcall. A 32-bit x86 host must be compiled with these headers throughout: object files or static libraries built with an older libhxcpp or hxcpp and linked with this runtime crash when cppia calls into them, interpreted or jitted. A host rebuilt from source, and .cppia files, are unaffected (libhxcpp #419)
* The cppia JIT no longer runs on ARMv5, which sljit dropped: such a build says once that scripts run in the interpreter (libhxcpp #419)
* Builds with the compile cache no longer size the whole cache each time: with 29792 files that took 98 ms to over a second before every build, even one with nothing to compile, and takes 3 to 14 ms now. The cache is trimmed to HXCPP_CACHE_MB at most once in ten minutes (libhxcpp #473)
* Fixed an edit to some of the runtime's headers rebuilding nothing, as when a haxelib git or dev checkout updates: hxcpp.h includes headers, hx/Functions.h and cpp/FastIterator.h among them, that the build tool's depend lists did not name, so neither the objects compiled with them nor the compile cache were checked against them, and a stale precompiled header stopped clang builds. Every header hxcpp.h and the runtime include is listed now, and CI checks that it stays so (libhxcpp #469)
* Fixed three build tool settings that did nothing or failed: a file with its own cxx_standard in a group with a precompiled header failed to compile (C2855 on MSVC), an <nvcc/> group was given the host compiler's flags because its tag was compared instead of set, and -DNDKV20 and up were ignored, so the newest NDK was used instead; an ANDROID_NDK_ROOT that is already the requested version is used as it is. An NDK without meta/platforms.json no longer stops the build with "Invalid field access : toString" (libhxcpp #472)
* Fixed the build tool reusing stale objects when a define that changes how files compile was switched without the compile cache: only defines containing hxcpp, and a few others, were compared, so adding -D CPPIA_NO_JIT to a scriptable build failed to link, removing it linked a host without its JIT, and ABI, OBJC_ARC, STDLIBCPP and the others like them did nothing until the objects changed. Each now rebuilds what it affects (libhxcpp #470)
* Fixed the build tool linking a stale object and exiting 0 when a compile failed and its old object could not be deleted, as when it is read-only or another process has it open, and hanging when a compile thread exited, as with HXCPP_EXIT_ON_ERROR on a compile error, or with an error such as two optimisation tags on one file. Both fail the build now, and HXCPP_EXIT_ON_ERROR works as a -D define, not only from the environment (libhxcpp #471)
* Fixed cppia's adoptInstances moving instances that code then used with the wrong layout: a class whose methods changed order or number moved, so old code still running called its moved instances by the old vtable slots, reaching another method or crashing, and a class moved while a field could hold an instance of a class that stayed, which new code read past its end. Such classes keep their instances now, and the report says why: methods must be the same, with the same argument and return types, in the same slots, and so must the script interfaces a class implements, fields compare their types by name, and a class stays with the classes its fields can hold (libhxcpp #464)
* Fixed malformed cppia files crashing the host instead of failing to load: a MAIN in a module with no types, an unknown script enum constructor or one called with the wrong number of arguments, two classes with one type id, a string constant or file id past the string table, which grew the table to it, an enum parameter index past the value, break or continue outside a loop under the JIT, and a super constructor call to a class other than the super class. Each fails to load, or is read safely (libhxcpp #467)
* Fixed cppia's interpreter and JIT giving different results for array builtins, both of them now matching C++: under the JIT, a[i] += x and the other compound assignments on an Array<Dynamic> stored x alone, a[i]++, insert and toString on one did nothing, a Bool stored in an Array<Any> became an Int, bitwise compound assignments on an Array<Null<Int>> did nothing, an Int array read out of range as a String gave "null", and ++d[i] on a Dynamic as a statement decremented. Interpreted, a typed indexOf or lastIndexOf used as a Float gave 0, and join, toString and the iterators used as a statement did not run (libhxcpp #468)
* Fixed two counts with HXCPP_GC_INCREMENTAL: Gc.memInfo64(MEM_INFO_LIVE) after an incremental cycle reported every used row as live, several times the bytes really live, where it is meant to report the last full reclaim, and Gc.trace with a cycle part done counted only the objects the cycle had not marked yet. MEM_INFO_LIVE changes only with a full reclaim now, and Gc.trace starts the cycle again, as __hxcpp_gc_census does (libhxcpp #453)
* Fixed a cpp.Pointer field, or a pointer boxed in a Dynamic, letting what it points into be freed when it points further in than 64 bytes, or 32 on 32-bit, as cpp.Pointer.arrayElem(a, 100) does: the fix for Haxe 4's AtomicInt kept only what a stack word would keep. A pointer field keeps its whole allocation now, large ones included, and pins it under HXCPP_GC_MOVING (libhxcpp #451)
* Fixed cppia hanging or crashing when several threads asked Std.isOfType about script objects, or cast them to host interfaces, at once: each question about an interface a class did not implement inserted into that class's table, unlocked, while other threads searched it. Loading modules on several threads at once could likewise fail with "No base defined for non-interface", or hang, as each load inserted the host class names it missed into a map the others walked. Both are only read after they are filled now (libhxcpp #466)
* Fixed Semaphore.tryAcquire with a negative timeout waiting for ever, as tryAcquire(deadline - now) does once the deadline has passed: since the fix for Haxe 5's Lock.wait() (libhxcpp #420), any negative timeout meant no limit. Only -1, which Haxe 5.0.0-preview.1's Lock.wait() passes for no timeout, waits with no limit now, and any other negative timeout returns at once, as 0 does (libhxcpp #461)
* Fixed 32-bit Windows programs stopping with "Bad local allocator - requesting memory from unregistered thread!" when the process had used 64 TLS slots before the runtime started, as a host with many DLLs, or a late-loaded hxcpp DLL, can: the collector read its per-thread context from the thread's inline TLS slots, of which there are only 64. Later slots are read with TlsGetValue, as on x64 (libhxcpp #458)
* Fixed Windows programs not starting on Windows 8.1, Server 2012 R2 and Windows 10 before 1607 with a missing entry point, HXCPP_WINXP_COMPAT or not: every program imported GetThreadDescription and SetThreadDescription, which those lack. They are looked up when used now, and where they are missing a thread's name is null and setting it does nothing (libhxcpp #456)
* Fixed Sys.sleep, Sys.command and Sys.getch ending the process with "GCFree Zone mismatch" when called inside a GC-free zone the caller had entered, as with cpp.vm.Gc.enterGCFreeZone around a blocking call: they left that zone themselves, so the caller's own exit failed. They keep the caller's zone, as Mutex, Lock and Semaphore do. CFFI's gc_safe_point, between gc_enter_blocking and gc_exit_blocking, no longer pauses as if outside the zone, which ended the process with "Bad Allocation while collecting" or waited for ever (libhxcpp #457)
* Fixed a data race in the HXCPP_GC_GENERATIONAL write barrier, which ThreadSanitizer reported when two threads stored into one old array at once: the barrier read an object's mark byte while another thread set the remembered bit in it, and the young log's count was shared the same way. Both are atomic accesses now, as cheap as before where they compile to plain loads
* Fixed a cppia class that implements both a script interface and a host interface, such as haxe.Constraints.IMap, calling the wrong method or crashing: the script interface's first method that the host does not know got the slot of the host's last interface method, so both were stored in one slot. Script interface methods are numbered after the host's now (libhxcpp #462)
* Fixed a thread spinning on Haxe 4's haxe.atomic.AtomicInt, as in while (flag.load() == 0) {}, stopping every collection, and so every other thread, for as long as it spun: the atomic operations were not safe points, so a collection waited for it, and it waited for a flag the collecting thread would set afterwards. They stop for a pending collection now, as Haxe 5's AtomicInt and Mutex.tryAcquire do, and so do the AtomicObject operations (libhxcpp #455)
* Fixed trace, Sys.print and Sys.println stopping every thread when stdout blocked, as it does for a pipe nobody reads, a slow log reader or a Windows console with text selected: they wrote outside a GC-free zone, so the next collection on any thread waited for the blocked write, and every other thread waited for the collection. On Windows, Process.stdin.close() did the same while another thread was blocked writing to the child, and waited itself until the child exited. They write in a zone now, and stdin.close() cancels the writes in progress before it closes, as Process.close() does (libhxcpp #454)
* Fixed a finalizer set with cpp.vm.Gc.setFinalizer that takes a Mutex ending the process with "Bad Allocation while collecting - from finalizer?", even with the lock free: finalizers run on the collecting thread inside the collection, and Mutex's uncontended path stopped there for the collection as if it were another thread. The collecting thread passes that stop now, so a finalizer can take a Mutex, as with stock hxcpp. A finalizer still must not allocate (libhxcpp #452)
* Fixed exceptions under the cppia JIT running on past the throw, or skipping the script's catch, when they came from a native helper of the jitted code: a Dynamic field or index updated with +=, -= and the others, Dynamic + Dynamic, ++ and -- on a Dynamic, a Dynamic or host ArrayAccess index, the typed array setters and increments, Array<Any> stores, string iterators and enum construction. Some of these caught the exception and the jitted code never looked, so it ran on and, if it allocated, could free the exception before the catch got it, crashing the next call; the rest let it unwind through the jitted frames, past the script's catch to the host's, or out of the process. Each now catches, the jitted code checks after each call, and the collector keeps a caught exception until it is handled. MSVC builds now compile with -bigobj, as debug builds already did (libhxcpp #465)
* Fixed three cppia array builtins writing to the wrong memory: under the JIT, a[i]++ or --a[i] whose result was used as a Float stored that result through whatever the third argument register held, corrupting the array or memory near it, and a typed push made room before running its argument, so an argument that grew the same array had the value stored past its buffer. Interpreted, a[i] = rhs and a[i] += rhs found the element before running rhs, so an rhs that grew the array stored into the old buffer, and a[a.length] = a.length stored the length after the store. The interpreter and the JIT now agree, and match the other targets (libhxcpp #463)
* Fixed HXCPP_GC_MOVING, and HXCPP_GC_DEBUG_ALWAYS_MOVE without generational, corrupting live objects after a collection that ran out of blocks to move into: the block it was emptying kept, in part, the start bits of the objects it had moved out, and a stale stack word holding one of their old addresses had a later collection take the moved header for an object of 254 rows and mark rows past the block's row table, over the objects in its first rows. The start bits go as the objects move, and a moved header is never taken for an object (libhxcpp #450)

libhxcpp 6.0.0-rc.3
------------------------------------------------------------

* Fixed a collection that could fault in a marking thread, or write a mark byte into a thread's stack, in a program with a class that has a dynamic method. A class's registration copies its vtable from an instance made on the stack, whose constructor gives each dynamic method a default closure holding that instance; a stale word a stack scan found could reach the closure, and marking it followed the stack address as if it were an object. The default closure now marks only what the collector made. The telemetry test crashed this way on Windows x64 every run, and stock hxcpp does too
* Fixed a Haxe 4 haxe.atomic.AtomicInt kept in a field reading freed memory after a collection: Haxe 4's AtomicInt on C++ is a cpp.Pointer into a one-element array nothing else holds, and the collector ignored cpp.Pointer fields, so it freed the array (HaxeFoundation/hxcpp#1225; Haxe 5 changed AtomicInt instead, in HaxeFoundation/haxe#12236). A cpp.Pointer field, or a pointer boxed in a Dynamic, now keeps what it points into in the GC heap, as a pointer on the stack does, and pins it under HXCPP_GC_MOVING. Of 10,000 atomics in fields, 9,999 read freed memory after a collection and none do now
* Fixed HXCPP_GC_INCREMENTAL failing to compile ("Incremental GC requires regenerated C++") with libhxcpp installed from a release, 6.0.0-rc.2 among them: the release workflow rewrote extraParams.hxml with the version and dropped its other line, the macro that turns on the generated write barriers the incremental collector needs. Only the version lines are rewritten now
* Fixed a change of link flags or libraries alone leaving the program as it was: the build tool linked again only when an object or library file had changed, so -D HXCPP_LINK_STACK_SIZE, HXCPP_LINK_NO_MEMORY_GROWTH, HXCPP_LINK_NO_EMBIND or HXCPP_LINK_NODERAWFS on an Emscripten build, which change nothing that is compiled, or a flag or library added to a target in Build.xml, did nothing until the objects changed. The flags, libraries and library paths are now part of what a link is checked against, so each program links once more after updating
* Fixed an Emscripten build failing to link (undefined symbol: __wasm_lpad_context) when -D HXCPP_LINK_NO_EXCEPTIONS was added to a project built before without it: the define also compiles without -fwasm-exceptions, but the build tool took every HXCPP_LINK_ define for a link option and compiled nothing again. It recompiles now, and once back without it
* Fixed `haxelib run hxcpp defines` failing with "Could not read" from any folder but tools/hxcpp: it opened the build tool's sources by name, relative to the caller's folder. It lists the defines the build tool reads again
* Fixed an ARM64 Windows build with HXCPP_MSVC_VER naming the Visual Studio to use: on an x64 machine the setup looked for vcvarsx64_arm64.bat, which Visual Studio calls vcvarsamd64_arm64.bat, and stopped, and on an ARM64 machine it found the ARM64 script and then ran the x64 one, compiling for x64. It runs the ARM64 script for the host
* Fixed a build whose strip or manifest step failed after the link succeeding when run again, with the output unstripped or without its manifest: the link was recorded as done before those steps ran, so the next build had nothing to do. A failure after the link now forgets it, and the next build links again
* Each thread object no longer holds a 64 KB buffer below API level 500: only Haxe 5's hx::thread::Scratch uses it, yet with Haxe 4 every Haxe thread kept one while it ran, and so did every native thread that asked for its sys.thread.Thread, for as long as Haxe's own thread list holds it, which for a native thread is until the process ends
* Fixed Socket.select returning at once with nothing ready for a timeout past 2^31 seconds, Math.POSITIVE_INFINITY included: the timeout overflowed an int of seconds. It is capped at 10^8 seconds (over three years), past which macOS' select fails, and a NaN timeout waits for nothing. Windows' Poll, which takes the same timeout, is fixed with it
* Fixed Sys.sleep returning at once, or after a much shorter time, for a duration that did not fit the native call: on Windows from 2^32 milliseconds, about 49.7 days, and past 2^31 seconds elsewhere. Sys.sleep(Math.POSITIVE_INFINITY) returned at once instead of sleeping for good. A long sleep goes in parts that fit
* Fixed Lock.wait, Semaphore.acquire, Semaphore.tryAcquire with a timeout and a blocking Deque.pop ending the process with "GCFree Zone mismatch" when called inside a GC-free zone the caller had entered, as with cpp.vm.Gc.enterGCFreeZone: when they blocked they left that zone, so the caller's own exit failed. They keep the caller's zone, as Mutex and Condition already did
* Fixed Mutex and Condition ending the process with "Bad Allocation while collecting" when a thread used them inside a GC-free zone it had entered, as with cpp.vm.Gc.enterGCFreeZone, while another thread collected. Their uncontended paths stop at a pending collection, and that stop paused the thread as if it were outside the zone; between collections it could instead wait for ever for a release the collector never sends to a thread in a zone. A thread in a zone is already safe, so cpp.vm.Gc.safePoint and those stops now do nothing there
* Fixed a malformed cppia file that calls the super constructor of a class with no constructor, in it or in a script class above it, crashing the loader, which read the constructor through a null pointer. It fails to load with "Super constructor call on a class with no constructor". The fuzz job found it (libhxcpp #257)
* Fixed a malformed cppia file whose constructor was a bare return or, in an interface, had no body loading and then crashing: a super call into it crashed the loader, and a new of its class crashed when it ran, through the constructor's missing function. It fails to load with "Constructor is not a function" (libhxcpp #257)
* Fixed a malformed cppia file that makes a new instance of a script interface loading and then crashing when it ran, interpreted and under the JIT: an interface has no host base to make the object from. It fails to load with "Could not link new" and the interface's name, as for a type with nothing to construct (libhxcpp #257)
* Fixed a malformed cppia file whose dynamic function was a bare return loading and then crashing, at the next collection after its class booted or when it was called, interpreted and under the JIT: its value was a closure of no function. It fails to load with "Dynamic function is not a function" (libhxcpp #257)
* Fixed _hx_gc_freeze copying none of a string of 4,000 bytes or more with HXCPP_GC_NURSERY, so the frozen string read past its copy: the size of a large allocation in the nursery was taken as 0 when its header had a flag, as a long string's hash slot or UTF-16 text sets

* Fixed the collector freeing large buffers that the memory of a CFFI abstract made with create_abstract pointed to, and crashing: the collector sorts the large allocations into an index on the first lookups of a collection, and the marking threads, which mark an abstract's memory conservatively, could build it two at once. One thread builds it now. In a test holding 20,000 buffers through 8,000 abstracts, 10 to 14 collections in 16 lost buffers or the process crashed

* Fixed a weak map's toString calling toString on keys the collector had already freed, and on whatever had taken their memory, which could crash: a collection during the walk, which allocates as it goes, unlinked the entries whose keys had died, and the walk went on from its entry's next, which still led to them. A weak map now holds its keys and values while a walk is on them, and lets them go at the next collection after it
* Fixed *= and -= on an element of an Array<Int> under the cppia JIT giving -2147483648 when the result passed the Int range: the JIT did them in Float arithmetic and converted back, where compiled code and the interpreter wrap, so a hash kept in an array, h[i] *= 31, went wrong once it overflowed
* Fixed cppia negating an Int as a Float wherever the result was not used as an Int, interpreted and under the JIT: -x with x = 0 printed as "-0", -(-2147483648) gave 2147483648 instead of wrapping, and Type.typeof gave TFloat, as Dynamic, in a String or as a Float
* Fixed interpreted cppia giving contains and remove on an Array<Any> as an Int where they became Dynamic or a String: "" + a.contains(x) was "1" and Std.isOfType(a.remove(x), Bool) false. The fix for the typed arrays had missed Array<Any>'s builtins
* Fixed concat with a null array under the cppia JIT ending the process where it throws Null Object Reference (with HXCPP_CHECK_POINTER, or HXCPP_CATCH_SEGV as the Cppia host has), on typed arrays and Array<Any>: the native call had no exception bridge. The script catches it, as it does interpreted
* Fixed loading a cppia module crashing with HXCPP_GC_MOVING when a collection that moved objects came while the module was making its types: updating the loading module's pointers read the types not yet made
* Fixed the heap growing to twice its working target, and with more churn to hundreds of megabytes, when a program churned objects bigger than a line (128 bytes) with little of them live. A collection that started because no free block could take an allocation counted the free rows of blocks that bigger allocations had already taken and filled as rows in use, so the heap looked full and its target doubled at every other collection, and the groups given back in between were faulted in again. Churning 2,000,000 Bytes of 2,000 bytes with 64 kept reserves 20 MB instead of 41 MB, the same churn of 2,000-character strings after it 20 MB instead of 83 MB (896 MB with HXCPP_GC_MOVING), and churning 200,000 such Bytes takes 16 ms instead of 91 ms (median of 5 processes); a program that churned 1,000 to 2,000-byte Bytes, strings and arrays peaked at 26 MB to 48 MB instead of 187 MB to 896 MB (libhxcpp #256)

libhxcpp 6.0.0-rc.2
------------------------------------------------------------

* Added adoptInstances to a loaded cppia module: called with the module it replaces, before that one is released, it moves the live instances of each of the old module's classes onto the new class of the same name when the two lay out their fields the same way, so code reloaded into a running process reaches objects made before the reload. Calls on them run the new code, through interfaces and dynamic calls too, and Type.getClass gives the new class. It returns a row for each old class with live instances: how many moved, and for a class whose fields changed, which field differs. Bound methods and closures made before keep the old code. See docs/CppiaModuleRelease.md (libhxcpp #265)
* Fixed the incremental collector (HXCPP_GC_INCREMENTAL) freeing a thread object's arrays while the thread was being created, as the gc stress test's verifier caught on Windows. A slice could find the new object on the stack while its first array was being allocated, and the cycle could end before the constructor's barrier, with the arrays stored after that unscanned. The arrays are now made in a mutation scope, which the stop that finishes a cycle scans again
* cpp.encoding.Utf8.decode replaces each malformed UTF-8 sequence with U+FFFD instead of throwing, with smart strings or without. Haxe 5's Bytes.toString and getString decode with it, so they threw for bytes that Haxe 4's, which go through String::create, decode with U+FFFD in the same places. Valid input still takes the decoder that counts first; only malformed input takes the replacing one. Utf8.codepoint still throws
* Fixed String::utf8_str into a view, at API level 500, writing the bytes and then throwing when the view had room for them but not the terminator. It returns false before writing anything. It also stopped a UTF-16 string at its first NUL, which is a character, and reported that length (libhxcpp #408)
* Fixed String::create from a UTF-16 view, at API level 500, completing a high surrogate at the end of the view with the unit after it. The view bounds it: a high surrogate the view does not complete throws Invalid UTF16, as a broken pair inside it did (libhxcpp #412)
* Fixed cpp.encoding.Utf8.encode returning a null array for the empty string, at API level 500 (libhxcpp #406)
* Fixed cpp.encoding.Utf8.encode writing bytes for a code point that is no Unicode scalar value, a surrogate or one past U+10FFFF, which UTF-8 cannot hold and the UTF-16 encoder refused. Both encoders, and both getByteCount, throw for one before writing anything, at API level 500 (libhxcpp #407)
* Fixed Haxe 5's Bytes.ofString keeping an array of three bytes for each unit of a string that was not all ASCII: cpp.encoding.Utf8.encode allocated for the worst case and only shortened it, so a megabyte of ASCII with one other character held 3 MB. It counts the bytes and allocates them exactly (libhxcpp #405)
* Fixed a malformed cppia file that calls a static function on a host interface crashing the loader: it looked the function up in the interface's script glue, which an interface does not have. The fuzz job found it
* Sped up joining an Array<Int>, which made a String for each element and then joined those. The digits go straight into the result, so joining 8,192 integers 200 times takes 41 ms instead of 53 ms, what writing them with std::to_chars takes (libhxcpp #415)
* Fixed Gc.memInfo64(Gc.MEM_INFO_CURRENT) leaving out most of what was allocated since the last collection: a block taken from the free list without the lock, which is the usual way, was not counted until the next collection. Retaining 2 MB of arrays showed 90 KB more (libhxcpp #414)
* Fixed Date.now() on Windows going back to 1902 after January 2038, x64 builds too: the seconds since 1970 passed through a long, which is 32 bits on Windows (libhxcpp #413)
* Added timedWait to hx::thread::ConditionVariable, which Haxe 5's sys.thread.Condition.timedWait calls: with the Haxe nightly, every program that used Condition failed to compile. It returns true once a signal or broadcast came and false when the time ran out, and it waits out the wakeups MSVC's timed waits give just before the deadline with nothing signalled
* Fixed an exception from blit, setSize or resize under the cppia JIT ending the process instead of reaching the script's catch, on typed arrays and on Array<Dynamic>: their native calls had no exception bridge. The script catches it, as it does interpreted and in compiled code (libhxcpp #404)
* Fixed resize() and cpp.NativeArray.setSize() on an Array<Dynamic> under the cppia JIT evaluating the array expression twice, so a call in it ran twice and the array it returned the second time was the one resized. The JIT evaluates it once (libhxcpp #411)
* Fixed indexOf and lastIndexOf on an Array<Dynamic> under the cppia JIT ignoring fromIndex: the JIT never generated it, so a call or exception in it was lost too. The search starts from it, as it does interpreted and in compiled code (libhxcpp #410)
* Fixed reverse() and resize() on an Array<Dynamic> in interpreted cppia doing nothing: the interpreter had no case for them, and resize never evaluated its argument. They reverse and resize the array, as they do under the JIT and in compiled code (libhxcpp #409)
* Added HXCPP_PROGRESS_PERCENT, which shows a group's compile progress as a percentage of its files, [42.5% ], instead of a count, [425/1000]
* Fixed a program on Linux with glibc staying as large as its largest burst of large allocations, such as the files a game reads while it loads: glibc keeps a freed buffer's memory in its heap unless it had mapped the buffer on its own, and once a buffer mapped on its own has been freed it stops mapping those of that size or less, up to 32 MB. The memory of the large buffers a collection freed then stayed the process's. The collector now trims the C heap once 16 MB has been freed to it, on the thread that frees the buffers. A program that dropped 384 MB of 4 MB buffers stayed at 396 MB resident and now returns to 12 MB
* Fixed a native extension that includes hx/CFFI.h before hx/CFFIPrime.h, as SteamWrap does, failing to compile with hxs_encoding, hxs_utf16 and alloc_hxs_utf8 not declared: CFFI.h included first declares the CFFI API without HXCPP_PRIME, so without the Prime string functions that the ordinary wrapper of a DEFINE_PRIME function now uses. CFFIPrime.h declares them then
* Made the collector's thread context on Linux a __thread pointer, read with one load from the thread pointer, instead of a call to pthread_getspecific each time an allocation leaves the inline path or a String or number is boxed. It was 3 to 4% of an OpenFL game's main thread. HXCPP_PTHREAD_FAST_TLS keeps pthread_getspecific (libhxcpp #429)
* Fixed a call on a null Array<Dynamic> in cppia ending the process under HXCPP_CHECK_POINTER: push, contains, remove, indexOf, lastIndexOf, join, toString, sort, insert and unshift used the array without checking it, interpreted and under the JIT. They throw Null Object Reference, as a typed array's calls and the other Array<Dynamic> calls do
* Fixed the 32-bit x86 collector missing live objects held only in EBP when frame pointers are omitted. It now captures EBP with the other callee-saved registers; the lost strings in the Linux 32 CFFI tests were one consequence (libhxcpp #430)
* Fixed GCC TSan builds reporting allocator races because a Clang sanitizer annotation also disabled instrumentation of the block-claim atomics on newer GCC. GCC keeps those atomics instrumented, without adding suppressions, and the Linux 32 and TSan jobs run on ubuntu-latest again (libhxcpp #430)
* Fixed the fuzz job failing to find libFuzzer on Ubuntu 26.04 with Clang 21, whose reported runtime directory differs from the compiler-rt package's lib/linux directory. Setup and the fuzz build now check both locations for the native archive
* Haxe 5 preview tests run in their own workflow, so their failures remain visible separately from the stable Haxe 4 runtime checks
* Added HXCPP_PGO, profile-guided optimisation with MSVC, GCC and Clang: -D HXCPP_PGO=generate builds a program that counts what it runs, and -D HXCPP_PGO=use builds it again from what a run counted, with link-time optimisation. On a replication benchmark it took a further 4 to 29% off with MSVC, 19 to 43% with GCC and 12 to 46% with Clang. See docs/ProfileGuidedOptimisation.md
* Fixed HXCPP_OPTIMIZE_LINK builds with Clang on Linux failing to link ("file format not recognized"): objects were compiled with -flto and linked without it, which GCC's linker plugin covered for, on one thread, and Clang's bitcode objects did not. Programs and shared libraries now link with -flto
* Fixed an MSVC build with HXCPP_OPTIMIZE_LINK failing after any change (C1382, then LNK1257) until its objects were deleted: a group's PCH is rebuilt whenever one of its files compiles, and the link checks each object against the PCH it was compiled with. When the PCH is rebuilt under link-time code generation, the rest of the group is compiled against it too
* Fixed the incremental collector (HXCPP_GC_INCREMENTAL) freeing items still in a sys.thread.Deque of more than 256 items, as the gc stress test's verifier caught about once in 75 runs: a cycle scans a long array in chunks, and the runtime's Deque moves its items itself, when a pop compacts the queue and when a push at the front makes room, which could carry items no chunk had reached into chunks already scanned. Those moves now have the queue scanned again, as Array's own moves do (libhxcpp #424)
* Fixed hxcpp.gc.Incremental.getStats() returning null for six of its twelve counters when read by name, such as active and requestedSlices: they were fixed fields out of hash order, which a read by name searches. Printing the object and Json showed them, as those use the field's own name (libhxcpp #372)
* The incremental collector no longer stops for a full reclaim every 15 collections, which took 5 ms on a 120 MB heap and 17 ms on an 800 MB one. Slices sweep a share of the blocks each collection instead, a finished cycle counts rows and leaves the sweep to the zeroing thread and the allocator, and a slice looks at the clock after each large job (libhxcpp #372)
* Fixed the incremental collector doing no incremental work for a program that allocates mostly array storage, such as Bytes: a slice was skipped inside a mutation scope and a cycle could not finish in one, so every collection was a full stop. Slices run there now, and the stop that finishes a cycle scans the holders of open scopes again (libhxcpp #372)
* The incremental collector (HXCPP_GC_INCREMENTAL) costs far less and stops for less. Each cycle is paced from the last one, starts as late as it can finish inside the free space the stop-the-world collector would spend, and spaces its slices by allocation as well as time. The collecting thread marks too, a slice no longer waits for a marker the scheduler has not run or for the zeroing thread, and an array's chunks are marked in parallel. On gc_pauses it went from 78% slower than the default collector to 9%, and the slowest 0.1% of work units from 2.8 ms to 0.9 ms (libhxcpp #372)
* Fixed a thread that throws while the process exits crashing it on musl, as one with a failing cpp.Lib.load did about once in 800 exits on Alpine: libgcc's unwinder frees the table it finds frames in when the library finalizers run, and other threads still ran Haxe code then. The exit now parks every other thread that runs Haxe code, at its next safe point or as it leaves a GC-free zone, waiting up to 100 ms for one in a loop that does not allocate. A thread let go during the exit stays parked instead of ending (libhxcpp #423)
* Fixed push of an Array<T> of a type parameter, taken as a value, in programs built with Haxe 5: the generated call to push_dyn() did not compile, as it named no element type, and the closure it makes did not mark its array, so the array could be collected while only the closure held it. push_dyn defaults to Dynamic, and its closure marks, visits, hands back and compares its array as the other closures of a cpp.VirtualArray do
* Fixed weak references to a method closure, and to adapters around one, being cleared while the receiver lived in programs built with Haxe 5: Haxe 5 generates a member closure as a callable that holds its receiver but gives no handle, so the collector could not reach the receiver from it. A callable now hands back the one object it visits, as the closures of Haxe 4 handed back their receiver, and local functions still give none, so what they capture does not keep them
* Fixed Lock.wait() returning false at once, without waiting, in programs built with Haxe 5: its Lock is a Semaphore, and wait() passes its default timeout of -1 to Semaphore.tryAcquire, which polled for a negative timeout since #122. A negative timeout now waits until the semaphore is released, as Lock.wait has always done; NaN still polls
* Fixed an array drained by pop, shift, remove or splice keeping the storage it had grown to for as long as it lived. In programs built with Haxe 5, whose sys.thread.Deque is an Array that pop shifts, a thread mailbox that once held a million messages held 8 MB, as the runtime's own Deque did before 6.0.0. An array left under a quarter full now gives back half its storage or more, keeping 16,384 slots
* Fixed cpp.encoding.Utf8.decode accepting malformed UTF-8 when strings are not smart strings (disable_unicode_strings): the bytes were copied without being read. They are still copied as they are, but malformed input throws, as it does with smart strings
* Fixed Bytes.ofString throwing Invalid UTF16 for a string with a lone surrogate, such as half of a pair that substr split, in programs built with Haxe 5: its Bytes.ofString calls cpp.encoding.Utf8.encode, which read the string as UTF-16 bytes, where a surrogate must be paired. Utf8.encode and Utf8.getByteCount now take a lone surrogate in a string as U+FFFD, as Bytes.ofString, urlEncode and utf8_str() do with Haxe 4 since #110; Utf16.codepoint, which reads bytes, still throws
* Fixed an extern function used as a value, such as cpp.NativeProcess.process_stdout_read in an array, becoming the Bool true: the generator names the C++ function, which converted to Dynamic through bool. Calling it returned null with Haxe 4 and threw Null Function Pointer with Haxe 5. Such a function is now a function value that calls it, and a Haxe 5 variable of the function's type takes it as well
* Fixed programs that use sys.ssl without sockets failing to link on Linux with an undefined reference to hxcpp_alloc_kind: hxcpp_std, linked a second time after hxcpp_ssl, came after the runtime's second copy. The runtime is linked once more after all the libraries linked twice, which keep their order
* Fixed closing, reading or polling a socket handle that a library made in stock hxcpp's layout, as CrossByte's accept does, reading past the handle: the runtime took its own wrapper's later fields from it, and a close wrote through what followed it in memory. Only the descriptor is read from such a handle, and the runtime's wrapper no longer shares its name, and with it its vtable, with a library's
* Fixed cpp.net.Poll on Linux, macOS and the BSDs never reporting a socket ready when its handle was a library's, as CrossByte's accepted connections are, and it had the descriptor of one the poll had registered and that was since closed: such a handle has no serial to tell one socket from the next, so the registration was taken to carry over, where the kernel had dropped it at the close. CrossByte's HTTP/1, HTTP/2 and PHP servers stopped hearing from new connections. A library's handle is registered again at each prepare
* Fixed a map that two marking threads marked at once being left unable to fold its buckets: the marker counted itself as a walk over the map without a lock, so the count could stay above zero. Marking no longer counts as a walk, as folding only happens after it (follow-up to libhxcpp #204)
* Fixed the moving collector storing a moved object's new address as a pointer at an address only 4-byte aligned, which is undefined and which UBSan reported once string data stopped being 8-byte aligned. The address is copied in and out
* Fixed generated field lookups, and the runtime's own, reading past the end of a field name shorter than the name they compared it with: HX_FIELD_EQ compared the whole literal, terminator included, without checking the length, which ASan reported once string data stopped being padded to 8 bytes. It compares the length first, as HX_QSTR_EQ does (libhxcpp #257)
* Fixed a malformed cppia file with a local variable or a return outside any function, as a static var's initial value, crashing the loader, which read the function's frame layout through a null pointer, or, for a declaration, writing before the frame when it ran. It fails to load with "Local variable outside a function" or "Return outside a function". A class's `__init__`, which cppia runs as an expression rather than a function, now has a frame of its own, so locals declared in it get their own slots (libhxcpp #257)
* Fixed a malformed binary cppia file with an op number past the last op being read as an op, which is undefined. It fails to load with "Unknown op" (libhxcpp #257)
* Fixed a malformed cppia file whose function body was some other expression being run as a function. It fails to load with "Function body is not a function" (libhxcpp #257)
* Fixed the fields and text of a Date whose time is not a number, or past what a year in a tm holds, converting the time to whole seconds, which is undefined. Such a time gives the fields of the epoch (libhxcpp #257)
* Fixed the runtime not compiling at API level 500, which Haxe nightly builds use: a cppia module's release function defined only the __run that level 500 removed, and VirtualArray's closures compared arrays with a != that C++20 finds ambiguous
* Fixed converting a weak map to another value type losing live keys, about one in five in a map whose keys had mostly died: a collection during the conversion folded the map's buckets (#204), moving entries into buckets the conversion had already passed. A collection now leaves the fold to a later one while anything walks the map, which keys(), values(), toString and conversion do (libhxcpp #204)
* Fixed the moving collector (HXCPP_GC_MOVING) giving the whole heap back on Gc.run(true) and whenever the allocator's free list filled, as the other modes stopped doing in #230 and #231: a heap with a small live set stayed near 9 MB and collected far more often, and Gc.run(true) shrank it to 1 MB. Only Gc.compact() releases everything now; the collector still moves objects on those collections (libhxcpp #231)
* Sped up converting a Float to a String, which rounded it with printf to 15, 16 and 17 digits and read each back with strtod to find the shortest digits that read back. Grisu3 finds them with integer arithmetic, and the old search does the doubles it cannot decide, about 0.5% in Loitsch's measurements. The text is the same for every value: Std.string on Floats went from 996k to 8.8M conversions a second (libhxcpp #390)
* Fixed a thread whose cpp.Lib.load was failing crashing the process at exit on Windows, about once in a hundred exits: a failing load reads haxelib's files to look further, and exit frees the C runtime's table of open files while other threads still run. The loader reads them with Win32 calls instead (libhxcpp #371)
* Fixed Gc.trace with path printing overflowing the native stack on a deep graph, as it marked by recursing all the way down: it now recurses 256 objects deep, and paths below that start with "... + higher". It also counts instances that are large allocations and instances with no object fields, which it missed, and prints paths through large objects from their root (libhxcpp #389)
* Fixed val_buffer losing the text of a value after a NUL character: it measured the UTF-8 text with strlen. It now appends the text's full byte count (libhxcpp #393)
* Fixed Date's local fields keeping the previous time zone after the zone changed: the last time converted is cached per thread, and the cache was keyed by the time alone, so a date read before the change read the old zone until another time was converted. The cache now also keys on the zone the C library has, and Sys.putEnv("TZ") applies the new zone at once, where localtime_r and the Windows CRT had kept the old one until something called tzset (libhxcpp #392)
* Fixed cpp.NativeFile.file_open with an exclusive-create mode such as "wbx" truncating a file that exists on Linux, macOS and other POSIX systems: files are opened with open(2) to make them close-on-exec, and the mode was mapped without O_EXCL. Such a mode now fails on a file that exists and leaves it as it was, and x without w fails too (libhxcpp #391)
* Sped up byte-wise reads from TCP sockets, such as Socket.input.readLine and readUntil, which called recv for every byte, in a GC-free zone of its own. Reading one byte now takes what else the kernel already holds, up to 4 KB, and every other read, select, fast select, both Poll calls and TLS take those bytes first, so blocking, timeouts, nonblocking reads, end of stream, shutdown and reads from several threads behave as they did. Reading 128 KiB of 128-byte lines with readLine went from 78 ms to 2.0 ms; through a 16 KiB BufferInput it takes 0.8 ms (libhxcpp #338)
* cpp.net.Poll keeps its registrations in the kernel, with epoll on Linux and Android and kqueue on macOS, iOS and the BSDs, so an events call costs what is ready instead of every socket registered: poll() looked at all of them on every call, 0.3 ms a call for 4,096 idle sockets on Linux. prepare tells the kernel only what changed since the last one, and the results are as before, including a socket closed after prepare reported as ready to read and write. Where the kernel will not make a queue, and on Emscripten, Poll uses poll() as before. Windows keeps select, which WSAPoll did not beat: at 1,024 idle sockets it took 0.12 ms a call and WSAPoll 0.71 ms (libhxcpp #320)
* Sorting an array of Ints, Floats or other plain values with a comparator no longer holds a box for every element for the whole sort. An array past 16,384 elements sorts runs of that size, each through boxes as before, and merges them, boxing each value as the merge reaches it, so the boxes alive at once are those of one run. Sorting 200,000 Ints (sort_int) peaks at 29.6 MB instead of 32.4 MB (stock hxcpp 4.3.53: 28.2 MB) and runs 1.19x faster (libhxcpp #256)
* String data no longer starts 8-byte aligned. Objects and data that hold doubles or atomics need the alignment and text does not, and a short string could take 4 bytes of padding. map_string, which keeps 400,000 String keys built at runtime, peaks at 117 MB instead of 132 MB (stock hxcpp 4.3.53: 110 MB; what is left is the memoized hash slot and the bucket array, both kept for lookup speed), sort_string at 29.7 MB instead of 32.8 MB and gc_pauses at 132 MB instead of 135 MB. string_split peaks at 45 MB instead of 41 MB (stock: 73 MB): with fewer small bytes per split, collections come less often and more of its dead 16 KB result arrays wait for one. The generational collector's nursery, which finds objects by walking from header to header, now skips the zeroed word that pads an aligned allocation instead of assuming every allocation is padded (libhxcpp #370)
* Fixed the collector freeing part of a GC block, which corrupts the heap: releasing a buffer of 4000 to 16380 bytes that sat in a block, as InternalNew makes of a 3997 to 3999-byte request, queued it as a large allocation to be freed. StringTools.urlEncode on a 3998-character string with non-ASCII text could do it. Only allocations on the large list are released early now (libhxcpp #257)
* Fixed a malformed cppia file hanging its host: a class whose super class chain led back to itself made linking walk the chain forever. Such a file now fails to load with "Class extends itself" (libhxcpp #257)
* Fixed a malformed cppia file ending its host with out-of-memory: the loader sized a function's argument list, and the lists of expressions, object fields, variables, switch cases, catches and interfaces, from counts it had not checked, so a 602-byte file asked for 31 GB. A count larger than the data left now fails the load with "Bad count", as the string and class counts already did (libhxcpp #257)
* Fuzz targets in test/fuzz cover the cppia loader, UTF-8 and UTF-16 strings, Bytes, Serializer, Json, EReg, number parsing, URL decoding and zlib, and check what each must preserve, such as valid UTF-8 surviving a round trip. CI runs them under libFuzzer, ASan and UBSan for 30 seconds a target on each change and 10 minutes daily, and test/fuzz/run.sh runs them locally, with clang or MSVC (libhxcpp #257)
* HXCPP_SANITIZE works with MSVC for address and fuzzer, so -D HXCPP_SANITIZE=address builds with cl.exe's AddressSanitizer. The collector's stack scan and ASan defaults had GCC-only attributes that stopped such a build compiling
* The benchmarks run in CI for each change against its base commit on the same runner, and report throughput, tail pauses and peak memory separately, as warnings when they move past their run-to-run noise. A daily run compares main with itself to measure that noise, and runs on main keep their results on the bench-history branch. bench/Run.hx compares with another libhxcpp checkout with --base, and bench/Compare.hx reports the differences (libhxcpp #258)
* On Windows, a build with cl.exe warns when a source, generated header or object path reaches 260 characters, which MSVC cannot open even with long paths enabled and reports as missing, and says how to build through a short junction instead. Object file names longer than 48 characters are cut and hashed, so a generic instance's object path no longer reaches the limit before its source. Shorter generated file names need a Haxe change; docs/WindowsLongPaths.md has the details (libhxcpp #356)
* Fixed __hxcpp_get_proc_address crashing when asked to fail quietly for a primitive an ndll does not have: it called the primitive's query function though the library had no such symbol. It now gives null without a message, where the lookup that is not quiet gives null with one (libhxcpp #399)
* Fixed CFFI ndlls under neko 2 reading a plain neko string or array as twice its length, so copying or walking one read past its end, and misreading Ints beyond 31 bits, which val_type gave as null: the neko glue read value tags as neko 1.8 lays them out, with 3 type bits where neko 2 has 4 and no values of its own for such Ints. It now reads the layout of the neko it runs in, and alloc_int makes neko 2's Ints beyond 31 bits instead of dropping the top bit. Haxe Strings and Arrays, which the glue reads through their length field, were not affected (libhxcpp #400)
* Fixed alloc_null and alloc_bool in CFFI ndlls under neko giving C NULLs until the program called neko_init, as lime and cpp.Prime.nekoInit do and plain neko programs do not: neko raised such a result as an error, and crashed printing one held in an object. They are now neko's own null, true and false from the start, and val_bool reads true without neko_init too (HaxeFoundation/hxcpp#108) (libhxcpp #401)
* Fixed a program ending on an uncaught throw null crashing in the handler that reports it, which read the custom stack field of the thrown value before checking it for null. It prints "Error : null" and exits with -1 again, as before custom stack traces (HaxeFoundation/hxcpp#1220) (libhxcpp #402)
* Fixed a sys.thread.Deque keeping the storage a burst grew it to once it drained: a thread mailbox that once held a million messages held 8 MB for as long as it lived. A deque that drains now gives back storage above 16,384 messages (libhxcpp #316)
* Sped up sys.thread.Deque.push, which adds at the front and moved every queued item for each push while holding the queue's lock, so filling a deque from the front was quadratic. 65,536 pushes and pops went from 489k to 4.73M messages a second, the rate of adding at the back (libhxcpp #317)
* Sped up val_string on a boxed non-ASCII string, which converted the whole string to UTF-8 into a new buffer on every call. The box now keeps the first conversion: reading a boxed 65,536-character string 256 times went from 3.3k to 284M calls a second, and peak memory from 40 MB to 9 MB (libhxcpp #322)
* Sped up val_callN and val_ocallN with up to five arguments, which built an argument array for every call. They now call the fixed-arity entry points, as val_call0 to val_call3 do: a three-argument callback through val_callN went from 31M to 62M calls a second (libhxcpp #324)
* Sped up Std.string on deeply nested enums, which copied each parameter's text into its parent's, quadratic in the depth, and recursed once per level, so a chain a million deep overflowed the native stack. Enums are now formatted in one pass: a 2,048-deep enum formats 33x faster (libhxcpp #328)
* Fixed formatting a map that holds itself, directly or through other maps, ending the program with a stack overflow. Past 5 nested maps a map now formats as "...", as arrays and anonymous objects already did (libhxcpp #343)
* Map entries with Int values in StringMap, ObjectMap and Int64 maps take 8 bytes less on 64-bit: the hash sat after the key, leaving padding beside the value. A 200,000-entry StringMap<Int> holds 9.6 MB instead of 11.2 MB (libhxcpp #370)
* Fixed process pipes reaching an unrelated child on Linux, macOS and other POSIX systems: they were created with pipe and marked close-on-exec afterwards, so a process another thread started in between kept them, and the first child's output could stay open until that process exited. They are now created close-on-exec with pipe2 where the system has it, and elsewhere no process the runtime starts can fork in between (libhxcpp #340)
* TLS contexts count their native mbedTLS memory towards collection pressure: about 39 KB each after setup, mostly record buffers, and what handshakes and reads add, so contexts dropped without close are collected and freed sooner. The bundled mbedTLS is built with an allocator of hxcpp's that counts what the calls on a context allocate; with a provider's mbedTLS a context counts its record buffers (libhxcpp #325)
* sys.db.Sqlite connections count their native page cache, schema and statements towards collection pressure, as SQLite measures them for the connection, so a connection dropped without close is collected and its memory freed sooner. An in-memory database holding a 16 MiB blob had 18 MB the collector never saw (libhxcpp #319)
* EReg counts its native PCRE2 memory towards collection pressure: the compiled patterns of both string widths, their match data with the frames a match keeps there, and with HXCPP_PCRE_JIT the jitted code. 128 expressions of 10,000 literal characters held 6 MB the collector never saw, so abandoned expressions waited for an unrelated collection to be freed (libhxcpp #303)
* Fixed HXCPP_GC_GENERATIONAL builds keeping released old large buffers while large allocations started collection after collection: with a small heap they were all minor, and only a full mark can free an old buffer. Once the large and native allocations since the last full mark add up to the heap it left, the next collection is full. Churning 256 MB through 1 MB buffers after releasing 64 old ones kept 91 MB and keeps 17 MB (libhxcpp #360)
* A collection no longer frees the previous recycle cache of large buffers while every thread is stopped: a thread of its own frees it once they run again, and the bytes count as reserved until it has. A collection that dropped 16,384 cached 4 KB buffers took 8.1 ms and takes 0.06 ms. Gc.compact and other compacting collections still free them before they return (libhxcpp #332)
* Large copies into a new buffer no longer clear it first: Bytes.sub, Array.copy, Array.slice and fromData on arrays without object pointers, strings made from bytes or other text, and NewGCBytes and NewGCPrivate with data. Copies of a 1 MB buffer run about 20% faster. Bytes.alloc and other allocations are zero-filled as before (libhxcpp #315)
* Fixed Gc.memInfo(MEM_INFO_RESERVED) leaving out the dead large buffers a collection keeps for reuse: after a burst of large allocations it fell back to its baseline while the process still held them all. They are counted as reserved, not live, until reused or freed (libhxcpp #313)
* A large allocation takes a recycled buffer of its size without looking at the other sizes cached: the recycle cache keeps a list for each size. 20,000 resizes from a cache holding 8,192 buffers of another size took 218 ms and take 13 ms (libhxcpp #300)
* Releasing a large buffer, as an exact resize of an Array or BytesBuffer growth does, no longer searches every other large allocation for it: each allocation keeps its place in the allocator's list. 20,000 resizes of a buffer made before 8,192 others took 77 ms and take 12 ms (libhxcpp #298)
* A chain of entries inside one weak map, each key's value leading to the next key, is marked in one pass over the map instead of one pass per link: a 4,096-link chain made a full collection take 73 ms, and takes 0.9 ms. The rest of the chain #203 left to the next pass for a single map (libhxcpp #378)
* Full collections give back the object ID tables' storage once the IDs' objects have died: the unused IDs at the top of the range are dropped and storage far beyond what is left is freed. After a million IDs whose objects died, about 13 MB of vectors and a million hash buckets stayed allocated (libhxcpp #379)
* The collector keeps 256 spare marking chunks and frees half of the rest in each full collection, at most 1,024, where it kept every chunk it ever made: after a million old objects each took a young child, about 9,600 chunks, 4.7 MB, stayed allocated for the rest of the process (libhxcpp #374)
* A collection whose roots and stacks leave nothing to mark no longer wakes and joins every marking thread to find that out: an idle minor collection with HXCPP_GC_GENERATIONAL took about 0.02 ms, almost all of it the workers, and takes about 0.005 ms (libhxcpp #377)
* A full or minor collection after many finalizers were registered no longer rebuilds each surviving registration's table entry to move it to the old table: the larger table keeps its entries and the smaller one is copied in. A full collection after 125,000 objects were given finalizers again took 34 to 42 ms, and takes 10 to 12 ms (libhxcpp #375)
* Minor collections with HXCPP_GC_GENERATIONAL no longer walk every object given to Gc.doNotKill, only those given since the last collection: an old object cannot die in a minor collection. With 250,000 registered objects a minor collection took 9 to 15 ms, and takes under 0.1 ms (libhxcpp #383)
* Fixed a thread that collects keeping an unreachable object alive through every later collection it made from the same place, on Windows x64 with MSVC: the collector took its fifth argument on the stack, in the range the thread's own stack scan covers, and MSVC stores a bool there as one byte over what the slot held, so a stale heap address with its low byte cleared could point at a dead object. The collector's own calls now pass their options in one register (libhxcpp #367)
* A regular expression match over 1,024 characters or more no longer holds up collections that other threads start: the match runs in a GC-free zone, keeping its subject and expression alive and in place. While one thread matched a 64 MB subject, a collection on another waited about 80 ms for it, and now takes about 0.1 ms. Shorter matches run as before (libhxcpp #330)
* Fixed the collector closing a file that was no longer reachable while every thread was stopped: the close flushes the file's buffer, so a pipe reader or slow storage that held the flush up held up every thread with it. Such a file is now closed by a background thread once the threads run again; a collection does not wait for it, and exit still flushes a file it has not closed yet (libhxcpp #331)
* Full collections keep the sorted index of large allocations that the stack scan searches, dropping the freed ones and adding the new survivors, instead of sorting every base again once a few stack words fall among them: with 65,536 retained 4 KB buffers and stack pointers into them a full collection took 3.3 to 3.9 ms, and takes 1.5 to 2.1 ms. Minor collections kept it already (libhxcpp #365)
* Minor collections with HXCPP_GC_GENERATIONAL no longer walk every object ID that __hxcpp_obj_id has given, as ObjectMap does for its keys with HXCPP_GC_MOVING, only those given since the last collection: an old object cannot die in a minor collection. With 500,000 registered IDs a minor collection took 37 to 59 ms, and takes about 0.03 ms (libhxcpp #357)
* Minor collections with HXCPP_GC_GENERATIONAL no longer walk every entry of a weak map whose values are Ints, Floats or Int64s, twice, to mark values that hold nothing: with a million entries in an old WeakMap<K,Int> a minor collection took about 57 ms, and takes about 19 ms. A map that converts to object or String values still marks them through its live keys (libhxcpp #333)
* Fixed the collector's elapsed-time stamps following the wall clock on Linux, Android, Emscripten and other POSIX systems, where gettimeofday came before the monotonic clock: a clock correction made HXCPP_GC_SUMMARY, PROFILE_COLLECT and telemetry times negative or a minute long, and threw off HXCPP_GC_DYNAMIC_SIZE's collection ratios. One of the uses HaxeFoundation/hxcpp#887 reports (libhxcpp #347)
* Fixed __hxcpp_gc_census calls made at the same time counting too few objects, often none of a class that was held: each call published its counts through globals the other replaced or cleared, and one that found another collection running returned without its own. Calls now take turns, and each waits for a full collection to fill its counts (libhxcpp #363)
* A cppia host can register other script formats with the loader: `__scriptable_cppia_register_format(magic, translate)` hands a script that starts with the magic to the translate function, as bytes, and loads the cppia it returns, text or binary, in its place. Module.fromData and fromString, and so Host.runFile and the Cppia host's command line, then load such scripts, interpreted or with the JIT, so a host compiled with a translator runs that format as it runs .cppia files. A script in no registered format still fails with "Bad magic" (libhxcpp #396)
* Fixed a copy of an hx::Ref not keeping its object alive: copying one of the same type shared the original's GC root, so once the original went the collector could free the object the copy still held (libhxcpp #355)
* Fixed hx::Ref::setPtr leaving its GC root at the old offset when it moved to another interface of the same object, so the collector could free the object while the reference still held it (libhxcpp #361)
* Fixed an exception thrown by a finalizer leaving the collector paused: it unwound out of the collection with every other thread still stopped. The collection now finishes, running the other finalizers, and the first exception is thrown to the code that started it (libhxcpp #358)
* Fixed Gc.trace missing old instances with HXCPP_GC_GENERATIONAL: it could run a minor collection, which does not mark them again, so a retained class could count none (libhxcpp #359)
* Fixed GCChangeManagedMemory with a delta near the top of the Int range raising the large-allocation allowance to nearly the whole address space, so large allocations stopped starting collections long after the memory was released (libhxcpp #362)
* Fixed weak references to a callback behind 16 or more adapters being cleared while the receiver lived: the walk to the receiver stopped after 16 hops. It now follows any chain, and still clears a cycle of dead adapters (libhxcpp #364)
* Fixed a large object held only on the stack keeping itself alive but not what it held: the stack scan set its mark without marking its members, so they could be freed while it still referenced them. One of the conservative-scan misses of the kind HaxeFoundation/hxcpp#945 reports (libhxcpp #366)
* Fixed cppia scripts with an array literal of objects failing to load with the JIT under HXCPP_GC_GENERATIONAL, with "Bad move target": the write barrier for each element was given a register with no type
* Added __scriptable_cppia_retained(), which collects and then lists each released cppia module still loaded with what of it is live: the instances of its classes by class, with counts and bytes, and the bound methods and closures of its functions. It works in release builds, and docs/CppiaModuleRelease.md says what it counts and how to go on from it to what holds them (libhxcpp #264)
* Added a host fingerprint that cppia scripts can require, described in docs/CppiaHostFingerprint.md. __scriptable_host_fingerprint() returns 16 hex digits standing for the classes, functions and fields a host gives scripts, and the Cppia host prints its own with -fingerprint. A script built with it as a resource named __cppia_host loads only into that host; any other refuses it before linking, with a message naming both fingerprints. Scripts without the resource load as before (libhxcpp #263)
* The Cppia host that haxelib run hxcpp uses, built by project/compile-cppia.hxml, gives a script only the arguments after it in Sys.args(), as a compiled program has: `Cppia script.cppia a b` gives ["a", "b"] where it gave the script's own path first, and a -jit given to the host was in the list too. Host options go before the script (`Cppia -jit script.cppia ...`); a -jit after the script still turns the JIT on, as before, and the script sees it (HaxeFoundation/hxcpp#901, HaxeFoundation/hxcpp#1174)
* Fixed a cppia script out of step with its host ending the process from jitted code instead of throwing. In a host built with HXCPP_CATCH_SEGV, as the Cppia host is, a null access in jitted code ended it, on macOS with "terminating due to uncaught exception of type Dynamic"; jitted code now checks for null there as it does with HXCPP_CHECK_POINTER. A const char * or std::exception thrown by native code that jitted code called ended it too, and is now a String the host can catch, as in the interpreter. A script calling a host function with the wrong number of arguments now fails to load with that function named, such as "Could not link Thing.add with 2 arguments: the host's takes 1", instead of "CallHaxe: Invalid arg count" (HaxeFoundation/hxcpp#1190, HaxeFoundation/hxcpp#358)
* Fixed cppia script objects using more memory than in hxcpp 4.3. Since script fields are aligned to their types, an Int declared before an object field left a 4-byte gap, so the benchmark's object with an Int and an object field grew from 36 to 40 bytes, and its heap grew to 20 MB instead of 16 MB (27.5 MB peak against stock's 24.4 MB). Fields are now laid out from the widest alignment down, which leaves no gap (libhxcpp #369)
* Fixed an hx::AutoGCFreeZone inside a GC-free zone its caller had already entered leaving that zone when it ended, so the caller went on outside the zone it expected to own and its own exit failed with "GCFree Zone mismatch". A guard now leaves only a zone it entered (libhxcpp #387)
* Fixed _hx_gc_freeze turning a non-ASCII string into garbage: the copy kept the UTF-16 data but not the header flag that marks it UTF-16, so it compared, decoded and hashed as 8-bit text (libhxcpp #382)
* Fixed an ObjectMap frozen by _hx_gc_freeze finding none of its keys: the keys were copied into new objects, but the map kept the hashes and buckets of the originals, whose identity is the hash. Freezing now rehashes each map after copying its keys (libhxcpp #381)
* Fixed Gc.trace without path printing overflowing the native stack on a deep graph, such as a linked list of 100,000 nodes, in debug builds: it marked each object by recursing into it. Counting now marks from the mark stack, on one thread so each instance counts once; printing paths still recurses (libhxcpp #389)
* Fixed a bound method or callback adapter held only by a WeakRef having its finalizer run while its receiver lived: the collection chose what to finalize before deciding that the weak reference keeps such a callback, so WeakRef.get still returned it afterwards. Callbacks a weak reference keeps are now marked before finalizers are chosen (libhxcpp #376)
* Fixed a large object, of 4,000 bytes or more, held only by native code through the address of one of its fields being freed: the stack scan recognized a large allocation only by its exact start, while for a smaller object it already accepted a pointer up to 64 bytes in (32 on 32-bit). Large allocations now take the same allowance (libhxcpp #373)
* Added an opt-in incremental marking collector for native Haxe 4 C++ builds (`-lib hxcpp -D HXCPP_GC_INCREMENTAL`), with automatic allocation pacing, optional `hxcpp.gc.Incremental` scheduling hooks, resumable array and map scans, an independent verifier and deterministic regression tests. The existing collector remains the default. Slice budgets are targets, and synchronous completion and memory pressure can still cause longer pauses; see docs/IncrementalGc.md
* Emscripten programs let memory grow and get a 5 MB stack by default. They linked with Emscripten's fixed 16 MB of memory, which aborts with "Aborted(OOM)" as soon as a program holds more, and since Emscripten 3.1.27 a 64 KB stack, which Haxe recursion and the pointers that spill-pointers keeps on the stack soon overflow. HXCPP_LINK_NO_MEMORY_GROWTH and HXCPP_LINK_NO_STACK_SIZE restore Emscripten's settings, and HXCPP_LINK_STACK_SIZE sets another size
* Fixed converting a long or a size_t to Dynamic failing to compile on Emscripten, where long is 32 bits but not int, as an Int default of -2147483648 does (HaxeFoundation/hxcpp#621)
* Fixed cppia hosts built with HXCPP_DEBUGGER failing to compile on Emscripten, which has no cppia JIT: the debugger's frame reader asked whether a function was jitted through a field that only exists with the JIT
* The regression tests run on Emscripten in CI, under node, except those in test/regression/emscripten-skip.txt, which need threads, processes, sockets or the desktop GC settings. HXCPP_LINK_NODERAWFS links a program that reaches the host's files under node, as the tests do
* Fixed the Emscripten build failing to compile Socket.cpp, which called monotonicSeconds where it was not defined, and, on Windows, failing at the strip step, which passed emstrip.py to python with the quotes still around its path
* Fixed Sys.programPath on Emscripten under node giving the path of node itself on Linux, so a cppia host that loads a script from beside itself looked for it next to node. It now gives the absolute path of the program's .js file, and null in a browser, where the program has no file path
* Fixed a class with a cpp.Function field failing to compile with HXCPP_GC_GENERATIONAL: Haxe 4.3 write barriers the field's setter as if it held an object, and cpp::Function now has the null mPtr that barrier needs (HaxeFoundation/hxcpp#1425 by Tutez64)
* Fixed the collector scanning a thread that had just entered a GC-free zone without seeing that thread's last writes, on ARM64 and other weakly ordered CPUs: it could read stale registers and miss an object held only there
* Fixed the shared boxes for Ints and Int64s from -1 to 255 reaching another thread before they were built, on weakly ordered CPUs
* Fixed haxe.io.Bytes and Memory reading and writing 16, 32 and 64-bit values through misaligned pointers at odd offsets, which is undefined and traps on CPUs without unaligned access
* Fixed haxe.Timer.stamp when threads make the first call together: later stamps could move backwards, and on Apple platforms it could divide by a timebase not yet read
* Fixed a cppia cast that compiles to nothing reading the expression it had just freed
* __hxcpp_set_float_format accepts only a pattern with one floating-point conversion, such as %.6g, and throws otherwise: a pattern with %s or %n read or wrote memory through the double it was given
* Fixed a collection waiting for a thread that loops on an uncontended Semaphore.acquire until the loop ended, on Linux, Windows and other POSIX systems: the fast path now stops at a pending collection, as Mutex.acquire and Semaphore.tryAcquire do
* Fixed @:nativeGen interfaces on a class that implements more than one: converting an object, or a Dynamic, to the second interface gave the object's address instead of the interface's, so calls through it crashed, and the collector freed an object held only through such an interface. Classes with these interfaces also failed to compile with MSVC (HaxeFoundation/hxcpp#1380)
* Fixed Std.isOfType(v, Class) and Std.isOfType(v, Enum) both being true for every class and every enum: a class is now only a Class and an enum only an Enum, as on the other targets, and haxe.Serializer writes an enum type as an enum (HaxeFoundation/hxcpp#1391)
* Fixed cpp.marshal.View.slice(index, length) accepting a length so large that the bounds check overflowed, which gave a view larger than its buffer (API level 500)
* Fixed cppia on 32-bit ARM and Emscripten storing only the high half of a Float in a frame, so Float arguments, locals and results lost their low bits
* Fixed cppia script classes that implement a host interface with type parameters, such as a Map<String, Int>: calls through the interface passed the arguments as objects while the script function read them as typed values, so they read the wrong values and could crash. Such a call now goes through an adapter that converts the arguments and the result
* Fixed Process.close, and the collector cleaning up a Process, leaving the child a zombie on Linux, macOS and other POSIX systems when it was still running: such a child is now reaped when it exits, by a thread that waits only for those children, without blocking close or killing the child, and without a SIGCHLD handler
* The regression, std and GC stress suites run under UBSan, ASan and TSan in CI, and CodeQL analyzes the C++ sources
* Fixed HXCPP_SANITIZE=address builds freeing live objects: ASan's use-after-return check, on by default with GCC 13 on Linux, moves locals into frames off the stack, where the collector does not look for them. The runtime now turns that check off by default; ASAN_OPTIONS can still turn it on
* The build tool stops with a clear error when a file group lists files whose names differ only in case, such as the Texpr.cpp and TExpr.cpp that classes Texpr and TExpr generate: on Windows and macOS they are one file and one object file, and the build failed with unrelated errors (libhxcpp #70). Rename one of the classes
* Fixed the heap not growing to its working target without the moving collector: when the allocator filled its free list it forced a compacting collection, and that released every empty block group, so the heap stayed near 5 MB and collected about four times as often as hxcpp 4.3 (3x slower small allocations). Only Gc.compact now gives all empty groups back (libhxcpp #230)
* Fixed Gc.run(true) giving the whole heap back to the system like Gc.compact, so the next work had to commit and fault it in again; map lookups and iteration after a major collection were up to 2x slower than hxcpp 4.3. Gc.run(true) now keeps memory up to the normal working target, as in hxcpp 4.3, and only Gc.compact releases every empty group (libhxcpp #231, #233)
* Fixed maps shrinking their bucket array as soon as they fell to half full, so a map that lost and regained keys around that size shrank and grew again on every swing; removing 100,000 of 200,000 Int keys took 1.9 ms against hxcpp 4.3's 0.26 ms. A map now shrinks once it is a quarter full, and removing those keys takes 0.9 ms (libhxcpp #225)
* Fixed IntMap being up to 2.3x slower than hxcpp 4.3 on arithmetic keys (ids, offsets, i * odd constant). Every Int key went through a bit mix that guards against strided keys but scatters keys that the plain identity hash spreads with no collisions. Int maps now start on the identity hash, like hxcpp 4.3, and switch to the mix for good when an insert finds a chain of 16 or growth leaves more than 2 entries per used bucket, so strided keys stay 130x to 770x faster than in hxcpp 4.3 (libhxcpp #231)
* ObjectMap is about 10x faster on 64-bit targets and its peak memory 40% lower on the map benchmark: keys hash by address, as they do on 32-bit, instead of taking a global lock to add every key to the object id table that each collection then walks. The moving collector, where objects change address, keeps the ids (libhxcpp #77)
* Fixed ObjectMap being about 15% slower than hxcpp 4.3 on Windows, along with everything else that takes an object id: the locks around the object id table, finalizer and weak map registration, the large allocation list and CFFI field ids had become std::mutex, which with MSVC costs about 40 ns per uncontended lock and unlock where hxcpp 4.3's critical section cost about 10 ns. They now use a slim reader/writer lock on Windows (std::mutex elsewhere, and with HXCPP_WINXP_COMPAT); looking up 200,000 object ids takes 4.5 ms instead of 11.5 ms, against hxcpp 4.3's 5 ms (libhxcpp #232)
* Fixed sys.net.Socket.accept failing with "EOF" on an IPv6 listener on Windows: the peer address was given room for an IPv4 one, which Windows refuses for an IPv6 peer (libhxcpp #309)
* Fixed Host.toString giving null for an IPv6 address on Windows when threads formatted their first addresses together: a thread could find the lookup of inet_ntop begun but not finished and take the function as missing. Parsing an IPv6 address with inet_pton had the same race (libhxcpp #310)
* Fixed cpp.net.Poll.events returning at once on Windows when no sockets were registered, before any prepare or after one removed the last socket, so an idle event loop spun at full CPU: Winsock's select fails with no sockets, which looked like a finished empty poll. It now waits out the timeout, and with a negative one waits for good, as on other systems (libhxcpp #311)
* Fixed a large backward FileInput.seek with SeekCur, after readByte, moving the file about 2 GB forward instead of failing: taking back the bytes read ahead wrapped the int offset. The offset is now 64 bits, and a seek that fails leaves the position where it was, where it moved it to the end of the bytes read ahead (libhxcpp #349)
* Fixed FileInput.tell after readByte on a file opened in text mode on Windows giving a position past unread text, so seeking back to it skipped some: the bytes read ahead had their CRLFs turned into LFs, and tell took back fewer bytes than the stream had moved over. Text-mode files no longer read ahead on Windows (libhxcpp #353)
* Fixed FileSystem.readDirectory on Windows throwing "Invalid directory" for a path longer than MAX_PATH, such as an extended-length one starting with \\?\, before Windows saw it, though other file functions take such a path. The search pattern is now as long as the path needs, after a backslash, since \\?\ paths take no forward slashes (libhxcpp #352, HaxeFoundation/hxcpp#1352)
* Fixed Sys.programPath on Windows giving the first 259 characters of an executable path longer than MAX_PATH as if it were the whole path: the path is now read into a buffer that grows until it fits (libhxcpp #354, HaxeFoundation/hxcpp#1352)
* Fixed FileSystem.readDirectory returning the entries read so far, as if they were all of them, when the directory failed to read part way through: readdir's NULL, and FindNextFileW failing on Windows, were taken as the end. It now throws "Error reading directory" unless errno, or GetLastError's ERROR_NO_MORE_FILES on Windows, says the end was reached, after closing the directory (libhxcpp #348)
* Fixed a negative cpp.Random seed giving a different sequence on Linux, macOS and other LP64 platforms than on Windows once the state refreshed, after 25 draws: the state was unsigned long, 64 bits there, so the seed set high bits that the refresh shifted into the result. The state is now 32 bits wide everywhere, giving the sequence Windows always has (libhxcpp #386)
* Fixed sys.ssl.Digest.make, sign and verify growing an empty Bytes to one byte: they took the first element through the accessor that resizes the array, so the digest of an empty input could include that byte, and repeated calls on it gave another result. Empty data given to the other SSL functions, such as a certificate or key in DER, is no longer grown either (libhxcpp #384)
* Fixed SSL calls on a socket that has not connected, and native SSL calls on a closed context or configuration, crashing the process: sys.ssl.Socket.handshake before connect passed a null context, and closing a context or configuration left its handle with the native pointer cleared, which other calls used unchecked. Handles are now checked for their type and for being open, and these calls throw instead, peerCertificate returns null without a session, and closing again does nothing (libhxcpp #385)
* Fixed a regex keeping the whole UTF-16 subject of its last match, and the copy made to replace lone surrogates, after the match failed, for as long as the regex lived: a long-lived validator held twice a large input it no longer needed. After a failed match the cache is dropped when it holds more than 1 MiB, so smaller subjects are still checked only once across calls (libhxcpp #388)
* Fixed Host resolution and reverse lookups on Linux, and resolution on Android, reporting a host as unknown, or giving no name, when the resolver answer needed more than 1 KiB, as one with many aliases or addresses does: gethostbyname_r and gethostbyaddr_r got a fixed 1 KiB buffer and their ERANGE was taken as a failed lookup. The lookup is now tried again with twice the space, up to 1 MiB (libhxcpp #312)
* Fixed an Int64-keyed map given Int64 values through its Dynamic setter, as generic code sets them, switching to boxed object storage at the second value, so every entry kept a box alive: 400,000 entries hold 22.8 MB of live heap instead of 30.8 MB (libhxcpp #278)
* Fixed Int64-keyed maps walking long chains for packed pairs: the key's halves were xored before mixing, so every Int64.make(x, y) of a 256 x 256 grid shared 256 hashes and every key with equal halves hashed to 0. The high half is now multiplied in; building and reading 65,536 grid keys takes 1.1 ms instead of 88 ms, and 65,536 equal-halves keys 2.6 ms instead of 4.5 s (libhxcpp #289)
* Array<Dynamic>.push of an Int, Float, Bool, Int64 or String no longer boxes the value only to unbox it into the array's typed storage: it is stored as an indexed write stores it, and pushing Ints and Floats is 1.7x faster (libhxcpp #294)
* Fixed cpp.NativeArray.reserve doing nothing on an empty Array<Dynamic>, which has no storage until its first element: the capacity is now kept and given to that storage, and capacity() reports it meanwhile. Filling a reserved 1,000,000-element array is 1.2x faster and peaks at 25 MB instead of 45 MB (libhxcpp #297)
* indexOf and lastIndexOf on typed arrays and Strings take an Int start position without boxing it, which allocated for every start past 255: searches that start each call from an offset are 2.9x faster (libhxcpp #307)
* Fixed String.split and lastIndexOf, and indexOf between a byte and a wide string, comparing a long needle again at every position where its start matched, as indexOf on two strings of one encoding already no longer did: they now finish with a search that stays linear in the text. Splitting 1 MB of "a" on a near-miss 8,192-character delimiter takes 1.3 ms instead of 208 ms, and lastIndexOf 0.5 ms instead of 208 ms (libhxcpp #280)
* Std.parseInt and Std.parseFloat no longer convert a whole UTF-16 string to UTF-8 to read the number at its start: only the ASCII before its first other character is copied, so a line of non-ASCII text after a number no longer costs its length. Parsing numbers at the start of such lines is 4.5x faster (libhxcpp #284)
* Fixed Reflect.field, hasField, setField and deleteField with a string literal for the name scanning every field of an anonymous object before searching it by hash: the scan by address is now kept to objects of up to 40 fields, where it is faster. On a 256-field object those calls are 4.3x faster (libhxcpp #285)
* SQLite rows keep Int, Float, Bool, Int64 and text values in their own fields instead of a box per cell: 100,000 retained rows of eight Int columns hold 35.8 MB of live heap instead of 51.8 MB, and a query that keeps its rows peaks at 86 MB instead of 127 MB (libhxcpp #308)
* Fixed reading a whole stream from a socket or TLS connection, and building a CFFI buffer with buffer_append and buffer_append_sub, growing the result to the exact length at every chunk, which copied everything read so far each time: they now grow it as push does. Reading 2 MB from a loopback socket is 8.5x faster and peaks at 21 MB instead of 105 MB, and building 2 MB from 1 KB CFFI chunks takes 2.7 ms instead of 775 ms (libhxcpp #287)
* Semaphore works in single-threaded Emscripten builds for what needs no other thread: it keeps its initial permits, tryAcquire and acquire take one that is there, and release adds one. It threw "Unsupported platform" for all of them. With no permit, tryAcquire with a timeout sleeps it out and returns false, and acquire throws, since nothing could release one while it waited (libhxcpp #334)
* Fixed a Lock.wait with a timeout on an empty Lock never returning in single-threaded Emscripten builds, which also stopped haxe.Timer callbacks firing, since the event loop waits on a Lock for the next one. Emscripten's pthread_cond_timedwait returns at once without pthreads, and the wait took that as a wakeup for ever. It now sleeps until the timeout, as no other thread can release the Lock (libhxcpp #339)
* Fixed constructing a sys.net.Socket on Emscripten throwing "Could not set socket timeout": it sets its timeout of zero, and Emscripten's sockets have no SO_SNDTIMEO or SO_RCVTIMEO, so setsockopt failed. Zero, or null, is the no timeout a socket starts with, so it is now accepted there. A positive timeout, which those sockets cannot keep, still throws (libhxcpp #344)
* Fixed Socket.select on Emscripten giving sockets with a descriptor of 64 or more as ready when they were not: Emscripten's select reads and writes only the first 64 descriptors of each set, so a socket above that kept the bit it was given. select now runs through Emscripten's poll there, which takes any descriptor (libhxcpp #345)
* JS Prime CFFI has the basic string functions, which a primitive such as an echo of alloc_string(val_string(v)) failed to link without: val_string, val_wstring, val_dup_string, val_dup_wstring, val_strlen, alloc_string_len and alloc_wstring_len. Strings are UTF-8, or UTF-32 for wchar_t, and val_strlen counts UTF-8 bytes. The strings given to a primitive are freed when it returns, a nested primitive freeing only its own (libhxcpp #346)
* HXCPP_LINK_NO_EMBIND links an Emscripten executable without Embind, which every executable linked with through --bind. An application without JavaScript bindings saves about 11 KB of JavaScript. HXCPP_JS_PRIME keeps it, and the default is unchanged, for native code with EMSCRIPTEN_BINDINGS (libhxcpp #336)
* The Emscripten CI job also runs an exception and GC test, built with native wasm exceptions and with HXCPP_NO_WASM_EXEPTIONS, and logs the Emscripten, node and Haxe versions it ran with (libhxcpp #337)
* The stack each thread keeps cppia script frames on can be larger than the fixed 128 KB it was, which a script used up after a few hundred to a few thousand nested calls and then threw "Stack Overflow". HXCPP_CPPIA_STACK_SIZE sets its size in bytes, and __scriptable_cppia_set_stack_size changes it at run time, for threads that attach from then on and for the calling thread when no script is running on it. On Windows, Linux, Android and Apple platforms a stack reserves its size and commits memory as frames reach it, so a large size costs only address space until a script recurses that deep (docs/ThreadsAndStacks.md) (libhxcpp #394)
* Fixed jitted cppia code that recursed past the script stack crashing on 32-bit Windows and Linux instead of throwing "Stack Overflow": the handler it calls there was not declared with the calling convention jitted code uses, fastcall on 32-bit x86, so it took its context from the wrong place (libhxcpp #394)
* Fixed a null thrown under the cppia JIT, which keeps a pending exception where null means there is none: a null the script threw was lost once it left the function that threw it, so the caller carried on as if nothing had been thrown, and a null that host code threw into compiled script code became an empty String, which catch (s:String) caught. A thrown null now stays null through typed catches, rethrows and the way back to interpreted or host code, as it does interpreted and in compiled programs (libhxcpp #395)
* Fixed sys.ssl.Digest.make, sign and verify, Key.readDER and Certificate.addDER growing an empty Bytes to one zero byte: the digest of an empty message was the digest of "\0" (MD5 93b885ad... instead of d41d8cd9...), and the caller's Bytes changed under it. Writing nothing to a sys.ssl.Socket grew the buffer the same way (libhxcpp #384)
* Fixed a SQLite request refused for naming a column twice, such as SELECT * over two tables with an id column, leaving its statement open until the collector reached it: closing the connection meanwhile threw "Sqlite: could not close" and left it open. The statement is now finalized before the error is thrown, as neko does (libhxcpp #397)
* Fixed haxe.zip.Uncompress.execute throwing "ZLib Error 2" on the call that reaches a stream's request for a preset dictionary, where neko and hxcpp 4.3 report what it read, not done and with nothing written. It now reports it the same way, and the stream's adler32 holds the dictionary's id. A later call, which can make no progress, still throws, so Uncompress.run on such a stream still ends with an error instead of looping (libhxcpp #398)
* Added _hx_zip_get_adler32, _hx_zip_update_adler32 and _hx_zip_update_crc32 to hx/StdLibs.h, neko's zlib get_adler32, update_adler32 and update_crc32: a stream's adler32, and the adler32 or CRC32 of a range of bytes carried on from a previous value (libhxcpp #398)
* The cppia JIT compiles each function when it is first called, rather than every function of a module when it loads, so a large script starts about as fast under the JIT as interpreted: haxelib's run.n, translated to cppia, loads in 69 ms where compiling all of it took 139 ms, and Haxe's unit tests in 0.62 s where they took 1.38 s. HXCPP_CPPIA_EAGER_JIT compiles each module when it loads, as before (libhxcpp #403)

libhxcpp 6.0.0-rc.1
------------------------------------------------------------

The first libhxcpp version. It is based on hxcpp 4.3 (the changes listed under 4.3.xx below), with the following on top.

### Installing and using libhxcpp

* libhxcpp is installed as its own haxelib, `libhxcpp`. `haxelib run libhxcpp setup` points the name hxcpp at it, so the compiler, `-lib hxcpp` and libraries that depend on hxcpp all use the same runtime; `haxelib run libhxcpp off` switches back to hxcpp, which setup never touches. After `haxelib update libhxcpp`, the next build moves the redirect to the new version by itself
* A build that uses the library, as `-lib hxcpp` or `-lib libhxcpp`, gets both `-D libhxcpp` and `-D hxcpp`, set to libhxcpp's version. Compare them with version("x.y.z"); a plain string comparison compares text
* Stated Haxe 4.2 as the minimum Haxe version. Haxe 4.0 and 4.1 send thread messages through runtime calls that hxcpp 4.3 already dropped; they now fail with a message that says so
* Merged upstream HaxeFoundation/hxcpp master through 199b7564 (2026-09-22), fixing a race its move of the GC to std::atomic (#1389) brought: the mark-chunk spin locks did not reset the expected value after a failed exchange, so two marking threads could hold one at once, and live objects were freed under intermittent heap corruption

### Performance

* Sped up minor collections under HXCPP_GC_GENERATIONAL after a few young entries or values went into a large old map: the whole map was remembered, so the next minor collection walked every bucket and entry. A strong map of 1,024 entries or more now logs the young values, entries and keys, as a large array does, and a weak map is remembered whole as before. After one young value in an old 1,000,000-entry IntMap a minor collection went from 1.5 ms to 0.057 ms (libhxcpp #305)
* Sped up minor collections under HXCPP_GC_GENERATIONAL after a few young objects were stored in a large old array: the whole array was remembered, so the next minor collection marked every element. For an array of 1,024 elements or more, the young values are now logged and marked themselves, until they reach a thirty-second of the array's length, when it is remembered whole as before. After one store in an old 4,194,304-element array a minor collection went from 3.0 ms to 0.11 ms, and a loop storing young objects all over a large old array runs as fast as before (libhxcpp #301)
* Sped up minor collections under HXCPP_GC_GENERATIONAL that find little new: each recounted the marked rows of every block, sharing the blocks out to the marking threads, though a block the collection marked nothing new in keeps its count. Such blocks are no longer recounted, and when few blocks changed the count runs on the collecting thread. With 65,536 retained 3,900-byte buffers a minor collection went from 0.66 ms to 0.23 ms, and with 16,384 from 0.22 ms to 0.08 ms (libhxcpp #329)
* Sped up collections with a weak map that held many keys and now holds few: the collection that removed the dead keys left the bucket count at its peak, and every collection after scanned all those buckets. It now folds them down in place, and the next insert or remove gives the array its smaller size. With one key left of 1,100,000 a collection went from 4.18 ms to 0.33 ms (libhxcpp #204)
* Sped up minor collections under HXCPP_GC_GENERATIONAL with many long-lived large (4KB+) allocations: each swept every large allocation, though only those made since the last collection can be freed, and the conservative stack scan sorted all their addresses again. Both now leave the old ones alone. With 131,072 retained 4 KB buffers a minor collection went from 0.33 ms, or 2.5 ms when the stack scan needed the sorted addresses, to 0.065 ms (libhxcpp #318)
* Sped up minor collections under HXCPP_GC_GENERATIONAL with many long-lived finalized objects or weak references: a minor collection looked at every registered finalizer and weak reference, though one whose object survived a collection can only die in a full one. It now looks at those made since the last collection. With 500,000 finalized objects a minor collection went from 25.6 ms to 0.085 ms, and with a million weak references from 2.16 ms to 0.29 ms, the same as without them (libhxcpp #302, #314)
* Added an opt-in PCRE2 JIT for EReg (-D HXCPP_PCRE_JIT): 3-5x faster matching, search and replace. A match that runs out of JIT stack is retried on the interpreter, so results never change; off on iOS, tvOS, watchOS, emscripten and WinRT
* Improved Map/StringMap/IntMap lookup performance by ~16-26% by lowering the default hash table load factor
* Applied the same hash mixing to Int64 and object map keys (fixes ~168x slower lookups for strided Int64 keys; modest gain for object keys)
* Reduced large-map build time ~24-36% by switching hash table growth from 2x to 4x once a map is large (small maps keep 2x, so their memory is unchanged)
* Improved array slice/splice by skipping the generational GC write barrier for arrays of primitive (non-pointer) types
* Increased Socket.read() chunk buffer from 256 bytes to 16KB, cutting recv() syscalls ~64x when reading a stream to EOF
* Sped up String.indexOf on byte strings using memchr: ~58x faster for sparse/absent single-char search (the common contains check) and ~2.5x faster for multi-char search
* Sped up String.toUpperCase/toLowerCase ~2.3x for ASCII strings with a branchless transform instead of per-char locale-dependent toupper/tolower
* Sped up Date field access ~3.7x by caching the last localtime/gmtime conversion per thread (getHours/getMinutes/getFullYear/... on one date no longer each call localtime)
* Sped up Int/Int64/UInt64 to String conversion ~2.5x by writing digits directly instead of snprintf (affects Std.string of integers, string interpolation, etc.)
* Replaced the C rand() backing of Math.random/Std.random with a per-thread xoshiro256++ generator: ~10x faster, no libc lock contention, 53-bit doubles, and worker threads no longer produce identical sequences on Windows (also fixes Std.random(0) crashing with division by zero)
* Sped up String.split with a memchr candidate scan instead of a libc compare per byte position (~15-20% on byte strings including the per-part allocation, much more on the raw scan), added a first-unit skip to the wide-string path, and fixed delimiters containing NUL falsely matching any NUL in the subject
* Sped up haxe.io.Bytes.ofString ~25% for non-ASCII strings by sizing the output once and encoding directly into the buffer instead of pushing per byte
* Reduced GC pause time for programs holding many large (4KB+) allocations: conservative stack marking now rejects out-of-range candidates against cached bounds instead of scanning the whole large-object list per stack word, and the last-value dedupe in the conservative marker actually works now
* Sped up indexOf/lastIndexOf on UTF-16 (non-ASCII) strings 2-3.5x with first-unit candidate skipping, and made searching a byte string for an unmatchable wide needle O(1) instead of a full scan
* Reduced marker-thread cache-line contention by skipping redundant row-mark stores during the GC mark phase
* Sped up freeing large allocations on the array/Bytes growth path ~36% in realloc-heavy benchmarks by searching the large-object list from the end, where the just-allocated buffer lives
* Reduced Dynamic function call overhead at API level 500 (Haxe 5): arguments are written into a pre-sized array instead of pushed one at a time with per-element capacity checks
* Made the GC-safe-zone handshake lock-free when no collection is pending: entering skips the kernel event signal and exiting skips the process-global mutex unless a collect is actually starting or running. Combined with uncontended fast paths in sys.thread.Mutex/ConditionVariable/Semaphore (try-lock before entering the zone), uncontended Mutex.acquire/release is ~18x faster and Semaphore ~2x, and independent threads no longer serialize on a global lock for every blocking call
* Sped up string maps with runtime-built keys 2.2-2.4x: strings of 8+ chars now memoize their hash on first use in a reserved slot after the terminator instead of re-hashing the whole string on every map operation
* Sped up Array.sort with scalar elements ~23-33% by boxing comparator arguments once per element instead of twice per comparison
* Sped up sys.ssl Socket.read ~64x fewer native calls per TLS record (256-byte drain buffer -> 16KB)
* Sped up print/println on Windows by caching the stdout console probe (was a kernel call per print)
* Sped up Std.isOfType(x, Int) by replacing RTTI dynamic_casts with cheap type probes
* Sped up File.getContent by reading directly into the string buffer (was staged through a std::vector, doubling peak memory with an extra full copy)
* Sped up jitted Int % Int ~7.6x: a real integer division (with a bailout for divisors 0 and -1) instead of two int-to-double conversions and a native fmod call per operation
* Sped up Type.resolveClass ~3.7x by replacing the class registry's ordered map (full string comparisons per tree level) with a hash map keyed on the precomputed permanent-string hashes, and fixed runtime cppia class registration racing unsynchronized against concurrent Type.resolveClass
* Sped up Type.getInstanceFields ~5.7x by caching the computed field list per class (metadata is immutable after registration; callers receive copies)
* CFFI val_id field lookups no longer allocate a std::string per call (transparent comparator)
* Sped up cppia dynamic field access ~1.7-2.3x (get/set/Reflect.field on script classes): each class now builds a hash map of its members at link time instead of scanning functions, dynamic functions and variables linearly with a string compare per entry on every access
* Sped up interpreted cppia switch statements with constant integer cases (including over int expressions the runtime types as float, like %): the body is found with one hash probe instead of re-running every case condition per execution (~20% on a 12-case switch including loop overhead; the win grows with case count)
* Sped up interpreted Int % Int: both operands now stay in integer math (with a bailout for divisors 0 and -1) instead of two double conversions and a native fmod per operation
* haxe.zip.Uncompress.run no longer reallocates and copies the whole accumulated output per 64KB chunk (quadratic - decompressing 100MB copied ~80GB), and guards against 2GB overflow instead of writing past the output
* Sped up sys.thread.Deque and the thread message queue ~25x for deep queues (200k add+drain: 1070ms -> 43ms): popping advances a head offset with amortized compaction instead of memmoving the entire remaining queue per pop while holding the lock; uncontended queue operations also skip two GC-free-zone transitions via a try-lock fast path
* Reduced stop-the-world GC work: the per-collect class-statics walk iterates a dense registration list instead of chasing the class registry's hash buckets (the list replaces entries in place when cppia reloads re-register a name, so replaced classes do not stay rooted)
* Sped up Poll on Windows with many sockets: ready sockets are found in one walk instead of a search of the set per registered socket, which grew with the square of the connection count
* Fixed catastrophic IntMap collisions for keys with low-bit structure (pointers, aligned/strided ids) by mixing integer hashes; up to ~280x faster lookups for such keys with no regression for dense keys
* Fixed IntMap keys packed as (x << 16) | y piling into a few buckets: a 512x512 grid of them built in 99 ms instead of the 7 ms dense keys take, and now in 8 ms. Dense and strided keys are unchanged
* Sped up FileInput.readByte about 6.8x and readLine through it about 4x (1 MB: 61 ms to 9 ms, and 70 ms to 17 ms, on Windows) on regular files opened for reading: bytes come from a 4 KB read-ahead instead of one GC-free zone and fread call each. Pipes, stdin and files opened for writing read as before
* Sped up successful dynamic field reads through FieldMapGet (cppia script class fields, toString lookups) about 1.7x by looking the name up once instead of twice: 2M reads 36 ms to 21 ms on Windows
* Sped up growing the heap again after it was released: a new GC block takes a freed id from a list instead of searching the block table from the start, which was quadratic in the number of freed blocks (refilling 1 GB after Gc.compact: 753 ms to 643 ms)
* Sped up releasing GC block groups: released blocks leave the address-ordered block list in one pass instead of one erase each, which was quadratic while threads are stopped (Gc.compact of 1 GB: 112 ms to 83 ms)
* Shortened the large-allocation lock: a recycled large buffer is cleared after the lock is released, as a fresh one is, instead of stalling other threads' large allocations for the whole clear (4 threads allocating 12000 zeroed 1 MB buffers: about 15% faster)
* Fixed reserving room in an empty hash table allocating 2 buckets whatever the size asked for, so converting a map's value storage rehashed it over a dozen times; converting 300k IntMap entries is about 15% faster
* Std.parseInt no longer measures the whole string to look for a hex prefix
* Sped up toUpperCase and toLowerCase: a string with nothing to change comes back as it is, and one that changes is copied once from its first changed character (10000 unchanged 4 KB conversions: about 90 ms to 16 ms); substr and substring of a whole string return it without a copy
* Bounded String.indexOf on repetitive text: when first-character candidates keep matching the start of a long needle it switches to Two-Way search, linear in the text (a 16 KB needle in 1 MB of the same character: 253 ms to under 1 ms); ordinary searches keep the memchr path
* Generational collections set the remembered set's marks straight from its chunks instead of first copying every pointer into a temporary array
* Array<String>.sort boxes each String once instead of boxing both arguments on every comparison
* Conservative stack scanning no longer scans the whole large-object list for every stack word in its address range: after several such words in a collection it searches a sorted index, and the range shrinks back when large objects are freed. With 40000 large buffers, a collection with native frames on the stack fell from 2.4-4.6 ms to 0.8 ms
* Programs no longer load user32.dll at startup on Windows, which made starting and exiting about 1.1 ms slower than stock hxcpp: the critical-error dialog now looks MessageBoxA up when it is needed
* cppia safe casts to Int, Float, Bool or String skip their type check when the value's static type already passes it: the check boxed every value and called out of the JIT, so Float array code ran at a fifth of its speed
* cppia sets object fields directly again, except host fields at API level 500, which can hold typed functions: since HaxeFoundation/hxcpp#1324 every object field store went through a named lookup, and script allocation and virtual calls ran at a third to a sixth of hxcpp 4.3.53's speed in the JIT
* cpp.encoding.Utf8.decode allocates its result once at the exact size: it counts the UTF-16 units first, eight bytes at a time, instead of decoding into a buffer twice the input's size and copying out of it. That allocates 4x less for CJK text and 3x less for Greek; throughput is 15% higher on short strings, 3% on mostly-ASCII text and 5% to 9% lower on text with no ASCII (libhxcpp #196)

### Garbage collector

* Fixed weak maps whose entries lead from one map's key to the next map's making a collection slow: what each weak map's values reach is now marked before the next map is looked at, and the scan alternates direction, so such a chain no longer takes one pass, and a restart of the marking threads, per map. 2,048 chained maps took 17.3 ms of a major collection and now take 0.18 ms, whichever order they were registered in (libhxcpp #203)
* Fixed the collector freeing an object that a function still used when the stack held only the address of one of its fields: clang keeps &array->length instead of the array across a call when only the length is read later, and the stack scan took only pointers to an object's start (or 16 bytes in, with MSVC) and only at 8-byte-aligned addresses. Stack values up to eight pointer sizes into an object (64 bytes on 64-bit), 4-byte aligned, now keep it alive on every compiler (libhxcpp #269)
* The GC returns fully empty block groups to the system without HXCPP_GC_MOVING too, after a full collection that leaves much more memory than it needs and on Gc.compact (not under Emscripten, where WebAssembly memory never shrinks and a released group would only fragment it)
* Debug builds now trap when a GC block's row counts exceed its useful lines, before the counts skew the heap stats
* Fixed a data race in the large-allocation recycle list: the lock-free probe now reads a dedicated counter instead of scanning the vector concurrently with mutation (also fixed a skipped-entry bug when the locked recheck failed)
* Fixed GC finalizer-map corruption when a finalizer unregisters itself or another finalizer: dropping an unclosed haxe.zip Compress/Uncompress (whose finalizer calls the same close() as manual cleanup) invalidated the iterator the GC was holding - undefined behavior on every such collection. Dead entries are now unregistered before their callbacks run
* Fixed the collector freeing an object that a paused thread held only in a register, on Windows x64 with MSVC: the register capture recorded its own RBX instead of the thread's and never recorded RSI, and the registers the pausing function saved on entry lay just below the stack range scanned. A worker calling cpp.vm.Gc.safePoint() in a loop while another thread forced a collection lost its working array, and so could a thread entering a GC-free zone or collecting
* Fixed a thread running through a collection after leaving a GC-free zone just as the previous one ended: the end of that collection signalled it as if it had been paused, the signal stayed set, and its next pause for a collection returned at once - leaving a stale signal that let the collection after scan its stack while it ran. Collections now release only the threads they paused
* Fixed a process hanging or crashing as it exits while its threads end: a thread removes its root as it ends (since the typed thread API, #1336), and the root set it removed it from was a static, which the main thread had already destroyed among the destructors that run after main returns. The erase faulted while holding the root lock; on Windows the next thread to end then waited on that lock for ever inside the loader lock, and the process's exit waited on the loader lock. The set now lasts as long as the process, as its lock already did
* Fixed a process built with stack traces (-debug, HXCPP_STACK_TRACE, telemetry) or the debugger crashing as it exits while its threads end: an ending thread also removes itself from the stack map and the debugger's thread lists, statics the main thread had destroyed by then. They now last as long as the process
* Fixed the collector walking the GC roots without their lock: a thread that is starting or ending, or native code in a GC-free zone or on a thread hxcpp never knew, adds or removes roots without waiting for a collection, and the walk could follow a node erased or relinked under it - an access violation in the collector, or roots passed over and their objects freed. The collector now holds the root lock for the two walks only
* Fixed heap corruption in the moving/compacting GC (HXCPP_GC_MOVING) with HXCPP_ALIGN_ALLOC: the alignment padding added to the destination position was not deducted from the remaining hole length, so the free-space count drifted and an object could be relocated past the end of a block, corrupting adjacent objects
* Fixed the moving GC not adjusting pointers held by large (non-block) objects after a compaction, leaving them dangling
* Fixed compilation with HXCPP_GC_DYNAMIC_SIZE
* Fixed GC block row counts overflowing with HXCPP_GC_BIG_BLOCKS, which made the GC underestimate the live heap and collect on almost every new block
* Fixed HXCPP_GC_VERIFY reporting an unmarked row with the generational collector: its verification mark advanced the mark id a second time each collection, so dead objects' stale entries could match the current mark before they were cleared (hxcpp #1415)
* Fixed HXCPP_GC_BIG_BLOCKS stalling or running out of memory once the heap passed 2 GiB: the large allocation target was computed in an int (hxcpp #1339)
* Fixed a weak-key map keeping alive a value that references its own key, and so the key and everything reachable from it: values are marked only while their key is (hxcpp #1357)
* Fixed the generational GC freeing a thread's slot and scratch arrays: a collection while the thread object was being constructed promoted it, and its arrays were then stored without the write barrier
* Fixed a thread's scratch offset starting uninitialised, and a new thread being able to read its id before it was set
* Fixed the critical error handler never being rooted, so a collection could free it before a critical error called it
* Fixed more generational GC write-barrier gaps: dynamic iterators, enum parameters and strings, socket select results, file errors, MySQL field names, CFFI abstract toString, bound this pointers, and cppia dynamic members, call arguments, array conversion, JIT this-field updates and JIT enum construction
* Fixed a collection starting on another thread corrupting a block's fragmented row count, which skews the heap statistics that size working memory
* Fixed the members of large container objects (4000 bytes or more, such as cppia classes with many fields) never being marked, so they were freed while still referenced; with the generational GC marking one also corrupted block metadata
* Fixed weak references and weak map keys to constant objects (small boxed Ints, Bools, one-character and permanent strings) being cleared while still held
* Fixed allocating threads zeroing free blocks they then drop while a collection is pending
* Fixed constant allocations (Class objects, boxed one-character strings, frozen objects) being only 4-byte aligned
* Fixed the moving GC ignoring the pin flag on alloc finalizers, so val_gc_ptr allocations could move under native code
* Fixed the collector on ARM64 possibly missing a thread entering or leaving a GC-free zone
* Fixed a thread attaching while the GC switched to generational mode getting no remembered set, which crashed the next generational collection
* Fixed Sys.exit destroying the GC's containers and locks while other threads could still allocate
* Fixed a rare race where a thread starting while another thread collects could be handed rows that other threads are also given, so two live objects shared memory
* Fixed the GC freeing an object that a thread paused for a collection, or in a GC-free zone, held only in a register, on 32-bit Windows: the pausing function had saved that register below the scanned stack. Every target now copies the pausing frame along with the registers, as Windows x64 already did
* Fixed a weak map emptied by the GC keeping, and scanning on every collection, the bucket array of the size it had reached (2 MB after 100k keys); the array is dropped once the last key is collected
* Fixed an object held only through a @:nativeGen interface being freed: converting an object to the interface directly went through ObjectPtr's conversion operator, which skipped registering the interface's offset with the collector
* Fixed weak references to a method wrapped in a callable adapter (Haxe 5 signature adapters) being cleared while the method's receiver was still alive; the collector now follows the adapter chain to the receiver
* Fixed _hx_gc_freeze duplicating objects referenced more than once, recursing forever on cycles, and crashing in generational builds (it misread the size of nursery allocations)
* Fixed data races in the large-allocation path: the collection trigger, the large-allocation budget and the recycle hint were read and written by several threads without synchronization, and freeing a large buffer checked the recycle list outside its lock
* The large-allocation allowance now halves at each collection, down to what the heap needs, instead of keeping its peak for the life of the process: after one 400 MB buffer, later garbage no longer piled up to 800 MB before a collection
* An empty HXCPP_MINIMUM_WORKING_MEMORY, HXCPP_MINIMUM_FREE_SPACE or HXCPP_TARGET_FREE_SPACE is treated as unset again instead of stopping the program with a critical error
* Fixed programs with many threads allocating at once stopping with "Memory exhausted" while the heap was far from full: other threads could claim every block a thread had just added before it took one (HaxeFoundation/hxcpp#1289)
* Fixed releasing more managed memory than was reported wrapping the GC's large-allocation count, after which every GCChangeManagedMemory call forced a collection; negative GC tuning values and HXCPP_MINIMUM_WORKING_MEMORY, HXCPP_MINIMUM_FREE_SPACE and HXCPP_TARGET_FREE_SPACE values no longer become huge ones that stop collections, and cpp.vm.Gc's Int memory figures saturate instead of wrapping above 2 GB
* Gc.memInfo64(4) reports live bytes: the bytes of the objects that survived the last full collection (every major collection is one), next to MEM_INFO_USAGE, which counts every 128-byte line a live object touches, so fragmentation can be measured. The value has no named constant in Haxe's cpp.vm.Gc yet (libhxcpp #83)
* __hxcpp_gc_census() counts the live objects of each class, with their bytes, in any build, so a leak can be found without rebuilding in debug for Gc.trace. Call it as untyped __global__.__hxcpp_gc_census(); it runs a major collection and returns rows of { name, count, bytes }, most bytes first. An object with no pointer fields that only a local variable holds is not counted, since on the stack it cannot be told from raw memory (libhxcpp #82)
* GC debugging aids are switched on with defines instead of by editing Immix.cpp: HXCPP_GC_SHOW_MEM_EVENTS, HXCPP_GC_SHOW_FRAGMENTATION, HXCPP_GC_PROFILE_COLLECT, HXCPP_GC_FIXED_BLOCKS and HXCPP_GC_WATCH=<address>. Fixed HX_WATCH builds crashing at their first collection, a collector report printed just before a trap being lost in the output buffer, and the memory event log printing block counts as the wrong type on 64-bit (libhxcpp #87)
* Fixed threads allocating while another thread added blocks to the heap crashing on ARM64, such as Apple Silicon Macs, with a null block in GlobalAllocator::GetNextFree: the free-block list's new slot and its larger size were written with nothing ordering them, so a thread reading the list without the lock could see the size first and read a slot not written yet (libhxcpp #254, HaxeFoundation/hxcpp#1289)

### Threads

* Fixed a thread still running at process exit using runtime statics outside the collector after their destructors ran: the cppia module lock, the young-value log's lock off Windows, the CFFI kind maps and their lock, the library loader's maps, path list, error string and lock, cppia's variable names, the environment lock, two result buffers and the profiler and telemetry statics. Like the collector's since #67, they are now allocated once and never destroyed, and the kind maps are made on first use, as an extension can share a kind from a static initializer (libhxcpp #371, HaxeFoundation/hxcpp#1433)
* An uncaught exception in a sys.thread.Thread now prints the exception instead of silently terminating the whole process with no diagnostic; the thread's closure is released when it finishes instead of being pinned by the thread handle
* Fixed sys.thread.Lock timed waits breaking after ~24.8 days of process uptime on Windows (was built on the 32-bit clock(); now uses the performance counter, as haxe.Timer.stamp does - the tick count first used instead moves only every ~15.6ms, which made every timed wait come due up to a tick late)
* Fixed every Thread.create on Windows leaking a kernel thread handle for the process lifetime
* Fixed native threads that touch a Haxe thread API leaking a semaphore (a kernel event handle on Windows) per thread, and Lock.wait/timed waits overflowing for very large timeout values
* Fixed a lost wakeup in sys.thread.Deque on Windows: with multiple blocked consumers, coalesced signals could leave a consumer asleep while items sat in the queue
* Fixed sys.thread.Semaphore on Linux throwing spurious exceptions when a signal interrupts acquire/tryAcquire (EINTR is now retried)
* Fixed sys.thread.Semaphore.tryAcquire on Apple platforms truncating fractional timeouts to whole seconds (0.5 became 0), and a dispatch semaphore leak per Semaphore object
* Fixed Lock and Semaphore timeouts and haxe.Timer.stamp on Linux, Android and Apple following the wall clock: changing the system time cut a wait short or stretched it by the change. They use the monotonic clock (hxcpp #887)
* Fixed a thread polling Mutex.tryAcquire, Condition.tryAcquire, Semaphore.tryAcquire(0) or Lock.wait(0) without allocating deadlocking the process when another thread started a collection
* Fixed a failure to start a thread terminating the process; Thread.create throws "Could not create thread" again
* Fixed collecting a Semaphore with permits still taken crashing on macOS and iOS, and Semaphore(-1) crashing there on first use
* Fixed thread wait timeouts that were negative, NaN, huge or under a millisecond failing, spinning or not waiting
* Fixed Windows semaphores refusing more than 134 million permits, and failed semaphore construction leaking its native part
* Fixed natively attached threads all getting the main thread's id 0, and created threads possibly getting 0 too
* Fixed a ThreadLocal reading the value of the collected ThreadLocal whose slot it reused, or a legacy __hxcpp_tls value with the same id
* Fixed debugger, debug and telemetry builds aborting on macOS when a thread ends after main returns: the debugger's and the stack map's mutexes were destroyed with the other statics, and libc++ throws when a destroyed mutex is locked
* Fixed Semaphore.tryAcquire throwing "Failed to wait for semaphore" on Linux and Android for negative, NaN and huge timeouts, and returning early on Windows for huge ones; sub-millisecond waits on Windows now round up instead of returning at once, so Lock.wait no longer busy-polls the last millisecond of a timed wait, and Lock.wait with a huge timeout no longer spins where time_t is 32-bit
* Fixed the Windows main and natively attached thread objects holding GetCurrentThread's pseudo-handle, so setName and getName called from another thread named that thread instead; and fixed Scratch's copy assignment (Haxe 5) keeping its old view and release function and freeing the malloc path twice
* Made hx::NativeAttach and hx::AutoGCFreeZone non-copyable: a copy duplicated the guard's ownership, so one scope detached the thread or left the GC-free zone twice
* Fixed values stored in a ThreadLocal staying alive for the life of every thread that set them after the ThreadLocal itself was collected
* Fixed hx::thread::Scratch (Haxe 5) handing out a live buffer again after allocations were released out of order, and placing reference counters and data at unaligned offsets

### Strings, numbers, Dynamic and reflection

* Fixed cpp.Random.int with a bound above 2^30 never returning values from 2^30 up: it used 30 bits of each draw. Such a bound now uses all 32, without favouring any value. Smaller bounds give the same values for a seed as before (libhxcpp #276)
* Fixed String.substr with a large length and a positive start, such as `"abc".substr(1, 0x7fffffff)`, ending the process with Memory Exhausted: the length plus the start overflowed an Int, so the length was not clamped to the characters left (libhxcpp #279)
* Fixed an ObjectMap holding Int64 values rounding them all to the nearest Float when a Float was set: it converted its Int64 storage to Float storage, which loses every value past 2^53. It now converts to Dynamic storage, as the other maps do (libhxcpp #282)
* Fixed a field write through reflection to a boxed Int64 from -1 to 255 changing every other boxing of that value: those boxes are shared constants. Writing `hi` or `lo` on one now throws, and a box of a value outside that range can still be changed (libhxcpp #295)
* Fixed setting `hi` on a boxed Int64 through reflection giving a high word of all ones whenever the low word's top bit was set: the low word was sign-extended before being combined (libhxcpp #296)
* Fixed dividing the minimum Int64 by -1, or taking its remainder, ending the process with an integer overflow trap on x86. The quotient now wraps to the minimum and the remainder is 0, as on the other Haxe targets (libhxcpp #326)
* Made Std.parseFloat and Float-to-String formatting independent of the process locale: host frameworks (GUI toolkits, audio libraries, plugin containers) that call setlocale after startup no longer flip the decimal separator and break float parsing, printing, and serialization (uses explicit "C" numeric locale on Windows, macOS, glibc and Android 21+)
* Calling a Dynamic value that is not a function now throws "Cannot call ..." at API level 500 (Haxe 5) instead of silently returning null, matching the other targets; API level 430 and below keep the old behavior
* Math.round/fround no longer double-round (the largest double below 0.5 rounded to 1 where every other target gives 0), Math.floor/ceil/round of NaN is a defined 0 on every platform (was undefined per-platform behavior), and Type.getClassFields(Math) reports the full field list
* cpp.encoding hardening (new marshal API surface): Ascii.decode no longer truncates at the first NUL byte; malformed UTF-8 (bad continuation bytes, overlong forms, codepoints beyond U+10FFFF) throws instead of producing mojibake, desynchronized decodes, or leaking uninitialized memory into the decoded String; decoded ASCII/char strings are properly NUL-terminated; a lone trailing surrogate reports "Invalid UTF16" instead of an internal view error; the all-ASCII detection is a byte scan instead of a triple decode
* Type.resolveClass no longer crashes when called by a native host before any class has booted
* Normalized float exponent formatting to minimal digits ("1e-7" instead of "1e-07"), matching other targets
* UTF-8 decoding replaces malformed input with U+FFFD instead of decoding it to unrelated characters: stray and missing continuation bytes, overlong forms (such as C0 AF for /), encoded surrogates and values above U+10FFFF
* Haxe code is compiled with -fwrapv on gcc and clang, so Int overflow wraps as it does on the other targets instead of being undefined behaviour the optimiser may exploit
* Fixed Dynamic + with boxed Int64 operands producing a string concatenation of the two numbers; Int64 addition now stays in 64-bit math (no precision loss via double), and Int + Int keeps an Int-typed result consistent with - and * (also avoids boxing a double per addition)
* Fixed equal strings hashing differently and missing each other in string maps in two cases: strings created from bytes (haxe.io.Bytes.toString, file/socket reads of non-ASCII text) stored their pre-computed hash at an address the hash reader did not use for UTF-16 strings, and strings containing astral-plane characters (emoji) hashed surrogate halves individually while compile-time literals hashed real UTF-8 - so a literal key and an equal runtime-built key could not find each other
* Fixed comparing a statically-typed number with a Dynamic skipping the runtime type check: 5 == ("5":Dynamic) was true (the string was parsed as a number) and 0 compared equal to non-numeric objects; mixed string/number comparisons also answered != incorrectly
* Fixed ++/-- on Dynamic values and untyped fields rewriting Int values as Float (disabling downstream Int fast paths) - Int values now stay Int
* Fixed converting a null function value across compatible Callable signatures producing a non-null callable (the universal `if (callback != null) callback()` idiom then threw instead of skipping)
* Fixed out-of-bounds read looking up a missing field on an anonymous object with exactly 5 fields, and missed lookups when field-name hashes collide
* Fixed String.fromCharCode with negative codes corrupting global memory (now throws), and made its lazy lookup-table init thread-safe
* Fixed charAt/substr on non-ASCII byte strings in legacy (non-smart-strings) builds passing negative char codes
* Fixed UTF-16 surrogate-pair validation: a lone high surrogate no longer swallows the following character, produces corrupt code points, or scans past the end of the buffer when converting to UTF-8 (out-of-bounds read)
* Fixed comparison of boxed Int64 values above 2^53 (was routed through double, making distinct values compare equal)
* Fixed null Dynamic operands crashing in -, *, ++ and -- (now treated as 0, consistent with +, / and %)
* Fixed Std.parseInt undefined behaviour passing non-ASCII chars to isspace, and made overflow behaviour platform-independent (decimal values saturate to the Int range instead of depending on the platform's long size)
* Fixed String(unsigned int) appending a literal "d" (from a "%ud" format) for raw unsigned ints formatted via the runtime
* Fixed Std.string of NaN/Infinity to match other targets ("NaN", "Infinity", "-Infinity") instead of platform printf output ("-nan(ind)", "inf")
* Fixed Std.string(Float) losing precision: it now prints the fewest digits that read back as the same Float (0.1+0.2 prints "0.30000000000000004", the smallest denormal "5e-324"), so String<->parseFloat is lossless and matches other targets
* Fixed out-of-bounds read when deleting a fixed field of an anonymous object (Reflect.deleteField)
* Fixed String.indexOf with a negative start index reading out of bounds and returning a bogus negative result (now clamps to 0, matching other targets)
* Fixed String.lastIndexOf with a negative start index returning -1 instead of matching at index 0 (now clamps to 0, matching other targets)
* Fixed Dynamic modulo (%) dereferencing a null operand without a guard (now coerces null to 0 like the other dynamic operators)
* Fixed a Dynamic or Any Bool comparing equal to the number 1 (or 0): a Bool known only at run time now equals only another Bool, as on the other targets (hxcpp #1009)
* Fixed small Int64 values (-1 to 255) boxing as Int: they came from the boxed Int cache, so Type.typeof and the Int64 type checks saw an Int. They have a cache of their own (hxcpp #1278)
* Fixed long and unsigned long, and so size_t, being ambiguous when converted to Dynamic on macOS, where int64_t is long long: an Int default of -2147483648 failed to compile there (hxcpp #621, #1214)
* Fixed cpp.encoding.Utf16 without smart strings (-D disable_unicode_strings): decode works instead of throwing, and encode and the byte and char counts read the string as UTF-8 instead of one character per byte
* Fixed cpp.encoding.Ascii without smart strings taking any string as ASCII: isEncoded checks the bytes and encode rejects non-ASCII text
* Fixed Int -2147483648 % -1 crashing the process; it gives 0, as on the other targets
* Fixed Type.createInstance and Type.createEmptyInstance crashing on classes without a constructor (interfaces, Int, Math...); they throw
* Fixed wchar_t strings with values above U+10FFFF overrunning their buffer, and wchar_str() and ConvertToWChar mangling characters outside the BMP where wchar_t is 32 bits
* Fixed haxe.Utf8.charCodeAt with a negative index and NativeString.parseSubstrFloat with a negative start or huge length reading outside the string
* Fixed string headers and memoized hashes being read and written through misaligned pointers
* Fixed cpp::Variant's <= with a String acting as <, so equal strings compared false (native code and externs; generated code was not affected)
* Fixed cpp.NativeString.parseInt and parseSubstrInt failing to link, as the runtime never defined __hxcpp_parse_substr_int. They give 0 for text that is not a number
* Fixed StringTools.urlDecode replacing every character above 127 in a non-ASCII string with ?
* Fixed anonymous objects not finding fields with non-ASCII names: Reflect.field read null, hasField was false, and setField added a second field of the same name
* Fixed Bytes.ofString, StringTools.urlEncode and utf8_str() throwing Invalid UTF16 on a string holding a lone surrogate; it is encoded as U+FFFD, as trace and Sys.print already did
* Fixed comparing a String with a Dynamic depending on the static types: ("5":String) == (5:Dynamic) and ("true":String) == (true:Dynamic) were true; a Dynamic operand now goes through the runtime type check
* Fixed -0.0 losing its sign when boxed: it came from the small Int cache, so 1/(d:Float) was Infinity and Type.typeof(d) was TInt
* Fixed Std.parseFloat reading words and hex as numbers through strtod: "info" and "inferior" gave Infinity and "0x10" gave 16. They give NaN, NaN and 0, as the Haxe spec says; "Infinity" is still read, as JavaScript reads it
* Fixed haxe.Utf8 keeping only the low 16 bits of characters above U+FFFF, and writing invalid code points as they were; they become U+FFFD. Without smart strings it also read past the requested range
* Fixed toUpperCase and toLowerCase on a non-ASCII string returning a string that did not equal the same ASCII text: "\u0131".toUpperCase() == "I" was false, so map lookups and switches on it missed
* Fixed substr and substring replacing half of a split surrogate pair with U+FFFD, so s.substr(0, 2) + s.substr(2) did not give back s; the halves are kept, as JavaScript keeps them, and still encode to UTF-8 as U+FFFD
* Fixed Reflect.hasField returning false for every field of a fixed anonymous object (@:fixed, up to 5 fields) that Reflect.field and Reflect.fields found
* Fixed formatting an anonymous object on one thread making another thread's anonymous objects print as "...": the nesting limit was one counter for the whole process; it is per thread

### Arrays and Bytes

* Fixed Array<Dynamic>.concat changing its source: it converted the source's storage for the tail's elements, and a typed tail fixed both arrays to its type, so a later push of a String to either lost the value. The result now gets the storage, and the source is left alone. A copy, slice or splice of a typed array seen as Array<Dynamic> is no longer fixed to the source's type either (libhxcpp #293)
* Fixed a search of an Array<Dynamic> for a value of another type than its elements, such as `indexOf("missing")` on one holding Ints, converting the whole array as if the value were being added: contains, indexOf, lastIndexOf and remove boxed every element, or rewrote Int elements as Float for a Float, even on a miss. A search now compares the elements where they are, with the same results (libhxcpp #281)
* Fixed formatting an array in one thread printing `[...]` while another thread was formatting a nested array: the recursion depth that stops at 5 levels was shared by every thread. It is now per thread, as an anonymous object's already was (libhxcpp #277)
* Out-of-range reads on an untyped array now return null instead of a boxed 0/false from the typed backing store
* Mixing Int64 and Float values in an untyped array now promotes to object storage instead of silently rounding Int64 values beyond 2^53 through a double
* Fixed Array<Dynamic>.concat/blit with an empty untyped operand silently corrupting the receiver: it installed byte storage, so a later push(300) stored 44 and push(-1) stored 255
* Fixed Array<Dynamic>.resize on a fresh untyped array: the result reported length 0, pop/shift/copy/slice/concat ignored the elements, and the first typed push rewrote the null elements as 0/false
* Fixed untyped-array equality operators: comparing a wrapped array with null was inverted, == against a typed array permanently froze and retyped the array as a side effect of comparing, and == / != could both be true for the same operands (now identity comparison, like all other array comparisons)
* Fixed memcmp on an empty untyped array returning inverted results (reported two empty arrays as different and an empty vs non-empty as equal)
* Fixed bool-element untyped arrays mislabeling their storage after copy/slice/concat/splice, which made a later push(5) silently store true
* Fixed heap corruption sorting arrays of Bool or small integer element types (Array&lt;Bool&gt;.sort, cpp.UInt8/Int16/etc): the buffer was reinterpreted as an array of Dynamic and read/written out of bounds
* Fixed Array.resize with a negative size zeroing memory before the array buffer
* Fixed integer overflow in array growth size math: huge reserve/resize requests now throw a catchable exception instead of corrupting the heap, and pushing past ~2GB of buffer no longer hangs in an infinite loop
* Fixed integer overflow in Array.splice with huge lengths (now clamps like other targets) and rejected negative element counts in array blit
* Fixed haxe.io.Bytes.fill with a negative position writing before the buffer (GC heap corruption)
* Fixed array sizes, blit offsets, out-of-range writes and join lengths overflowing int and writing outside the buffer; they throw instead
* Fixed shrinking an array with unmanaged data to zero handing that memory to the GC
* Fixed Array.sort crashing, corrupting the heap or hanging when the comparator is inconsistent (one returning random results to shuffle, for example) or changes the array it sorts: both sorts use a stable merge sort that stays in range whatever the comparator returns
* Fixed copying an array crashing with telemetry's allocation tracking on: the tracker read the type of an object whose constructor had not run
* Fixed Array.filter called through reflection or a Dynamic keeping the value a predicate wrote into the slot instead of the value it was given, so it disagreed with a direct call
* Fixed cpp.marshal.View (Haxe 5) reinterpret and compare narrowing 64-bit lengths: reinterpreting a view of 4 GiB or more to a wider element type gave the wrong length, and compare could report views of different lengths as equal; fill uses a 64-bit index

### Sockets and TLS

* Fixed a peer certificate from sys.ssl.Socket.peerCertificate() reading freed memory once the socket closed: it pointed into the TLS session's copy, which closing frees. It is now a copy of its own. A certificate from Certificate.next also keeps the certificate whose chain it is in alive, which it did not, so collecting that one first left it pointing at freed memory (libhxcpp #291)
* Fixed cpp.net.Poll on Windows missing a failed nonblocking connect after the first 64 read sockets, or on a socket polled only for writing: Windows reports the failure only in the exception set, which held just the first 64 read sockets. It now holds every read and write socket, and a failure is reported for the list its socket is in, as poll's POLLERR is elsewhere (libhxcpp #304)
* Fixed a prepared cpp.net.Poll not keeping its sockets alive: it held only their descriptors, so once nothing else referenced a registered socket, a collection finalized it and closed the connection while the poll was still watching it. The poll now keeps the sockets of its last prepare (libhxcpp #286)
* TLS connections now require TLS 1.2 or newer - the bundled mbedtls preset still negotiated the deprecated TLS 1.0/1.1 with downgrade-capable peers
* A UDP datagram larger than the receive buffer on Windows now returns the truncated data like posix instead of throwing a spurious "EOF" and discarding it (WSAEMSGSIZE)
* Added the missing EINTR retry to socket send and accept - any signal (profilers, child-process reaping) made them throw a bogus "EOF" and the connection got closed; an interrupted blocking connect now reports "Blocking" (the connect continues asynchronously per posix) instead of "EOF"
* Socket listen and setBlocking failures now throw instead of failing silently (a failed listen left the app believing it was accepting connections); shutdown throws except for the defensive not-connected case
* Accepted sockets are now close-on-exec (posix) like freshly created ones: accepted connections leaked into child processes
* Socket close no longer retries on EINTR (posix releases the descriptor regardless, so the retry could close a descriptor just handed to another thread) and runs in the GC free zone so a lingering close cannot stall collection
* Hardened the socket/TLS buffer bounds checks against integer overflow in position+length
* Updated mbedtls to 3.6.7, the long-term-support release (from 2.28.2, whose support ended in 2024): TLS 1.3 is negotiated when the peer offers it, and MSVC builds use AES-NI. Native code that calls mbedtls directly meets the 3.x API (see mbedtls's docs/3.0-migration-guide.md)
* Poll now reports a socket that closed or failed: on Windows it also waits on the error set, and when select() fails every registered read socket is reported so the caller finds the dead one; on Linux and macOS POLLERR and POLLNVAL count as ready
* TLS servers resume sessions with RFC 5077 tickets, so a returning client skips the full handshake (30 to 50 times more returning-client connections a second in testing); -D HXCPP_SSL_NO_TICKETS builds without them
* mbedTLS's symbols are compiled hidden under every toolchain, including watchOS's and custom ones, so a library loaded later with its own mbedTLS (a Lime ndll, for example) cannot bind to hxcpp's copy
* UDP sockets no longer get SO_REUSEADDR outside Windows: on Linux it let two sockets share a port, so a bind to port 0 could hand out one already in use
* Fixed an operator-precedence bug destroying every mbedtls error code reported from SSL (eleven call sites reported "UNKNOWN ERROR CODE (0001)" instead of the real failure)
* Fixed sys.ssl writeByte silently dropping the byte on would-block/error and readByte turning a non-blocking retry into a spurious end-of-file
* Fixed Socket.select smashing the stack on Linux/macOS when a descriptor number reaches FD_SETSIZE (1024) - the guard only counted sockets, valid on Windows where fd_set is a counted array, while posix fd_set is a fixed bitmap; selecting on a closed socket (fd -1) had the same effect and both now throw a descriptive error
* Fixed sys.net/sys.ssl reads and writes that hold a raw pointer into a GC array across a blocking call: TLS reads/writes now stage through a stack buffer (mbedtls re-enters the GC-visible world mid-call) and plain socket send/recv pin the buffer in the scanned frame, closing a heap-corruption window in moving-GC builds
* Fixed Socket.connect doing a dynamic field lookup (and potentially throwing) inside the GC free zone - a caught "Invalid socket handle" left the thread permanently marked as parked, letting the collector run concurrently with live code
* Fixed Socket.setTimeout: a negative value configured a random timeout from uninitialized stack memory on posix (now throws), a sub-millisecond value on Windows rounded to 0 = block forever (now 1ms minimum), and huge values overflowed; setting the timeout now reports failure instead of silently doing nothing
* Fixed Socket.select on Windows reporting errno (always garbage) instead of WSAGetLastError, and both selects now sample the error code before leaving the GC free zone, which can clobber it
* Fixed socket poll reporting sockets from a previous poll as ready after a poll error (stale index lists are now terminated)
* Fixed sockets leaking into child processes on Windows: created sockets are no longer inheritable (WSA_FLAG_NO_HANDLE_INHERIT), accepted ones have the flag cleared, and sys.io.Process hands a child only its own three pipe ends (PROC_THREAD_ATTRIBUTE_HANDLE_LIST) - a connection the server closed stayed open until every child started while it was open had exited, and a closed listener kept taking connections. On Linux sockets are now created and accepted close-on-exec atomically (SOCK_CLOEXEC, accept4), leaving no window for a process another thread starts
* Fixed resolving "255.255.255.255" (UDP limited broadcast) throwing "Unknown host" - inet_addr's error value collides with the broadcast address
* Fixed sys.ssl Certificate loading with a null CA chain crashing (the null check tested the wrong handle), and message digests over-allocating their result 4x
* Fixed sys.ssl.Digest.sign and verify overflowing a 32-byte buffer with SHA-384 and SHA-512 digests
* Fixed mbedtls on Windows failing every lock -- "CTR_DRBG - The entropy source failed" -- for code that is not hxcpp's in a program that never used sys.ssl, such as a static Lime build's curl: its mutexes are now installed before main
* Fixed closing a listening sys.ssl.Socket freeing the TLS configuration its accepted connections run on: they read freed memory on every record afterwards, which on mbedtls 3.6 and Linux crashed in a renegotiation the garbage asked for. A configuration now lives until its handle is closed and the last connection set up on it has gone
* Fixed TLS certificate verification failing on iOS and tvOS, which have no root store to load: a chain mbedTLS cannot trust is judged by the system's trust, and a wrong hostname, an expired certificate or a bad signature is still an error (hxcpp #1331, #570)
* Fixed an SSL server crashing when an accepted socket handshakes after its listener was closed and collected, and, on Haxe 5, any SNI handshake after a collection: the SNI callback, certificate, key and CA the configuration uses were not kept alive
* Fixed sending or receiving with an empty Bytes growing its data to length 1
* Fixed SSL read and write crashing on TLS errors such as a corrupted record from the peer or writing after close: mbedTLS error codes were used as byte counts; they throw the mbedTLS error now
* Fixed the SSL SNI callback reading the server name past its length
* Fixed the SSL socket binding accepting any value as a socket handle; it throws "Invalid socket handle" like the other socket functions
* Fixed macOS leaking the whole system root certificate store each time the default certificates were loaded for a TLS context
* Fixed socket polling on 64-bit Windows: fd_set allocations and copies were sized 4 bytes short of the socket array, so select() was handed a corrupted socket, failed on every call, and Poll reported no socket ready
* Fixed a TLS write to a peer that had gone (one that left mid-handshake, or closed without close_notify) ending the process with SIGPIPE on Linux; it now fails like a plain socket write
* Fixed formatting a host address on macOS and the BSDs returning "[inet_ntoa error]" when several threads did it at once; it now uses inet_ntop into a buffer of its own
* Added mbedTLS providers: in a static build, a library that bundles mbedTLS (Lime 8.4.0 does) can set hxcpp_mbedtls_provider to a file describing its copy, and sys.ssl is built on that copy instead of libhxcpp's own, so the app links one mbedTLS. docs/MbedTLSProvider.md describes it
* Fixed a socket dropped without close keeping its descriptor open for the life of the process; a collected socket closes it. Close sockets explicitly for timely release
* Fixed a positive socket timeout under a microsecond turning into no timeout on POSIX; it rounds up to one microsecond, as Windows already rounded sub-millisecond timeouts up
* Fixed Socket.select, fast_select and Poll.events starting their whole timeout again after every signal on POSIX, so a stream of signals could keep a 50 ms wait blocked indefinitely; an interrupted wait goes on for what is left of it

### Files, processes and the system

* Fixed FileSystem.stat giving a date in 1901 to 1969 for a file time after January 2038: the native times were cut to a 32-bit Int. They are now passed as Float seconds (libhxcpp #321)
* Fixed a zero-length FileInput.readBytes growing an empty Bytes buffer, and making eof() true early on a file read with read-ahead: reading nothing now changes nothing (libhxcpp #275)
* Fixed Process.close on Windows waiting while another thread read the child's output and a descendant of the child still held the pipe, as a runner that reads on a thread and closes at a timeout does: CloseHandle waited for the pending ReadFile until the descendant exited. Close now refuses new pipe reads and writes and cancels the ones in progress with CancelIoEx first (libhxcpp #261)
* Improved Sys.time() resolution on Windows from ~15.6ms to sub-microsecond (GetSystemTimePreciseAsFileTime with a Win7 fallback)
* Writing to a dead child process's stdin no longer kills the whole host process via SIGPIPE on Linux/macOS - it throws like other closed-stream writes (SIGPIPE is now ignored process-wide once sys.io.Process is used, and restored to its default in the children it starts)
* Process.kill/exitCode/getPid after close() now throw instead of operating on a recycled OS handle - kill() could terminate an unrelated process and exitCode() hang forever
* A child process killed by a signal (crash, kill()) no longer reports exit code 0: exitCode() returns 128+signal (shell convention); a command that cannot be executed reports 127 instead of 1
* Process pipe reads/writes now retry on EINTR instead of reporting a bogus EOF mid-stream (silent output truncation under signals), and a failed stdin write throws instead of making writeFullBytes spin forever
* Process pipes are now close-on-exec: concurrently spawned children no longer inherit each other's descriptors, which held stdout/stderr open so reads hung past child exit; closing an unconsumed process also reaps the zombie if it already exited
* The forked child no longer allocates GC memory in the exec-failure path (deadlock risk in multithreaded apps) and uses _exit instead of running the parent's atexit handlers; a quote embedded in the Windows command name is rejected instead of smuggling extra arguments
* Sys.setCwd throws when the directory cannot be set, as the other targets do, and on Windows updates the drive's current directory variable (=X:) as the CRT does
* Process start failures on Windows say why: the native error carries the system message and error code
* FileSystem.stat throws for a path that cannot be read, as HL, neko and eval do, instead of returning a FileStat of zeros
* Fixed Sys.sleep with a negative duration hanging ~49.7 days on Windows (schedulers computing sleep(deadline-now) could dip below zero)
* Fixed FileSystem.kind/isDirectory misclassifying special files (the S_IF* constants were tested as bit flags: sockets reported as "file", block devices as "dir")
* Fixed File.getContent/getBytes silently returning truncated data for huge files (32-bit length math), leaking the file handle on the length-error path, and now reporting "file too large" instead of wrapping
* Fixed FileSystem.fullPath on Windows returning uninitialized memory for paths longer than MAX_PATH, and a one-character stack overflow in readDirectory at exactly MAX_PATH
* Fixed a race between Sys.getEnv and Sys.putEnv (putenv can free the storage a concurrent getenv result points into) - environment access is now serialized
* Fixed Process.exitCode(false) on Windows conflating exit code 259 with "still running" (could poll forever) and reading an uninitialized exit code when the status query failed; on Linux a stale EINTR turned the non-blocking poll into a 100% CPU busy-wait
* Fixed sys.io.Process resource leaks: a failed CreateProcess (e.g. executable not found) leaked six pipe handles per attempt on Windows, partial pipe/fork failures leaked descriptors on posix, and an unchecked CreatePipe could close arbitrary process handles via uninitialized stack values
* Fixed crash writing to the null device on Windows
* Fixed Windows console writes larger than 4096 UTF-16 units being silently discarded while reporting success (output is now converted and written in chunks), and fixed the broken surrogate constants in the partial-write accounting
* Fixed sys.io.Process.close followed by stdin.close closing a stale (possibly recycled by the OS) handle
* Fixed Date where time_t is 32 bits (32-bit Linux and Android): new Date(...) after 2038 or before 1902 gave 1969-12-31 23:59:59, and such a time read back wrapped round. Those dates are converted by calendar arithmetic, with the zone's offset taken 28 years closer, where the calendar repeats
* Fixed Sys.print and Sys.println of a null value printing (null), or crashing where the compiler turns the printf into puts(NULL); they print null (hxcpp #964)
* Fixed FileStat.ctime on Linux, macOS, FreeBSD and NetBSD reporting when the file's status last changed: it is the creation time, as on Windows, wherever the file system records one (hxcpp #1063)
* Fixed a failed file write (disk full, a closed pipe) aborting the process with "GCFree Zone mismatch" instead of throwing
* Fixed Sys.getCwd returning null for long paths, reading an unfilled buffer for long paths on Windows, and Sys.programPath writing past its buffer on Linux
* Fixed Process.exitCode returning 0 when called again on POSIX, and kill and close acting on a pid that was already reaped
* Fixed Date.getTimezoneOffset on Windows leaving out daylight saving time (300 in New York in July, where the other targets give 240)
* Fixed Sys.environment on Windows garbling non-ASCII values, such as a user profile path, by decoding the ANSI code page as UTF-8; it reads the wide environment, as Sys.getEnv does
* Fixed a negative time with milliseconds landing on the wrong second: Date.fromTime(-500) was 1970-01-01 00:00:00 UTC instead of 1969-12-31 23:59:59
* Fixed FileOutput.close and File.saveContent reporting success when the final write fails at close (a full disk, /dev/full); close throws file_close, as the other file operations do
* Fixed files opened through sys.io.File leaking into child processes on POSIX: they are opened close-on-exec, as sockets and process pipes already are
* Fixed Process.exitCode returning 0 when the child's status cannot be read (the host reaped it, or the wait failed); it throws process_exit with the reason, on POSIX and Windows
* Fixed a POSIX process that fails to start (missing, or not executable) being created anyway and exiting 127; the constructor fails with the system's reason, as on Windows, and a program that really exits 127 is unaffected. Pipe and fork failures report their reason too
* Fixed the first POSIX process launch replacing the host's SIGPIPE handler with SIG_IGN; SIGPIPE is blocked only in the thread writing to a child's stdin, for that write, which still throws EOF when the child has gone
* Process pipe reads and writes of zero bytes return 0 at once, without touching the buffer or entering a GC-free zone
* Fixed File.getContent and getBytes returning nothing for files that report a size of 0, such as Linux /proc files, and failing on unseekable inputs; they read to the end when the size is zero or unknown, and keep what was read when a file holds less than its size said
* Fixed a POSIX child starting with its stdin, stdout or stderr closed when the parent had that descriptor closed: the pipe took the same number and kept close-on-exec through a dup2 onto itself
* _hx_std_process_communicate(process, input, timeout, maxOutput) runs a child without the pipe deadlocks of the blocking stream API: it writes stdin while draining stdout and stderr together, can keep only the first maxOutput bytes of each, kills the child at a deadline, and returns once the child exits even when a descendant keeps a pipe open. Haxe's sys.io.Process has no method for it yet; call it through untyped __global__ with the process's handle (libhxcpp #214)

### Regular expressions, zlib and databases

* Fixed a SQLite result set that outlived every other reference to its connection losing its unread rows: a collection finalized the connection, which closed the database and the live statement with it, and iterating then ended without an error. A result now keeps its connection alive (libhxcpp #290)
* Fixed every SQLite result adding its column names to the permanent string pool, so a program that ran queries with changing column names, such as generated aliases, kept every name it had ever seen. The names are ordinary strings now, collected with the result and its rows: an anonymous object marks the names of its fixed fields, which a full collection of a million of them does not measurably slow (libhxcpp #274)
* Fixed every failed sys.db.Sqlite.open leaking its native connection handle: SQLite allocates one even when the open fails, and only closing it frees it (libhxcpp #273)
* Fixed SQLite TEXT values that hold a NUL character coming back cut off at it, from a row's fields and from getResult: they were read as C strings instead of by their byte count (libhxcpp #272)
* A zlib stream requesting a preset dictionary (FDICT) now throws instead of looping forever (denial of service on hostile input); zlib failures now include the error code and zlib's message text instead of a bare "ZLib Error"
* MySQL: logs in to MySQL 8 and later servers (caching_sha2_password, sha256_password and auth switch requests, with the password RSA-encrypted under the server's key when the connection is not encrypted) and connects over TLS, with sslMode from disabled to verifying the server's identity. MySQL 8's default collation, utf8mb4_0900_ai_ci, and the other missing charsets are known
* MySQL: connectTimeout, readTimeout and writeTimeout bound every wait, and the connect timeout is one deadline for the whole open. TCP keepalive can be enabled and read back. Errors carry the server's error number and SQLSTATE and never include the statement, and a lost connection fails with CR_SERVER_LOST. New ping, errno, sqlstate and thread id accessors
* MySQL: results can be streamed a row at a time instead of read whole, and the insert id, affected rows, server version and server status are available without extra queries
* MySQL and SQLite: values are read exactly. Integers are an Int or an Int64, DECIMAL is its exact text, DATE, DATETIME and TIMESTAMP are UTC with their fractional seconds, NULL is null, and SQLite INTEGER keeps all 64 bits. Dates before 1970 no longer end the process on Windows
* MySQL: queries and escaped values are sent by their UTF-8 byte length (non-ASCII text cut the end off a statement), escaping follows the server's NO_BACKSLASH_ESCAPES status, a write's result has no rows instead of throwing, floats are parsed in the C locale, and counts or lengths no server sends are refused instead of crashing the process
* SQLite: a failed step finalizes its statement at once and reports SQLite's own message, so the next statement and close() no longer fail as well. FTS5 can be enabled with -D HXCPP_SQLITE_FTS5
* MySQL and SQLite: the functions behind the additions above (streaming, insert id, affected rows, server status, TLS and keepalive state, SQLite's autocommit state) are declared in hx/StdLibs.h, so a driver binds them with @:native without declaring them itself
* Removed the HXCPP_SQLITE_JSON1 define, which did nothing since SQLite builds the JSON functions in, and documented HXCPP_SQLITE_FTS5
* Applied PCRE2's security backports for 10.42, including a heap overflow in pcre2_match with (*LIMIT_HEAP=n)
* Updated SQLite to 3.54.0 (from 3.51.2), which fixes a bug that could corrupt a WAL database when it was reset. SQLite on Windows now needs Vista or later, so an app built with HXCPP_WINXP_COMPAT that uses sys.db.Sqlite no longer runs on XP, and WinRT builds compile SQLite for UWP
* Fixed SQLite 64-bit INTEGER columns (timestamps, large ids, SUM aggregates) being silently truncated to 32 bits - values that fit stay Int, larger ones widen to Float; last_insert_id saturates instead of wrapping
* Fixed haxe.zip streaming buffers held as raw pointers across the GC free zone while zlib runs (moving-GC corruption window), an uninitialized flush mode for unknown mode strings, Compress.run copying its whole result an extra time to shrink it (a result under half of its worst-case buffer is still copied, to an exact fit, so it does not keep that buffer alive), and using a closed Uncompress reporting "Compress closed"
* Fixed haxe.zip.Uncompress/Compress execute() returning cumulative stream totals instead of per-call counts, which broke haxe.zip.Uncompress.run for any output larger than the buffer size (64K default) and corrupted all streaming loops after the first call
* Fixed zlib state leaks: Compress.run/Uncompress.run now release zlib's internal state on all paths including errors, and closing a Compress/Uncompress no longer leaks the stream structure
* Fixed EReg.matchSub integer overflow with huge lengths, regex runtime errors (e.g. match limit) being silently treated as no-match, and undefined behaviour passing unvalidated UTF-16 subjects to PCRE2 with the no-check flag
* Fixed a long-lived EReg keeping its last UTF-16 subject (and any cleaned-up copy of it) alive after matching an ASCII subject
* haxe.zip.Compress and Uncompress streams count their native zlib state (about 256 KB per compressor) towards collection pressure, so abandoned streams are collected and their memory freed sooner; added hx::GCReleaseManagedMemory, which takes such memory back off without a safe point
* Updated zlib to 1.3.2 (inflate state zeroed on allocation, NULL input checks, macOS build fix)
* SQLite and MySQL rows are built with the fixed-field layout generated code uses for anonymous objects, laid out once per result, instead of a field hash table per row: reading 100k 8-column SQLite rows takes 21% less time and the rows hold 30% less memory. Rows stay mutable, and a MySQL name used twice still keeps its later column (libhxcpp #200)

### cppia

* Fixed jitted cppia loops and calls running about 9% slower since the JIT began checking for executable memory: the check allocated and freed through sljit's code allocator, which moved where every later function was placed. It now maps and releases a chunk of its own (libhxcpp #368)
* Fixed loading a second cppia module hiding the resources of one still loaded: there was room for one module's resources, so Resource.getString, getBytes and listNames lost the first module's, and releasing the second lost them for good. Each loaded module's resources are now found, the host's first, then the module loaded last (libhxcpp #292)
* Fixed the cppia jit's write barrier, under HXCPP_GC_GENERATIONAL, taking new objects for old ones on the main thread until the first collection, because the thread's mark ID was never set until then. It flagged nursery objects as remembered, which hid the nursery objects allocated after them from the stack scan, so a collection could free what only the stack held: a script method that called Gc.compact() through Reflect.callMethod lost the closure it was running in and crashed (HaxeFoundation/hxcpp#1196). Every thread's mark ID is now set when its context is created
* The cppia JIT says when it does not run, instead of quietly running scripts in the interpreter: loading prints that once, and __scriptable_cppia_jit_active() tells a host whether modules it loads now are compiled. On Apple Silicon it could never run, since its memory was mapped read-write-execute, which macOS on arm64 refuses; it now maps with MAP_JIT and makes the memory writable only while code is generated or freed (a hardened-runtime app also needs the com.apple.security.cs.allow-jit entitlement). (libhxcpp #266)
* The cppia JIT runs on arm64, which includes Apple Silicon for the first time. sljit's arm64 code generator gave a load or store the wrong base register whenever its offset was too large for the instruction and it reused the last address it had built; cppia's frames, packed at 4-byte offsets that 8-byte accesses cannot encode, took that path all the time, so jitted code crashed at once. Haxe's unit tests and the cppia suite pass under the JIT on macOS arm64 (libhxcpp #271)
* A cppia module that uses classes or members the host does not have now fails to load with one message naming all of them, with where the script first uses each when it was compiled with -debug, such as "Could not link new Foo, static function Foo.make, Player.jump (Level.hx:42)". It threw "Bad link" for the first one and printed the details on stdout. A typed call or field read on a host object that its class does not have is in the list too: it linked as a dynamic lookup that failed or gave null only when it ran. docs/CppiaLinking.md describes what is checked (libhxcpp #262)
* Added a script stack overflow guard to cppia: deep recursion now throws a catchable "Stack Overflow" instead of silently corrupting the heap past the fixed script stack (checked in the interpreter entries and in jitted function prologues)
* Fixed cppia array access through host-class getters returning garbage (the linked getter was validated but never invoked - the argument frame was read back as the result)
* Fixed cppia float constants parsing locale-dependently (comma-decimal hosts)
* Fixed truncated/corrupt .cppia files driving the loader past the end of the buffer (the byte reader now reports EOF like the other stream primitives)
* Fixed the cppia JIT writing before the array buffer for stores with a negative index (heap corruption; the write is now dropped, matching compiled code)
* Fixed jitted calls that omit two or more optional arguments corrupting the callee frame (each omitted argument advanced the frame twice)
* Fixed swapped register-class tags in jitted int/float conversions, which miscounted scratch registers
* Fixed the jitted stack-overflow guard raising a C++ exception, which cannot unwind through jitted frames (crashed instead of throwing catchably) - it now follows the runtime's stored-exception convention
* Fixed the cppia JIT compiling an abstract function's placeholder body, which Haxe writes as a bare return, as if it were a function: it read past the end of the expression, which crashed loading Haxe's own unit suite on ARM64
* Fixed the cppia JIT calling into the runtime with the stack off the 16-byte alignment the ABI requires, on 32-bit x86 outside Windows: frames were aligned on macOS only, and a call with three arguments pushed the third. Native code relying on the alignment could crash; Haxe's own unit suite did, in sys.ssl.Digest.sign
* Fixed cppia storing a Bool member field as an Int, so it read back into Dynamic as an Int (hxcpp #1367)
* Fixed cppia boxing the Bool results of member, interface, closure and property calls as Int: Std.isOfType(x, Bool) was false for them and they printed and serialized as 1
* Fixed cpp.cppia.Module and cpp.cppia.Host.enableJit failing to compile outside the cppia host class: scriptable builds include hx/Scriptable.h from hxcpp.h (hxcpp #816)
* Fixed cppia scripts using Array<cpp.Float64> failing to load with Unknown array type:double (hxcpp #633)
* Fixed a cppia script failing to load with Unknown global when it reads a static property of an extern host class: a call by C++ name to a host class static is linked through the class (hxcpp #1183)
* Fixed a cppia script that constructs a class the host does not have crashing the process: it fails to load with Could not link new (hxcpp #1410)
* Fixed cppia with HXCPP_GC_GENERATIONAL freeing young objects that an old script still used: a field set by name had no write barrier, and literals, JIT-embedded boxes and statics held by a loaded module were not traced by a generational collection (hxcpp #1408, #1406)
* Fixed the cppia JIT allocating unaligned objects in the nursery, which a conservative scan could misread (hxcpp #1411)
* Fixed the cppia JIT failing to load a module that converts an Int subtraction to a String, with Bad move target (hxcpp #1369)
* Fixed the cppia JIT storing a Bool constant in an Array<Any> as a number (hxcpp #1371)
* Fixed a scriptable host class failing to compile when a parent Haxe class has a toString with an optional argument (hxcpp #1403)
* Fixed the cppia JIT corrupting memory or crashing on Array<cpp.Float32>, and failing to load a Float32 array literal with Type mismatch
* Fixed the cppia JIT with the moving collector using stale addresses for boxed string literals, PosInfos and script enum constants, which it had written into its code
* Fixed cppia array access on a null array crashing with HXCPP_CHECK_POINTER instead of throwing Null Object Reference, interpreted and in the JIT (hxcpp #1013)
* Fixed cppia indexing of a host ArrayAccess class: compound assignment and increments failed to load, and under the JIT any index read or write crashed
* Fixed running a .cppia file on a BSD host stopping with Cppia is not supported on this host: it uses the host in bin/BSD64 or bin/BSDArm64 (hxcpp #1089)
* Fixed a jitted cppia exception thrown back to native code returning null, and every later jitted call returning null with it
* Fixed CallStack.exceptionStack() for cppia: script throws are recorded, and a catch under the JIT stops adding frames to the stack
* Fixed two cppia JIT miscompiles: field++ in a method that used this nowhere else wrote through an unloaded register, and Float /= divided by a stale value
* Fixed calling a cppia function with too many arguments killing the process; it throws a catchable error
* Fixed malformed .cppia files crashing the host; bad counts, lengths, type ids and string ids throw a load error
* Fixed cppia functions with an untyped return reading an uninitialised return type
* Fixed the cppia interpreter giving charCodeAt's character instead of its code in a string or Float context: "c" + s.charCodeAt(1) was "ce" and var f:Float = s.charCodeAt(1) was 0
* Fixed cppia giving some Bool results as Int: the interpreter's typed-array contains and remove, and the JIT's Array<Bool>.pop(), so trace([1].contains(1)) printed 1
* Fixed cppia's Std.isOfType, cast and catch ignoring interfaces a class has through another interface (interface IBar extends IFoo; class A implements IBar was not an IFoo)
* Fixed cppia's safe casts to Int, Float, Bool and String never throwing: cast("abc", Int) gave 0, cast(1.5, Int) gave 1 and cast(7, String) gave "7". They throw as compiled code does, and null gives 0, 0 and false, or null for String, as on the static targets
* Fixed the cppia JIT's String += dropping a null right-hand side, so s += null left s unchanged and a null s += "x" gave "x"; it appends "null" as compiled code and the interpreter do
* Fixed cppia Int arithmetic not wrapping when the result is used as a Float or String: the JIT's "s" + (a + 1) with a = 2147483647 gave s2147483648. Both engines now wrap as compiled code does
* cppia modules can be released (`untyped module.release()`, or `hx::CppiaLoadedModule_obj::release()` from native code): the module's classes leave the class registry, its statics are cleared so the data they held can be collected, and its resources are unregistered; objects from it keep working. See docs/CppiaModuleRelease.md. Also fixed a class replaced by a later module losing its metadata and field lists to the collector, and a later module's resources reallocating the list the previous module had registered
* A released cppia module's code is freed once nothing reaches it any more: its expressions, class tables, vtables and JIT code used to stay allocated for good, about 2 MB per reload of a 58 KB script. Its instances, closures, bound methods, enum values and Class values, and code of it still running on any thread, keep it until they are gone; class objects of script classes are now collected like other objects, and exception stacks keep copies of the positions they show. Strings from a script's resources are copies, so they outlive it. Profiler and telemetry builds keep released modules, as they remember function names by address. Also fixed module.run() leaving the script's main frame on the script stack, which grew by that frame on every call (follow-up to libhxcpp #238)
* Fixed cppia reloads that load the replacement before releasing the old module crashing in a collection or keeping old modules loaded: the class registry kept a freed module's class name as the key for that name, and a lookup that then missed the key left the released class listed for the collector. Script class names are now permanent strings, release always takes the class out of the collector's list, and the registry marks the script classes it lists (libhxcpp #243, #244)
* Fixed the debugger showing wrong values for a cppia function's this, arguments and locals: it read them from the wrong frame base, and in jitted code the frame's variable lists and unassigned locals held stale stack data, which could crash it (based on HaxeFoundation/hxcpp#1426 by @robknopf)
* Fixed script functions' stack frames and script object fields sitting at 4-byte offsets on 64-bit targets, which the debugger and the collector then read misaligned: stack frames now live in aligned native storage, and fields are aligned to their type
* Fixed cppia reading and writing Strings, objects and Floats in place in script frame slots, which sit at 4-byte offsets on 64-bit: that is undefined behaviour in C++, which UBSan reported, and can fault on a CPU that requires alignment. The frame layout stays as it is, since the code Haxe generates for scriptable host classes relies on it; every access to a slot, in the interpreter, the accessors that host code uses and the jit's native helpers, now copies the value in and out, which compiles to the same single load or store on x86 and ARM64. The sanitizer job no longer suppresses alignment reports (libhxcpp #157)
* Fixed the cppia jit boxing Array.contains and Array.remove results, and Array<Bool> elements read or written, as Int instead of Bool where they become Dynamic, as in an Array<Dynamic> literal
* Fixed the cppia jit storing a Bool set on a dynamic field, such as an optional field of an anonymous structure or a field of a Dynamic, as the Int 1 or 0, so it read back as a number and compared unequal to true (libhxcpp #259)
* The debugger's script-loaded callback, which Haxe 5's cpp.vm.Debugger sets through __hxcpp_dbg_setOnScriptLoadedFunction, is there at every hxcpp API level, not only 500
* Fixed breakpoints and stepping never stopping in jitted cppia code: the jit kept each line number for stack traces but never called the debugger's line hook, so a script could only be debugged with the jit off (HaxeFoundation/hxcpp#498, libhxcpp #267). A breakpoint on a script function by name stops now too: script functions had no first line for it to match. docs/CppiaDebugging.md describes what debugging a script needs
* A debugger that attaches before a cppia script loads, as the VS Code one does, can set breakpoints in the script from the script-loaded callback, which runs after each script loads and before it boots. HXCPP_DBG_ON_SCRIPT_LOADED tells C++ that may build against other hxcpp versions that the callback is there, and setting it again no longer adds the same root twice (libhxcpp #283)
* Fixed cpp.vm.Debugger.getFilesFullPath() not lining up with getFiles() once a cppia script was loaded: a script file with the name of a host file was left out of one list and not the other, so a debugger that pairs them by index, as the VS Code one does, gave every script file after it the wrong path. Each entry is now the full path of the same entry of getFiles()

### CFFI, ndlls, the debugger and telemetry

* Fixed the ordinary CFFI wrapper of a DEFINE_PRIME function losing the characters of a string that is not ASCII, in an argument or a result, though the direct Prime call kept them: an argument paired val_string's UTF-8 with a length in UTF-16 code units, and a result was read as UTF-8 when it held UTF-16 (libhxcpp #323)
* Fixed CFFI field IDs for names that are not ASCII, such as `café`: val_id made the name from its UTF-8 bytes undecoded, so val_field and alloc_field missed the field Haxe code had set, and alloc_field added a second one. JS Prime bindings read the name as Latin-1, with the same result. Both now decode it as UTF-8 (libhxcpp #288)
* The plugin loader (module registry, primitive cache, kind registry, search paths) is now thread-safe; failed lookups no longer permanently grow the registries; __hxcpp_unload_all_libraries clears the caches so later loads cannot use freed module handles or call into unmapped libraries
* "Could not load module" errors now include the OS loader detail (dlerror/Windows error code) - a missing dependent library or wrong bitness was indistinguishable from file-not-found
* CFFI fixes: buffer_to_string returned an unterminated string aliasing the live buffer (later appends mutated the result, C consumers overread); val_fun_nargs reported arbitrary objects as varargs functions instead of faNotFunction; val_to_buffer/val_array_push silently failed for dynamically typed arrays; an abstract allocated with a size but no finalizer leaked its payload on collection; loaded primitives report their real arity
* Haxelib resolution fixes: non-ASCII Windows home directories no longer break ndll lookup (wide environment reads, copied instead of aliasing CRT storage), trailing whitespace in .current/.dev files is trimmed, and pushing an empty dll path no longer inserts the filesystem root into the search list
* Debugger fixes: an inverted condition silently disabled all breakpoints after toggling execution trace (and ran the per-line handler forever with none set); thread-terminated events always reported thread -1; querying a thread that exited during a break-all crashed the debugged process (NULL map entry); reading stack variables could deadlock the whole process (GC allocation under the debugger lock); break-all no longer stalls every thread for the 2s timeout; replacing breakpoints freed the old set while unlocked readers could still dereference it; stepping state is atomic (lost step counts with multiple threads); a detach racing a stop no longer calls a null handler; execution trace logged every line twice
* Fixed a latent use-after-free in the ndll primitive cache: cache keys were made permanent only after insertion (which changes a local copy, not the stored key), so any cpp.Lib.load after a GC cycle compared against freed string data
* Fixed == on loaded ndll primitives returning true exactly when they were different functions (inverted comparison contract)
* Fixed cpp.Lib.load looking for ndlls in Windows64 on Windows ARM64 instead of WindowsArm64 (hxcpp #1400)
* Fixed HXCPP_TELEMETRY crashing when objects recorded by a Telemetry deleted on a restart or a thread exit were collected, and the HXCPP_TELEMETRY_DEBUG build failing to compile
* Fixed Tracy builds (-D HXCPP_TRACY) throwing "Not implemented" from the hxtelemetry API: starting telemetry is a no-op and dumping returns no frame
* Fixed the CFFI val_gc_ptr always throwing "Finalizer not supported here": it attaches the finalizer to the allocation
* Fixed DEFINE_PRIM_MULT exporting nothing with HXCPP_JS_PRIME (Emscripten): primitives with more than five arguments are exported and take their arguments as a JavaScript array
* Fixed the debugger's breakpoint updates having no memory barriers, and made building with MSVC older than Visual Studio 2015 stop with a clear message
* Fixed the debugger reading a stopped thread's stack while that thread was still running the stop handler: the handler is Haxe code that pushes and pops frames on that thread, so a query from the debugger thread could read its frame list while it changed, and count the handler's own frames as the top of the stack. Queries now wait until the handler returns
* Fixed the flag that tells debugged threads to check for breakpoints being read on every line without synchronisation while the debugger thread set it; it is atomic now, with loads that cost what the old ones did
* Fixed telemetry unlocking its allocation mutex before locking it when it skips an allocation made inside a CFFI call; on Windows that left the mutex held and the next thread that tracked an allocation blocked forever
* Fixed the CFFI val_ocallN taking three parameters against its four-parameter declaration, so every call passed the argument array's address as a single argument; it now passes the arguments it is given
* Fixed Marshal.readLittleEndianPointer and readBigEndianPointer (Haxe 5) failing to compile when used: they read a pointer to a pointer; they read the pointer and swap its bytes when the order differs
* Fixed a Haxe callback run by native cleanup while an exception unwinds (a C++ destructor) dropping the outer frames from CallStack.exceptionStack; the exception's stack is set aside during the callback and recording resumes when it returns
* cpp.marshal boxes of trivially destructible native values (scalars, pointers, plain structs) no longer register a GC finalizer that did no work
* hx::Throw, hx::Rethrow and the debugger's checked throw helpers are declared [[noreturn]], so native code that ends a function in a throw no longer needs a dummy return (MSVC error C4716)
* Updated the Tracy client to v0.14.1, with fixes for UTF-8 zone, plot and frame names, TRACY_ON_DEMAND, deep call stacks off Windows and Android, threads ending with undeclared small deallocations, and named frame marks (HaxeFoundation/hxcpp#1429 by @EliteMasterEric, with named frame marks by Cameron Taylor)
* Fixed 32-bit Linux builds with HXCPP_TRACY aborting at startup: Tracy 0.14 sign-extended pointers above 2 GB into its tagged message addresses, and as root it asserted on the 64-bit kernel's /proc/kcore

### Build tool and platforms

* Added FreeBSD, OpenBSD and NetBSD hosts: they build with the system clang through the Linux toolchain, into BSD, BSD64 or BSDArm64 (hxcpp #1089)
* Simplified the Apple SDK lookup in the build tool (hxcpp #1327)
* Added the arm64 macOS Cppia host to releases, in bin/MacArm64, and project/compile-cppia.hxml builds the host's own architecture unless one is given (hxcpp #1149)
* Changed the build tool to decide on colour from the terminal's environment instead of running tput, to honour NO_COLOR, and to take HXCPP_COLOR to force colour on (hxcpp #1146)
* Added compile progress to the build tool: each group says how many files it compiles, and each file how many of them have finished (hxcpp #1140, #1423)
* Added WinRT ARM64 builds: Setup's msvc-winrt-arm64-setup.bat exists, and they go to bin/WinRTArm64, where cpp.Lib.load looks. Desktop ARM64 objects move from obj/msvc*-armarm64 to obj/msvc*arm64 (hxcpp #1335)
* Added MSVC builds with clang-cl and the LLVM tools, with -D HXCPP_MSVC_LLVM, and cross-compiling them from Linux with -D HXCPP_MSVC_ROOT (hxcpp #1361)
* Added HXCPP_SANITIZE to build with gcc and clang sanitizers on Linux and macOS, with the GC's stack scanning excluded from AddressSanitizer
* Added separate Linux ARMv7 and ARM64 build architectures (hxcpp #1355)
* Fixed an arm64 macOS build that defines HXCPP_M64 but not HXCPP_ARM64, as an Xcode build can, compiling the x86-64 register capture: the capture is chosen by the compiler's target (hxcpp #1023, #1237)
* Fixed a relative path given with -options being read next to Build.xml instead of in the working directory; a missing options file now warns (hxcpp #1178)
* Fixed haxelib run hxcpp ignoring a compiled BuildTool on Apple Silicon, ARM64 Linux and Windows on ARM: it looked only in the x86-64 bin folder, so the slower neko tool ran (hxcpp #1029)
* Fixed the MSVC setup scripts failing to find Visual Studio installed under a path containing !: delayed expansion dropped the ! from the path vswhere reported (hxcpp #1034)
* Fixed a Raspberry Pi running a 64-bit system building with the 32-bit rpi hardfp profile into bin/RPi: it builds as Linux ARM64 (hxcpp #959)
* Fixed building on Linux with musl, such as Alpine: Sys.cpp included xlocale.h, which musl doesn't have (hxcpp #1165)
* Fixed MinGW GUI builds not showing traces in the console they were started from (hxcpp #1330)
* Fixed the build tool, built as C++, failing on a file group without a C or C++ standard (hxcpp #1405)
* Fixed arm64 iOS simulator builds sharing the x86_64 objdir and library suffix, and linking dylibs for i386: they use obj/iphonesim...-arm64 and the .iphonesim-arm64 suffix (hxcpp #1343)
* Fixed C++20 builds: VirtualArray's comparison with Dynamic recursed under the reversed operators, and Sys.putEnv mixed String and const char* in a conditional (hxcpp #1232)
* Fixed copyFile treating overwrite="false", or any unknown value, as always: true and false mean always and never, and an unknown value warns
* Fixed the compile cache reusing a precompiled header built for a different C++ standard
* Fixed AndroidCompat.cpp closing its extern "C" section in the wrong place (hxcpp #1404)
* Fixed Android builds failing with "no member named 'sscanf' in namespace 'std'": GcCommon.cpp now includes <cstdio>
* Fixed x86_64 Android builds producing arm64 code when they ask for HXCPP_X86_64 without HXCPP_M64, as Lime does
* Fixed toggling a define such as HXCPP_TELEMETRY, HXCPP_GC_BIG_BLOCKS or HXCPP_M64 not recompiling the runtime and hxcpp's libraries, which left objects built both ways and could fail to link
* Fixed Emscripten builds running --spill-pointers without --profiling-funcs when the detected emscripten version was below 6 or misread, which failed to find the stack pointer or lost GC roots; the two always go together
* Removed the Visual Studio 2013 and older toolchain setup, which could no longer build libhxcpp, and HXCPP_MSVC_VER values that name them now stop the build with an error (HaxeFoundation/hxcpp#1428 by @tobil4sk)
* Added a .clang-format for libhxcpp's C++ sources, used for changed lines rather than whole files; third-party code is excluded (HaxeFoundation/hxcpp#1430 by @tobil4sk)
* The build tool names the copy that runs it: -v prints its version, git commit and path, and it warns when Haxe generated the code for another hxcpp version than the one building it, as happens with several copies installed (libhxcpp #79)
* The build tool stops with a message when the code comes from a Haxe older than 4.2, which libhxcpp does not support, and warns when its hxcpp API level is newer than the tool knows
* Haxe 5.0.0-preview.1 builds and runs: it passes hxcpp API level 500 but generates code for the level 430 runtime, as hxcpp was when it was released, and the build tool now builds it against that runtime. It tells the release from the nightlies after it, which pass the same level, by the Haxe build named in the generated code. CI runs the regression suite with it


4.3.xx
------------------------------------------------------------

* Added support for killing processes on OS' other than Windows, Apple TV, and Apple Watch
* Added register capturing on Linux
* Added HXCPP_CPP17 define
* Added ASM and NASM support to build xml
* Added support for name and value entries to build xml
* Added tracy profiler
* Added support for Android NDKs higher than 21
* Added x86_64 support to older Android NDKs
* Added optional detaching of main thread

* Updated mbedtls to 2.28.2
* Updated sqlite to 3.40.1
* Updated zlib to 1.2.13

* Fixed SSL socket non blocking handshake throwing an exception on 64bit Windows
* Fixed Windows 64bit architecture detection
* Fixed critial error handler returning the wrong callstack
* Fixed ARM64 library names on Mac
* Fixed generational GC when used with HXCPP_ALIGN_ALLOC
* Fixed pthread structured being unaligned
* Fixed cppia crash on functions with empty bodies
* Fixed regression parsing integers which wrap around
* Fixed compilation with HXCPP_GC_DEBUG_LEVEL define
* Fixed compilation with MinGW
* Fixed enum parameters potentially returning null
* Fixed HXCPP_CLANG not being set when using clang
* Fixed pcre2 and mbedtls not being compiled with the c99 standard
* Fixed behaviour of indexOf and lastIndexOf on empty strings not aligning with other targets
* Fixed behaviour of directory reading function not aligning with other targets
* Fixed haxelib not being invoked with the current working directory

* Removed Haxe 3 support

4.3
------------------------------------------------------------

* Bug fixes
* Upgrade to 4.3 API
* Use PCRE v2

4.2
------------------------------------------------------------

* Update MIN_IOS_VERSION
* Bug fixes
* Upgrade to 4.2 API
* Fixed mysql_select_db failing for newer mariadb versions due to extra 0x00 byte after database
* Fixed mysql_close not sending COM_QUIT before closing socket

4.1.15
------------------------------------------------------------
* Added Arm64 suport on windows
* Fixed crash with zero-sized alloc and generational GC
* Fixed crash with generational GC when old objects come back to life
* Fixed compile error with @:fixed Anons and arrays (socket select)
* Fixed lastIndexOf
* Optimized some equality functions

4.1.1
------------------------------------------------------------
* Added functions for haxe 4.1 Api.
* Added HXCPP_DEBUG_LINK_AND_STRIP to preserve symbolic information when creating android release binaries.
* Added optional HXCPP_SIGNAL_THROW to convert memory errors to haxe exceptions without needing additional code
* Added string_hash_map_substr and __hxcpp_parse_substr_float/int to allow some substring processing without extra allocation

4.0.64
------------------------------------------------------------

* Upgrade buildserver to 4.01
* Better generational collection in high fragmentation case
* typeinfo include fix for MSVC
* Fix MySQL connections
* Fix bugs with HXCPP_GC_GENERATIONAL
* Add map.clear
* Better c++11 iOS support

4.0.19
------------------------------------------------------------

* Add Array.keyValueIterator
* General Utf16 string improvements
* Limit the amount of recursion in toString function
* Add float32 support to cppia
* Fix Gc race condition
* Throw exceptions according to the spec when casting
* Introduce hxcpp_smart_strings for unicode text

4.0.4
------------------------------------------------------------
* Compile Cppia against haxe 4.0 preview 4

4.0.2
------------------------------------------------------------
* Default Cppia to 64 bits on windows

4.0.1
------------------------------------------------------------
* More logic for determining the android NDK version
* Updated various opensource libraries (thanks robocoder)
* Updated version of zlib
* Updated version of sljit
* Updated version of pcre
* Updated version of sqlit3
* Updated version of mbedtls
* Some work on supporting utf16 strings (hx_smart_strings)
* Added process_kill
* Change root when calculating haxelib in build.xml files
* Fix cppia super calls across cpp boundary
* Add Array.resize
* Be consistent with mod in cppia
* Fix Sys.stderr
* Add 'embedName' file attribute to allow text to cpp conversion
* Updates for Msvc
* Updates for Xcode

3.4.188
------------------------------------------------------------
* Fix some threading crashes

3.4.185
------------------------------------------------------------
* Do not ship static libraries
* Use more lock-free structures in GC processing
* Added some documentation
* Added HXCPP_GC_SUMMARY option
* Added HXCPP_GC_GENERATIONAL option
* Added HXCPP_GC_DYNAMIC_SIZE option
* Some MSVC 2017 support
* Compile Cppia with JIT as an option by default

3.4.64
------------------------------------------------------------
* Fixed cppia native interface implementation
* Fixed debugger breakpoints
* More compatibility for inet_pton and inet_ntop
* Correct the order of thread housekeeping data

3.4.49
------------------------------------------------------------
* Fixed 2d-Arrays and unserialize

3.4.43
------------------------------------------------------------

* Added more options for code-size optimizations on android (thanks madrazo)
* Added version of stpcpy on android to allow building with platform > 21, and running on older devices
* Added some initial support for ipv6
* Experimental support for Cppia JIT
* Fixed issue with stale objects that use new pch files in cache
* Rethrowing exception now preserves stack correctly


3.4.2
------------------------------------------------------------

* Align float reads from memory for Arm architecture
* Removed some virtual functions not needed by newer versions of haxe
* Reworked the logic for compacting fragmented heaps with HXCPP_GC_MOVING
* Expose StackContext to allow inlining of allocation routine, and combine with Cppia context
* Fix some compare-with-dynamic issues
* Added WatchOs support
* Fixed for android NDK 13
* Fix Array closure equality
* Refactor the Cppia code
* Fix return codes for atomic decrease
* Fix some GC zone issues in the standard library
* Set minimum MacOS deployment target to 10.6
* Do not use typedefs for 'Int' and 'Bool' for newer api levels
* Added dll_link to create output dll
* Improved ObjC support
* Make Cppia order of operations of '+=' et al consistent with other targets
* Added NO_RECURSE flag to PCRE
* Fix bsd_signal undefines on android
* Add create/free abstract

3.3.49
------------------------------------------------------------
* Fix Dynamic != for haxe 3.2.1
* Fix Command line parsing on windows for triple quotes

3.3.45
------------------------------------------------------------
* Much better compile cache support
* Added tags to compiler flags to allow better targeting
* Added UCP support to regexp
* Added Array::fromData
* Added AtomicInt operations
* Added _hx_imod
* More improvements for tvos
* Fix blocking deque issue
* Improved native testing
* Added 'hxcpp run hxcpp cache ...' commands for managing cache
* Added cpp.Variant class for query of field values to avoid boxing
* Added more efficient version of finalizer
* Add non allocating version of __hxcpp_print
* More WinRT fixes
* Output 'HxcppConfig.h' with defines included for easier external integration
* Output list of output files if requested
* Add support functions for StdLib - alloc/free/sizeof
* Fix crash when marking stack names from GCRoots
* Add bitcode support for iOS
* Rename RegisterClass to avoid conflicts with windows
* Added 'VirtualArray' for arrays of unknown types
* Split Macros.tpl
* Added optional ShowParam to process_run
* Added inline functions for Int64 externs
* Add error check for allocating from a finalizer
* Fix null strings on Cffi Prime
* Use slow path if required for Win64 Tls
* Expand logic for detecting android toolchain from NDK name
* Remove the need for hxcpp binaries by compiling source directly into target
* Adjust the default verbosity level, and add HXCPP_VERBOSE/HXCPP_QUIET/HXCPP_SILENT
* Added some control options for copyFile directive
* Fix cppia decrement
* Add Array.removeRange, which does not require a return value
* Do not call setbuf(0) on stdin, since it messes with readLine
* Cppia now throws an error if loading fails
* Allocate EnumParam data inline to cut down on allocations
* Allow anonymous object data to be allocated inline to avoid allocations
* Add SSL library code
* Add NativeGen framework for interfaces
* Add macros to allow neater generated code
* Allow larger memory space with -D HXCPP_GC_BIG_BLOCKS
* Improve Array.join speed

3.2.205
------------------------------------------------------------
* Initial support for HXCPP_OPTIMIZE_FOR_SIZE
* Support HXCPP_DEBUG_LINK on more targets
* Support for cross compiling to windows from linux
* Added array removeAt
* Some telemety fixes (thanks Jeff)
* Check contents when comparing Dynamics with same pointer (Math.Nan!=Math.Nan)
* Numerous WinRT fixes (thanks madrazo)
* Fixed bug causing GC to crash marking constant strings (eg, resources)
* Updated default SDK for Tizen (thanks Joshua)
* Fixed command line args on linux (thanks Andy)

3.2.193
------------------------------------------------------------
* Some improvements for tvos
* Start on some GC defragging code
* Fix android thread access to GC structures
* Add socket socket_recv_from and socket_send_to
* Fixed memory leak in GC collection code
* Allow cross-compile to windows via MINGW
* Fix overflow error that meant GC would work with a too-small buffer in some cases

3.2.180
------------------------------------------------------------
* Initial support for tvos
* Change name of ObjectType to hxObjectType to avoid clashes with iOS
* Try to keep windows.h out of haxe-generated code
* Fix null access bug in array-of-array
* Create separate library for msvc 19

------------------------------------------------------------
* Try to get the pdb server working better for MSVS 2015
* So not export symbols on windows unless HXCPP_DLL_EXPORT is set (-D dll_export) - makes exe smaller
* Avoid dynamic-cast if possible when converting 2D arrays
* Some RPi fixes
* Some CFFI Prime fixes (thanks Joshua)
* Fix build tool for next version of neko
* Improve msvc cl.exe version checking for non-English environments
* Add more control over how much Gc memory is used
* Add faster(inline) thread local storage for Gc on windows.
* Add some Gc load balancing when marking large arrays with multiple threads
* Change the Gc memory layout to be a bit larger, but simpler.  This allows most of the allocation to be simplified and inlined.
* Explicitly scan registers for Gc references because the stack scanning was missing them sometimes
* Some additions to Undefine.h for windows
* When static linking using MSVC 2015, compile the libraries directly into the exe to avoid compatibility issues
* Move standard libraries into their own build.xml files
* Make it easier to change the generated output filename
* Allow targets from one build.xml file to be merged into another
* Some more work on HXCPP_COMPILE_CACHE
* Allow automatic grouping of obj files into librarys to avoid linking all the symbols in all obj files
* Add implicit conversion to referenced type from cpp.Reference
* Allow build.xml files to be imported relative to importing file
* Allow '-' in command-line defines
* Fix warnings from Hash class
* Fix setsockopt for Mac
* Support to MSVC2015
* Fix for Blackberry 10.3
* Fix debug break by linenumber
* Better objc integration (thanks Caue)
* Increase number of variables captured in closures to 20
* Initial support for telemetry (thanks Jeff)
* Align allocations for better emscripten support

------------------------------------------------------------
* Fix gc_lock error in remove_dir
* Some cppia bug fixes - enum and resources overrides
* More android atof fixes
* Improved haxelib seek logic

Haxe 3.2.0
------------------------------------------------------------

* Improve testing
* Allow dll_load path to be set programatically and simplified the dll search sequence.
* Improved cffi_prime, and added String class
* Fixed static linking of mysql5
* Moved static link code in general to cpp.link package, not hxcpp package
* URL decode now does not need to performe reallocs
* Ensure HXCPP_API_LEVEL is always defined
* Added __hxcpp_unload_all_libraries to cleanly unload dlls
* Added some utc date functions
* Better support for non-console apps in windows XP 64
* Increased use of HXCPP_DEBUG_LINK for gcc based targets
* Class 'hasField' is now more consistent with other functions/targets
* 'haxelib run hxcpp test.cppia' will run Cppia on the specified file
* Add fast-select option for sockets
* Allow code to run without HXCPP_VISIT_ALLOCS defined
* Fix debugger thread deadlocks
* Allow up to 27 dynamic arguments
* Fixes for Emscripten - byte align access and disable threads
* Allow emscripten to generate 'executables' (.js/.html) and add options for specifying memory
* Allow spaces in exe names again
* Make cpp::Struct compare via memcmp, and mark correctly
* Fix catch block in cppia
* Treat '-debug' as an alias for "-Ddebug"
* Expose ArrayBase for use with some generic or external code
* Clarify the role of 'buffer' in cffi

------------------------------------------------------------
* Only put a minimal run.n in source-control, and use this to boot hxcpp.n
* Added cpp.Struct and cpp.Reference classes, which are handy for extern classes
* Moved Class to hx namespace
* Simplified 'main' logic
* Allow new android compilers to work for old devices (thanks google)
* Correctly read hxcpp_api_level from Build.xml
* Verbose logging prints which file is being compiled
* Handle undefining the INT_ constants differently to allow std::string to still compile
* Remove entries form Options.txt that do not influence the cpp build
* Add optional destination= command-line option to allow copying the result to named file
* Static libraries will be prefixed with 'lib' now
* val_is_buffer always returns false on neko
* Add val_iter_field_vals, which is like val_iter_fields but consistent with neko
* Remove NekoApi binaries
* Add Cppia binaries
* Add Windows64 binaries
* Make compares between Dynamic and numeric types false, unless the Dynamic is actaully numeric

------------------------------------------------------------
* Even more optimizations for hashes
* Some more optimizations for small hashes
* Fix for google changing inlining in platform21 headers (atof, rand, srand)
* Re-tuned Hash for small objects too (improves Anon object perforamce)
* Reverted change that automatically threw 'BadCast'.  Now required HXCPP_STRICT_CASTS

------------------------------------------------------------
* Cached dynamic versions of small ints and 1-char-strings for speed
* Added support for weak hashes - needs latest haxe version
* Use internal hash structure for maps - now faster.  New version of haxe makes it faster still.
* Changed the way development versions are bootstrapped to avoid committing binaries
* Improved mingw support
* Dont append -debug to dll name
* Reorder xml includes to allow early parts to correctly influence older parts
* Fix busy wait in semaphore lock
* Fixed GC issue when constructing exrernal primitive objects
* Added armv7s and arm64 targets for ios
* Some fixes for neko cffi - wstring and warning for neko_init
* Fix file read (and copy) from thread

------------------------------------------------------------
* Compile fix for blackberry
* Pass on haxe_api_level
* Add -nocolor flag

------------------------------------------------------------
* Add support for prelinker
* Cygwin toolchain fix
* Add HXCPP_NO_COLOUR  and HXCPP_NO_M32
* Fix windows trace output
* Add initial support for GCWO compile
* Fix bug with losing GC references in Array.sort
* Fix bug with zombie marking
* Add support for optimised sort routines
* Add support for haxe.ds.Vector optimisation
* Add support for cpp.Pointer, cpp.NativeArray, cpp.NativeString

------------------------------------------------------------
* Add BlackBerry and Tizen binaries
* Fix issues when using names like ANDROID or IPHONE in an enum
* Added more info in verbose mode (setenv HXCPP_VERBOSE)
* Refactor build files to allow greater customisation
* Fix bug with 'lock' where some threads may not get released
* Add optimised arrays access
* Add optimised memory operations for arrays and haxe.io.Bytes
* Avoid blocking in gethostbyname
* Upgrade run tool output and layout
* Restore sys_time for windows

3.1.1
------------------------------------------------------------
* Fixed MSVC support for 64-bit targets (vc11, vc12)
* Initial work on cpp.Pointer (not fully functional)
* Fixed callstack when throwing from native function

3.1.0
------------------------------------------------------------

* VC 2013 support - used as default now
* Add winxp compatibility flags
* Allow cross-compiling from mac to linux
* Added NSString helper conversion
* Better auto-detection for android toolchain
* Allow foreign threads to easily attach and detach from GC system
* Weak references to closures keep object alive
* Added HXCPP_API_LEVEL define to allow for future compatibility
* Fixed clearing finalizers twice
* Int multiply and minus are performed with integers now
* Fix comparing +- infinities
* Use multiple threads in the mark phase of GC
* IOS now defaults cpp11 binary linkage
* Added HXCPP_VERBOSE environment var to enable extra output
* Fixed spin loop in pthread_cond_wait
* Added ability to link several .a files into a single .a file
* Removed dependence on STL runtime for supplied modules
* Renamed some directories to be more standard
* Moved some extra build files into obj directory
* Use sys.io.Process instead of Sys.command to avoid threading slowdown writing to console
* Add hxcpp.Builder to help with building multiple binaries
* Add android x86 support
* Drop pre-compiled support for everything excepth windows,mac,linux,ios and android
* Allow libraries and files to accumulated in the build.xml
* Supply pre-build lib files for static linking on supported platforms
* Support for static linking of all modules
* Support for hxcpp-debugger project
* Binaries have been removed from repo, and are built using a server
* Use build.n script to build all appropriate binaries
* Some initial support for mysql and sqlite databases
* Add free_abstract for safe releasing of data references
* Change process lauching to get better thread usage on mac
* Fix GC error in string resources
* Give obj files in libraries unique names

3.0.2
------------------------------------------------------------
* Fix Dynamic + Int logic
* Reverted linux compiler to older version
* Cast Array at call site if required
* Tweak Array.map return value

3.0.1
------------------------------------------------------------
* Added nekoapi for linux64
* Upgrade nekoapi to v2
* Added haxe vector support
* Added socket_set_fast_send
* Fixed android build
* Expanded native memory access methods
* Fix exception dump
* Added initial Emscriptm support
* Allow specification of ANDROID_HOST
* Inital work on auto-setup of win64
* Support call-site casting of Arrays


3.0.0
------------------------------------------------------------
* Support haxe3 syntax
* Added socket poll function
* Added some initial support for dll_import/dll_export
* Allow full path name when loading dynamic libraries
* Allow dynamic toString function
* Added initial support for Raspberry Pi
* Array sort now uses std::stable_sort
* Fixed Dynamic+null string output
* Fix splice size calculation
* Add object ids for use in maps
* Add map/filter functions to arrays
* GC will now collect more often when big arrays are used
* You can specify a number of args > 5 for cffi functions if you want
* Fix internal hash size variable
* Class static field list does not report super members now
* Fix casting of null to any object
* Do not read input twice in sys_getch
* Link in PCH generated obj data on msvs 2012
* Date is now consistent with UTC
* Hash 'remove' now returns correct value
* CPP native WeakRef now works, and has a 'set' function
* Fixed compile error when assigning to a base class
* Fixed compile error when using != and Dynamic
* Math/floor/ceil/trunc/min/max now pass unit tests
* More control over android sdk installation
* Regexp_match fix
* Fix val_callN CFFI

2.10.3
------------------------------------------------------------
* Added initial build support for WinRT
* Android toolchain improvements
* Minor compile fixes
* Other minor improvements

2.10.2
------------------------------------------------------------
* Fixes for BlackBerry 10 compatibility
* Fixes for iOS 6 compatibility
* CFFI improvements
* Minor Linux improvements
* Minor OS X improvements

2.10.1
------------------------------------------------------------
* Fix trace() output
* Clang options for OS X compiler
* Small fixes

2.10.0
------------------------------------------------------------
* GC upgrades - moving/defragging/releasing
* Built-in profiler
* Build-in debugger
* Fix mac ndll finding bug
* Add Int32 member functions
* Clang options for ios compiler
* Add a few pre-boxed constants
* Some general bug fixes

2.09.3
------------------------------------------------------------
* Fix Xml enum usage

2.09.2
------------------------------------------------------------
* Resolve library paths when launching Mac apps from Finder
* Compile fix for the BlackBerry toolchain
* Fix interface comparison
* Fix api_val_array_value for NekoApi
* Add workaround for optional Strings in interfaces 
* Tweak the timing og the GC run
* Remove setProperty conditional compiles
* String charCodeAt only returns positive values
* Fix modulo for negative numbers
* Remove extra space from array output
* Treat '.' and '_' as literals in urlEncode
* Dynamically generated, 0 param, enum instances match the static version


2.09
------------------------------------------------------------
* Improved precision in random implementations
* Added some experimental support for float32
* Added some experimental support for generic getProcAddress
* String::fromCharCode generates single-byte strings
* Fix method compares
* Plug memory leak in finalizers
* Fix debug link flags
* Separate get/SetField from get/setProperty
* Added Null<T> for optional parameters

2.08.3
------------------------------------------------------------
* Actually add blackberry toolchain

2.08.2
------------------------------------------------------------
* Add blackberry support
* Add armv7 options
* Support new xcode layout
* Fix const qualifiers on interface functions
* Fix webOS obj directory

2.08.1
------------------------------------------------------------
* Fix Math.random returning 1.0 sometimes
* Std.is( 2.0, Int ) is now true
* Make static library building more separated - refactor defines to control this 
* Do not use @files for linking on mac
* toString on Anon objects will now get called
* Fix fast memory access with --no-inline
* Android tool host now set to linux-x86
* Allow use of __compare as operator== overload
* Add toNativeInt
* Add weak references
* Implement some neko/cffi compatibility operations
* Fix mac deployment using environment variable
* Fix reentrant mutexes
* Do not explicitly specify version of g++
* Speedup some code by avoiding dynamic_cast if possible
* Some fixes to allow Android multi-threading in normal operation

2.08
------------------------------------------------------------
* Do not create a new class definition for each member function
* Allow 5 fast and up to 20 slow dynamic function arguments
* Support utf8 class
* Added "Fast Memory" API similar to flash
* Added support for webOS
* Fix uncompress buffers
* Added file to undefined pesky processor macros
* Setup default config in user area
* Auto-detect msvc and iphone version
* Force compilation for mac 10.5
* Some support for cygwin compilers
* Remove Boehm GC as an option
* Integrate properly now with Android ndk-r6
* Make Int32 pass haxe unit tests (shift/modulo)
* Fix bug in "join"
* Fix bug with marking the "this" pointer in closures
* Fix bug with returning NAN from parseFloat
* Fix linux link flags
* Fix bug where string of length 0 would be null
* Made String cca return value consistent
* Added control over @file syntax
* Removed need for nekoapi.ndll
* Allow for neko.so to end in ".0"

2.07
------------------------------------------------------------
* Added initial support for Mac64, Linux64, MinGW and GPH and refactored build tool.
* Return the count of traced objects
* Fix interface operator ==
* Initial work on msvc10 batch file
* Add bounds check on String.cca
* Build static libraries, if requrested
* Added exe stripping
* Added val_field_name, val_iter_fields
* Fixed nekoapi string length
* Fixed Sys.args

2.06.1
------------------------------------------------------------
* Close files if required in GC
* Added fix for File.write
* Fixed String UTF8 Encode
* Nekoapi is now a "ndll", not a "dso".
* Fix array compile issue on linux
* Fix stack setting on firced collect

2.06.0
------------------------------------------------------------
* Updates to match haxe 2.06 compiler features
* Numerous bug fixes
* Add additional context to GC collection process
* Swapped from wchar_t* to utf8 char*
* Added templated iterators
* Use strftime for Dates
* Fix socket select and "_s" members
* Seed Math.random
* Fixed dynamic integer compare
* Added __hxcpp_obj_id
* Added some Android support

2.05.1
------------------------------------------------------------
* Updated windows nekoapi.dll binary
* Added -m32 compile flags to force 32 bit

2.05.0
------------------------------------------------------------

* Default to IMMIX based internal garbage collection.
* Reorginised files - split big ones, and moved common ones out of "runtime".
* Put internal classes in "hx" namespace, or HX_ prefix for macros.
* Remove multiple-inheritance, and use delegation instead.
* Write "Options.txt" from compiler so dependency can be determined.
* Require -D HXCPP_MULTI_THREADED for multi-threaded classes - to avoid overhead if not required.
* Build thread code into executable for better control.
* Fix return values of parseINt/parseFloat.
* Added comprehensive list of reserved member names.
* Put if/else statements in blocks.
* Added assert, NULL, LITTLE_ENDIAN, BIG_ENDIAN as keywords.
* Added control over how fast-cffi routines are created by requiring cpp.rtti.FastIntergerLookup to be "implemented".
* Construct anonymous object fields in deterministic (as declared) order.
* Fix code generation for some complex inline cases.
* Added cpp.zip.Compress
* Change "Reflect" class to be more standard
* Use array of dynamics for StringBuf.
* Fix setting of attributes in XML nodes.

Build-tool:
* Allow multiple build threads (via setenv HXCPP_COMPILE_THREADS N) for faster building on multi-code boxes.
* Added FileGroup dependencies
* Added pre-compiled headers (windows only, at the moment since gcc seems buggy)


1.0.7
-----------------
Changelog starts.
