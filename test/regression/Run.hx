import sys.io.Process;
import sys.io.File;
import sys.FileSystem;

using StringTools;

final isWindows = Sys.systemName() == "Windows";

// How long one run of a test may take before it is stopped and counted as a
// failure, so one that hangs does not run on until the CI job's own limit and
// hide every test after it. The slowest took about 4 minutes under TSan and 2
// on the Windows runners. REGRESSION_TIMEOUT sets another limit, in seconds.
final defaultTimeoutSeconds = 600;
// Under node a stack overflow can hang a program instead of crashing it, and
// no test takes a minute there
final emscriptenTimeoutSeconds = 120;
// How long one build of a test may take. Builds and runs together took at
// most 5 minutes from one cppia host's link to the next on the Windows runners
final buildTimeoutSeconds = 900;
// How long the runner sleeps between looks for a build's or a run's exit code.
// Never less: eval's Sys.sleep takes the CPU time the process used while it
// yielded off the delay, and on Windows a delay below zero sleeps for about 49
// days. CPU time moves there in steps of about 16 ms, so a shorter sleep could
// stop the runner for good, with nothing printed: from #526, which polled from
// 2 ms, the Windows jobs went silent after a build at random, until CI's own
// limit. 50 ms is more than three steps.
final pollSeconds = 0.05;

// What a timed-out test on Windows leaves for a look later, a folder for each
// run, which CI keeps as an artifact: a minidump with the test's binaries.
// Outside test/regression, whose every folder is a test.
final hangsDir = "../regression-hangs";

typedef RunResult = {
	stdout:String,
	stderr:String,
	code:Null<Int>,
	timedOut:Bool,
	// What onTimeout found out about the process before it was stopped
	hangReport:String,
}

function readIfThere(path:String):String {
	return try {
		FileSystem.exists(path) ? File.getBytes(path).toString().replace("\r\n", "\n") : "";
	} catch (_) "";
}

// Runs command with its output in files in dir, and stops it with every
// process it started if it has not ended after the given seconds. Whatever it
// wrote until then is kept.
//
// A script in dir runs it and writes its exit code to a file, which the
// runner looks for: in eval a thread waiting on a pipe or for a process stops
// every other thread, so nothing could notice the time while one did. A
// script, and not a command line, because eval escapes the redirections in
// one it gives cmd.
//
// It runs in cwd if one is given. Its files in dir are named after name, so
// a build and a run of the same test keep theirs apart.
function runWithTimeout(command:Array<String>, dir:String, seconds:Float, ?onTimeout:Int->String, ?cwd:String, name = "run"):RunResult {
	// Whole paths, which still name them after the script moves to cwd
	final base = FileSystem.fullPath(dir).replace("\\", "/");
	final stdoutFile = '$base/$name-stdout.txt';
	final stderrFile = '$base/$name-stderr.txt';
	final exitFile = '$base/$name-exit.txt';
	for (file in [stdoutFile, stderrFile, exitFile]) {
		try {
			if (FileSystem.exists(file)) {
				FileSystem.deleteFile(file);
			}
		} catch (e) {
			// Held by the run before, which timed out and could not be stopped
			throw 'its last run could not be stopped, and still has $file open';
		}
	}
	final proc = if (isWindows) {
		final win = (path:String) -> '"' + path.replace("/", "\\") + '"';
		final script = '$dir/$name.cmd';
		final enter = cwd == null ? "" : 'cd /d ${win(FileSystem.fullPath(cwd))} && ';
		File.saveContent(script, [
			"@echo off",
			'$enter${command.map(win).join(" ")} >${win(stdoutFile)} 2>${win(stderrFile)}',
			'(echo %errorlevel%)>${win(exitFile)}',
			""
		].join("\r\n"));
		new Process("cmd", ["/d", "/c", script.replace("/", "\\")]);
	} else {
		final quote = (word:String) -> "'" + word.replace("'", "'\\''") + "'";
		final script = '$dir/$name.sh';
		final enter = cwd == null ? "" : 'cd ${quote(FileSystem.fullPath(cwd))} && ';
		File.saveContent(script, '$enter${command.map(quote).join(" ")} >${quote(stdoutFile)} 2>${quote(stderrFile)}\necho $$? >${quote(exitFile)}\n');
		new Process("sh", [script]);
	}
	final shellPid = proc.getPid();
	// Nothing is written to it. Open, it left cmd waiting for ever on a Ctrl-C,
	//  which asks whether to stop the script and reads the answer from it
	proc.stdin.close();

	var code:Null<Int> = null;
	final deadline = Sys.time() + seconds;
	while (true) {
		// Done once it has the whole line
		final exit = readIfThere(exitFile);
		code = exit.endsWith("\n") ? Std.parseInt(exit.trim()) : null;
		if (code != null || Sys.time() > deadline) {
			break;
		}
		Sys.sleep(pollSeconds);
	}

	final timedOut = code == null;
	var hangReport = "";
	if (timedOut) {
		if (onTimeout != null) {
			hangReport = onTimeout(shellPid);
		}
		killTree(shellPid);
	}
	// With its exit code written, the shell has ended or is about to. Stopped
	//  after a timeout, it may not end, as when what it waits for is stuck where
	//  it cannot be ended, and eval cannot wait for a process with a limit: a
	//  Windows arm64 run went silent here for two hours, until CI's own limit.
	//  So it is left to end on its own.
	if (!timedOut) {
		proc.exitCode();
	}
	// Each test's pipes stayed open here, and every later test inherited them:
	//  after some 290 tests, SocketSelectHighDescriptors' sockets were past
	//  macOS's FD_SETSIZE of 1024, and its select failed.
	proc.close();

	return {
		stdout: readIfThere(stdoutFile),
		stderr: readIfThere(stderrFile),
		code: code,
		timedOut: timedOut,
		hangReport: hangReport,
	};
}

