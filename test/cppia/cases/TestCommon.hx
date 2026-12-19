package cases;

import cpp.cppia.Host;
import cpp.vm.Gc;
import cpp.vm.WeakRef;
import utest.Test;
import utest.Assert;

private class HostOne implements pack.HostInterface
{
    public static var called = 0;

    public function new() {}

    public function getOne() : Int {
        called ++;
        return 1;
    }

    public function getOneString() : String {
        called++;
        return "1";
    }
}

class TestCommon extends Test {
    function setupClass() {  
        Common.hostImplementation = new HostOne();
    
        Common.callback = () -> Common.callbackSet = 1;

        Host.main();
    }

    // A JIT that cannot get executable memory leaves every function in the
    // interpreter without failing anything, so the jit run checks it ran
    function testJitIsActiveWhenAsked() {
        final asked = Sys.args().indexOf('-jit') >= 0;
        final active:Bool = untyped __global__.__scriptable_cppia_jit_active();
        Assert.equals(asked, active, asked ? 'Asked for the JIT, but scripts run in the interpreter' : 'The JIT is active, but it was not asked for');
    }

    function testStatus() {
        Assert.equals('ok', Common.status);
    }

    @:depends(testStatus)
    function testClientImplementation() {
        Assert.equals(2, HostOne.called, 'No client implementation call');

        if (Assert.notNull(Common.clientImplementation, 'No client implementation')) {
            Assert.equals(1, Common.clientImplementation.getOne(), 'Bad client Int implementation');
            Assert.equals('1', Common.clientImplementation.getOneString(), 'Bad client String implementation');
        }
    }

    @:depends(testStatus)
    function testResolvingScriptType() {
        var hostBase:HostBase = Type.createInstance(Type.resolveClass("ClientExtends2"),[]);
        if (Assert.notNull(hostBase, 'Failed to create client type')) {
            Assert.isTrue(hostBase.testUpdateOverride(), 'Bad update override');
        }
    }

    @:depends(testStatus)
    function testCallback() {
        Common.callback();
    
        Assert.equals(2, Common.callbackSet, 'Bad cppia closure');
    }

    function testNewOfUnlinkedClass() {
        final source = sys.io.File.getBytes('bin/unlinked.cppia');

        Assert.raises(() -> cpp.cppia.Module.fromData(source.getData()), String, 'Linked a new of a class the host does not have');

        // The message names everything missing, once each, for a host to show its user
        try {
            cpp.cppia.Module.fromData(source.getData());
        } catch (e:String) {
            Assert.equals('Could not link new Unlinked, static function Unlinked.make, static Unlinked.count, HostBase.notInHost, HostBase.notInHostVar, static HostBase.notInHostStatic', e);
        }
    }

    function testSuperClassNotInHost() {
        final source = sys.io.File.getBytes('bin/unlinked-super.cppia');

        try {
            cpp.cppia.Module.fromData(source.getData());
            Assert.fail('Linked a class whose super class the host does not have');
        } catch (e:String) {
            Assert.equals('Could not link class UnlinkedChild: the host has no super class UnlinkedBase', e);
        }
    }

    @:depends(testStatus)
    function testStackObjectAfterScriptAllocations() {
        final nursery = Type.resolveClass('ClientNursery');
        Reflect.callMethod(nursery, Reflect.field(nursery, 'allocate'), []);
        // Only the stack references it, so only the nursery scan finds it.
        final kept = [42];

        Gc.run(false);
        final junk = [for (i in 0...100000) [i]];

        Assert.equals(42, kept[0]);
    }

    @:depends(testStatus)
    function testSetFieldOfOldObject() {
        final holder = Type.createInstance(Type.resolveClass('ClientHolder'), []);

        // Full collections make the holder old: a generational collection no longer traverses it.
        for (_ in 0...3) {
            Gc.run(true);
        }
        final values = setValues(holder);
        Gc.run(false);

        Assert.notNull(values.get(), 'Freed a value set by name on an old object');
    }

