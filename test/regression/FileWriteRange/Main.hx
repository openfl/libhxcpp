import haxe.io.Bytes;

// A write's position and length are checked against the buffer. Their sum was
// compared with its size, so where the sum passed the largest Int the check let
// it through, and the write went on past the end of the buffer.
class Main {
	static function main() {
		var path = "write-range-" + Std.string(Date.now().getTime()) + ".tmp";
		var bytes = Bytes.ofString("0123456789");
		var output = sys.io.File.write(path);
		var write = function(position:Int, length:Int) {
			var result = try Std.string(output.writeBytes(bytes, position, length)) catch (e:Dynamic) "threw " + e;
			output.flush();
			Sys.println('$position $length: $result, ${sys.FileSystem.stat(path).size} bytes in the file');
		}
		write(0, 10);
		write(9, 1);
		write(10, 0);
		write(9, 2);
		write(10, 1);
		write(11, 0);
		write(-1, 1);
		write(0, -1);
		write(1, 0x7fffffff);
		write(10, 0x7ffffff6);
		write(0x7fffffff, 1);
		write(0x7fffffff, 0x7fffffff);
		output.close();
		Sys.println(sys.io.File.getContent(path));
		sys.FileSystem.deleteFile(path);
	}
}