// The standard output of a short command, or "" if it could not run
function quiet(cmd:String, args:Array<String>):String {
	return try {
		final proc = new Process(cmd, args);
		final out = proc.stdout.readAll().toString();
		proc.stderr.readAll();
		proc.exitCode();
		proc.close();
		out;
	} catch (_) "";
}

// Stops pid and every process under it
function killTree(pid:Int) {
	if (isWindows) {
		quiet("taskkill", ["/F", "/T", "/PID", '$pid']);
		return;
	}
	// Each stopped as it is found, so none starts another while the tree is
	// gathered
	final tree = [pid];
	quiet("kill", ["-STOP", '$pid']);
	var i = 0;
	while (i < tree.length && tree.length < 1000) {
		for (line in quiet("pgrep", ["-P", '${tree[i]}']).split("\n")) {
			final child = Std.parseInt(line.trim());
			if (child != null && !tree.contains(child)) {
				quiet("kill", ["-STOP", '$child']);
				tree.push(child);
			}
		}
		i++;
	}
	quiet("kill", ["-KILL"].concat(tree.map(Std.string)));
}

function hasDefine(args:Array<String>, name:String) {
	for (i in 0...args.length) {
		if (args[i] == '-D$name' || args[i].startsWith('-D$name=')
			|| ((args[i] == "-D" || args[i] == "--define") && i + 1 < args.length && (args[i + 1] == name || args[i + 1].startsWith('$name=')))) {
			return true;
		}
	}
	return false;
}