    // Only a weak reference to the value leaves this frame, so that the stack does not keep it.
    static function setValues(holder:Dynamic):WeakRef<Array<Int>> {
        final values = [42];
        Reflect.setField(holder, 'values', values);
        return new WeakRef(values);
    }

    @:depends(testStatus)
    function testModuleValuesCreatedWhenOld() {
        final values = Type.resolveClass('ClientModuleValues');

        // Full collections make the module old: a generational collection no longer traverses it.
        for (_ in 0...3) {
            Gc.run(true);
        }
        final created = createValues(values);
        Gc.run(false);

        for (value in created) {
            Assert.notNull(value.get(), 'Freed a value that the old module holds');
        }
    }

    // Only weak references to the values leave this frame, so that the stack does not keep them.
    static function createValues(values:Dynamic):Array<WeakRef<Dynamic>> {
        return [for (name in ['literal', 'assigned']) new WeakRef<Dynamic>(Reflect.callMethod(values, Reflect.field(values, name), []))];
    }

    @:depends(testStatus)
    function testFunctionArgCounts() {
        final cls = Type.resolveClass('ClientArgCounts');

        if (Assert.notNull(cls, 'Unable to resolve ClientArgCounts')) {
            Assert.same([2, 3, 1, 2, 1, 0, -1, -1, -1], Reflect.callMethod(cls, Reflect.field(cls, 'counts'), []), 'Counts read in the script');

            final obj = Type.createInstance(cls, []);
            Assert.equals(2, hxcpp.FunctionArgs.count(Reflect.field(obj, 'two')), 'A script method read in the host');
            Assert.equals(3, hxcpp.FunctionArgs.count(Reflect.field(cls, 'three')), 'A script static read in the host');
        }
    }

    @:depends(testStatus)
    function testBoolMemberStorage() {
        final cls = Type.resolveClass('ClientBoolField');

        if (Assert.notNull(cls, 'Unable to resolve ClientBoolField')) {
            final obj = Type.createInstance(cls, []);

            Assert.same(Type.ValueType.TBool, Type.typeof(Reflect.field(obj, 'flag')), 'Member Bool did not read back as a boolean');
            Assert.same(Type.ValueType.TBool, Type.typeof(Reflect.field(cls, 'staticFlag')), 'Static Bool did not read back as a boolean');
        }
    }

    @:depends(testStatus)
    function testFieldOrder() {
        final cls = Type.resolveClass('ClientFieldOrder');

        if (Assert.notNull(cls, 'Unable to resolve ClientFieldOrder')) {
            Assert.same(['c', 'b', 'd', 'a'], Reflect.callMethod(cls, Reflect.field(cls, 'fields'), []), 'Fields listed in the script');

            final made:Dynamic = Reflect.callMethod(cls, Reflect.field(cls, 'made'), []);
            Assert.same(['c', 'b', 'd', 'a'], Reflect.fields(made), 'Fields of a script object listed in the host');
            made.e = 7;
            Reflect.deleteField(made, 'c');
            Assert.same(['b', 'd', 'a', 'e'], Reflect.fields(made), 'Fields the host added and deleted');
            Assert.same(['b', 'd', 'a', 'e'], Reflect.fields(Reflect.copy(made)), 'Fields of a copy');
        }
    }

    function callConvert(name:String):Dynamic {
        final cls = Type.resolveClass('ClientJitConvert');

        if (!Assert.notNull(cls, 'Unable to resolve ClientJitConvert')) {
            return null;
        }

        return Reflect.callMethod(null, Reflect.field(cls, name), []);
    }

    @:depends(testStatus)
    function testSubtractionToString() {
        Assert.equals('1', callConvert('subtractToString'), 'Int subtraction into a string did not answer');
    }

    @:depends(testStatus)
    function testSubtractionToFloat() {
        Assert.floatEquals(2.5, callConvert('subtractToFloat'), 'Int subtraction into a float did not answer');
    }

    @:depends(testStatus)
    function testSubtractionToDynamic() {
        Assert.equals(5, callConvert('subtractToDynamic'), 'Int subtraction into a dynamic did not answer');
    }

    @:depends(testStatus)
    function testDynamicToString() {
        Assert.equals('hello!', callConvert('dynamicToString'), 'Dynamic into a string did not answer');
    }

