// An addition asks the types of both sides while it links. A call with the
// wrong argument count stops linking before it had worked out its own.
class ArgCountAdd {
	static function main() {
		Sys.println(Thing.make(true).add(1, 2) + 1);
	}
}