// On Windows, before a hung test is stopped: a minidump of it, kept with its
// binaries, and the stacks of its threads if the runner has cdb. Whether a
// test hangs in its own code or in the loader before main shows there. The
// same for a hung build, whose dump is of the haxe that build.hxml started.
function captureWindowsHang(test:String, label:String, shellPid:Int, args:Array<String>, dumpName = "Main"):String {
	final dir = '$hangsDir/$test-$label';
	final shown = 'test/regression-hangs/$test-$label';
	try {
		FileSystem.createDirectory(dir);
	} catch (e) {
		return 'Could not keep the hung process: $e\n';
	}
	final dump = FileSystem.fullPath(dir) + '\\$dumpName.dmp';
	final bin = FileSystem.fullPath('$test/bin');
	final arch = hasDefine(args, "HXCPP_ARM64") ? "arm64" : hasDefine(args, "HXCPP_M32") ? "x86" : "x64";
	final programs = Sys.getEnv("ProgramFiles(x86)") ?? "C:\\Program Files (x86)";
	final cdb = '$programs\\Windows Kits\\10\\Debuggers\\$arch\\cdb.exe';
	final script = [
		"$ErrorActionPreference = 'Stop'",
		// Everything still running under the test, such as a child it waits
		// for, or the WerFault.exe that a crash starts
		"$all = @(Get-CimInstance Win32_Process)",
		"function Show-Tree($parent, $depth) {",
		"  if ($depth -gt 8) { return }",
		"  foreach ($p in $all | Where-Object ParentProcessId -eq $parent) { ('  ' * $depth) + \"$($p.Name) $($p.ProcessId): $($p.CommandLine)\"; Show-Tree $p.ProcessId ($depth + 1) }",
		"}",
		"'Processes under the shell of the hung test:'",
		'Show-Tree $shellPid 1',
		'$$test = Get-CimInstance Win32_Process -Filter "ParentProcessId=$shellPid" | Where-Object Name -ne "conhost.exe" | Select-Object -First 1',
		"if (-not $test) { 'No process was left under the shell of the hung test'; exit }",
		"$id = [int]$test.ProcessId",
		"Add-Type -TypeDefinition @'",
		"using System; using System.Runtime.InteropServices; using Microsoft.Win32.SafeHandles;",
		"public static class HangDump {",
		"  [DllImport(\"dbghelp.dll\", SetLastError = true)]",
		"  public static extern bool MiniDumpWriteDump(IntPtr process, uint pid, SafeFileHandle file, uint type, IntPtr exception, IntPtr user, IntPtr callback);",
		"}",
		"'@",
		// Full memory, handles, thread and unloaded module lists
		'$$file = [IO.File]::Create(\'$dump\')',
		'try {',
		'  if ([HangDump]::MiniDumpWriteDump((Get-Process -Id $$id).Handle, $$id, $$file.SafeFileHandle, 0x1826, [IntPtr]::Zero, [IntPtr]::Zero, [IntPtr]::Zero)) {',
		'    "Minidump of the hung process: $shown/$dumpName.dmp"',
		'  } else {',
		'    "Could not write a minidump of the hung process: error $$([Runtime.InteropServices.Marshal]::GetLastWin32Error())"',
		'  }',
		'} catch { "Could not write a minidump of the hung process: $$_" } finally { $$file.Close() }',
		'$$cdb = \'$cdb\'',
		'if (Test-Path $$cdb) {',
		// Attached without stopping it as a debugger would, and left as it was
		'  $$out = Join-Path \'${FileSystem.fullPath(dir)}\' cdb.txt',
		'  $$cdbArgs = @("-pv", "-p", "$$id", "-lines", "-y", \'"$bin"\', "-c", \'"~*k 60; q"\')',
		'  $$p = Start-Process -FilePath $$cdb -ArgumentList $$cdbArgs -NoNewWindow -PassThru -RedirectStandardOutput $$out',
		'  if (-not $$p.WaitForExit(120000)) { $$p.Kill(); "(cdb timed out)" }',
		'  "Stacks of the hung process, from cdb:"',
		'  Get-Content $$out',
		'} else { "No cdb at $$cdb for the stacks of the hung process" }',
	].join("\n");
	File.saveContent('$dir/capture.ps1', script);
	final capture = runWithTimeout(["powershell", "-NoProfile", "-NonInteractive", "-ExecutionPolicy", "Bypass", "-File", '$dir/capture.ps1'], dir, 300);
	if (FileSystem.exists(dump)) {
		for (file in FileSystem.readDirectory('$test/bin')) {
			final ext = file.substr(file.lastIndexOf(".") + 1).toLowerCase();
			if (["exe", "pdb", "dll", "cppia"].contains(ext) && !FileSystem.isDirectory('$test/bin/$file')) {
				File.copy('$test/bin/$file', '$dir/$file');
			}
		}
	}
	final report = capture.stdout + capture.stderr;
	return capture.timedOut ? report + "(Could not finish looking at the hung process)\n" : report;
}

// The end of a test's output, where a crash or a sanitizer leaves its report
function printOutput(label:String, text:String) {
	if (text == "") {
		return;
	}
	final limit = 8000;
	Sys.println('$label:');
	Sys.println(text.length > limit ? "..." + text.substr(text.length - limit) : text);
}

function printTimedOut(result:RunResult) {
	printOutput("Stdout until then", result.stdout);
	printOutput("Stderr until then", result.stderr);
	if (result.hangReport != "") {
		Sys.print(result.hangReport);
	}
}

// emscripten-skip.txt: one "Test: reason" per line, for the tests that need
// what a program under node does not have
function emscriptenSkips():Map<String, String> {
	final skips = new Map<String, String>();
	for (line in File.getContent("emscripten-skip.txt").split("\n")) {
		line = line.trim();
		if (line == "" || line.startsWith("#")) {
			continue;
		}
		final colon = line.indexOf(":");
		skips[line.substr(0, colon).trim()] = line.substr(colon + 1).trim();
	}
	return skips;
}

