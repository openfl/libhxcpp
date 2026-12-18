class Main
{
	static function main()
	{
		var made:Base = Maker.make();
		Sys.println("who=" + made.who());
	}
}