    @:depends(testStatus)
    function testDynamicToFloat() {
        Assert.floatEquals(3.5, callConvert('dynamicToFloat'), 'Dynamic into a float did not answer');
    }

    @:depends(testStatus)
    function testDynamicToFloatInRegister() {
        Assert.floatEquals(3.0, callConvert('dynamicToFloatInRegister'), 'Dynamic into a float register did not answer');
    }

    function callBoolConst(name:String, args:Array<Dynamic>):Dynamic {
        final cls = Type.resolveClass('ClientBoolConst');

        if (!Assert.notNull(cls, 'Unable to resolve ClientBoolConst')) {
            return null;
        }

        return Reflect.callMethod(null, Reflect.field(cls, name), args);
    }

    @:depends(testStatus)
    function testBoolConstToDynamic() {
        Assert.equals('true', callBoolConst('constToDynamic', []),
            'Bool constant boxed as a number');
    }

    @:depends(testStatus)
    function testBoolConstInAnyArray() {
        final arr:Array<Any> = callBoolConst('anyArrayWithConsts', []);

        if (Assert.notNull(arr, 'No array returned')) {
            Assert.isTrue(Std.isOfType(arr[0], Bool), 'Bool constant did not store as a Bool');
            Assert.isTrue(Std.isOfType(arr[1], Bool), 'Bool constant did not store as a Bool');
            Assert.equals('true', Std.string(arr[0]), 'Bool constant stored in an Any array as a number');
            Assert.equals('false', Std.string(arr[1]), 'Bool constant stored in an Any array as a number');
        }
    }

    @:depends(testStatus)
    function testBoolComparisonInAnyArray() {
        final arr:Array<Any> = callBoolConst('anyArrayWithComparison', [3]);

        if (Assert.notNull(arr, 'No array returned')) {
            Assert.equals('true', Std.string(arr[0]), 'Bool comparison stored in an Any array as a number');
        }
    }

    @:depends(testStatus)
    function testHostToStringWithParameters() {
        // As in native code, a toString with parameters is not the one Std.string calls.
        Assert.equals('OptionalToStringChild', Std.string(new OptionalToString.OptionalToStringChild()));
        Assert.equals('ClientOptionalToString', Std.string(Type.createInstance(Type.resolveClass('ClientOptionalToString'), [])));
        Assert.equals('ClientRequiredToString', Std.string(Type.createInstance(Type.resolveClass('ClientRequiredToString'), [])));
        Assert.equals('zero', Std.string(Type.createInstance(Type.resolveClass('ClientZeroArgToString'), [])));
    }

    @:depends(testStatus)
    function testThrowReachesTheCaller() {
        final cls = Type.resolveClass('ClientThrower');

        if (Assert.notNull(cls, 'Unable to resolve ClientThrower')) {
            var caught:String = null;

            try {
                Reflect.callMethod(null, Reflect.field(cls, 'boom'), []);
            } catch (e:Dynamic) {
                caught = Std.string(e);
            }

            Assert.equals('boom', caught, 'The throw did not reach the caller');
            Assert.equals('still here', Std.string(Reflect.callMethod(null, Reflect.field(cls, 'fine'), [])),
                'A later call answered null, so the exception was left on the context');
        }
    }

    @:depends(testStatus)
    function testInterfaceCalling() {
        final obj : IFoo = Type.createInstance(Type.resolveClass('ClientFoo'), []);

        if (Assert.notNull(obj, 'Unable to create client implementation')) {
            Assert.equals('foo', obj.baz());
        }
    }

#if (haxe >= version("4.3.6"))
    @:depends(testStatus)
    function testMultiLevelInheritance() {
        if (Assert.notNull(Common.clientRoot, 'Null client root class')) {
            if (Assert.equals(3, Common.clientRoot.values.length, 'Expected three items in the array')) {
                Assert.equals(0, Common.clientRoot.values[0]);
                Assert.equals(1, Common.clientRoot.values[1]);
                Assert.equals(2, Common.clientRoot.values[2]);
            }
        }
    }
#end
}