function main() {
	var successes = 0;
	var total = 0;

	var args = Sys.args();
	// Comma-separated tests that the Haxe in use cannot build, such as one its
	// compiler rejects
	final skipList = Sys.getEnv("REGRESSION_SKIP");
	final skip = skipList == null ? [] : skipList.split(",");

	final emscripten = hasDefine(args, "emscripten");
	final emscriptenSkip = emscripten ? emscriptenSkips() : new Map<String, String>();
	if (emscripten) {
		// Tests read their own files, and cppia hosts load their scripts
		args = args.concat(["-D", "HXCPP_LINK_NODERAWFS"]);
	}

	final timeoutSetting = Std.parseFloat(Sys.getEnv("REGRESSION_TIMEOUT") ?? "");
	final timeout = timeoutSetting > 0 ? timeoutSetting : emscripten ? emscriptenTimeoutSeconds : defaultTimeoutSeconds;

	for (test in FileSystem.readDirectory(".")) {
		if (!FileSystem.isDirectory(test)) {
			continue;
		}
		if (skip.contains(test)) {
			Sys.println('Skipping $test');
			continue;
		}
		if (emscriptenSkip.exists(test)) {
			Sys.println('Skipping $test on Emscripten: ${emscriptenSkip[test]}');
			continue;
		}

		total++;

		// Timed as a run is. Both Windows jobs of one CI run went silent for
		// hours after a cppia host of theirs linked, until CI's own limit, with
		// one haxe and nothing under it left running. Its output is in files,
		// shown once it ends
		final bin = '$test/bin';
		if (!FileSystem.exists(bin)) {
			FileSystem.createDirectory(bin);
		}
		function build(attempt:Int) {
			final onTimeout = (shellPid:Int) -> {
				final keep = isWindows && !emscripten;
				Sys.println('The build of test $test has run for $buildTimeoutSeconds s: ${keep ? "keeping a minidump of its haxe, then " : ""}stopping it');
				keep ? captureWindowsHang(test, 'build-$attempt', shellPid, args, "haxe") : "";
			};
			// From inside the test, not with -C: Haxe 5.0.0-preview.1 does not keep the
			// -C directory for the sections after --next, which the cppia tests use
			return runWithTimeout(["haxe", "build.hxml"].concat(args), bin, buildTimeoutSeconds, onTimeout, test, "build");
		}
		var built = try build(1) catch (e) {
			Sys.println('Failed to build test $test: $e');
			continue;
		};
		if (built.timedOut) {
			Sys.println('Building test $test timed out after $buildTimeoutSeconds s: building it once more');
			printTimedOut(built);
			built = try build(2) catch (e) {
				Sys.println('Failed to build test $test: $e');
				continue;
			};
			if (built.timedOut) {
				Sys.println('Failed to build test $test: timed out after $buildTimeoutSeconds s, on both tries');
				printTimedOut(built);
				continue;
			}
			final message = 'Test $test built on its second try, after the first timed out after $buildTimeoutSeconds s';
			Sys.println(message);
			if (Sys.getEnv("GITHUB_ACTIONS") == "true") {
				Sys.println('::warning title=Regression test build timed out once::$message');
			}
		}
		Sys.print(built.stdout);
		Sys.print(built.stderr);
		if (built.code != 0) {
			Sys.println('Failed to build test $test. Exit code: ${built.code}');
			continue;
		}

		function runTest(run:Int) {
			// Said at once, so a log that stops after it shows where
			final onTimeout = (shellPid:Int) -> {
				final keep = isWindows && !emscripten;
				Sys.println('Test $test has run for $timeout s: ${keep ? "keeping a minidump of it, then " : ""}stopping it');
				keep ? captureWindowsHang(test, '$run', shellPid, args) : "";
			};
			final command = emscripten ? ["node", '$test/bin/Main.js'] : ['$test/bin/Main'];
			return runWithTimeout(command, '$test/bin', timeout, onTimeout);
		}

		var result = try runTest(1) catch (e) {
			Sys.println('Test $test failed: $e');
			continue;
		};
		final retried = result.timedOut;
		if (result.timedOut) {
			// A freshly linked program can wait in the Windows loader while it
			// is scanned, which a second run does not
			Sys.println('Test $test timed out after $timeout s: running it once more');
			printTimedOut(result);
			result = try runTest(2) catch (e) {
				Sys.println('Test $test failed: $e');
				continue;
			};
			if (result.timedOut) {
				Sys.println('Test $test failed: timed out after $timeout s, on both runs');
				printTimedOut(result);
				continue;
			}
		}

		if (result.code != 0) {
			Sys.println('Test $test failed: return code was ${result.code}');
			printOutput("Stderr", result.stderr);
			continue;
		}

		final expectedStdout = File.getContent('$test/stdout.txt').replace("\r\n", "\n");
		if (result.stdout != expectedStdout) {
			Sys.println('Test $test failed: Output did not match');

			Sys.println("Expected stdout:");
			Sys.println(expectedStdout);
			Sys.println("Actual stdout:");
			Sys.println(result.stdout);
			printOutput("Stderr", result.stderr);
			continue;
		}

		if (retried) {
			final message = 'Test $test passed on its second run, after the first timed out after $timeout s';
			Sys.println(message);
			if (Sys.getEnv("GITHUB_ACTIONS") == "true") {
				Sys.println('::warning title=Regression test timed out once::$message');
			}
		}
		successes++;
	}

	Sys.println('Regression tests complete. Successes: $successes / $total');

	if (successes < total) {
		Sys.exit(1);
	}
}
