//ff:func feature=engine type=engine control=sequence
//ff:what TestEvalContextCallRule — memoized through a MapContext; direct for plain Contexts and unkeyed rules
package tangine

import "testing"

func TestEvalContextCallRule(t *testing.T) {
	ec := &evalContext{
		fnMap:      map[string]func(Context, Backing) (float64, any){"r": MemoCountedRule},
		backingMap: map[string]Backing{"r": nil},
		memoKeys:   map[string]uintptr{"r": memoKeyOf(MemoCountedRule)},
	}
	memoCalls.Store(0)
	ctx := NewContext()
	ec.callRule("r", ctx)
	ec.callRule("r", ctx)
	if memoCalls.Load() != 1 {
		t.Fatalf("memoized: ran %d", memoCalls.Load())
	}
	plain := plainContext{m: map[string]any{}}
	ec.callRule("r", plain)
	ec.callRule("r", plain)
	if memoCalls.Load() != 3 {
		t.Fatalf("plain ctx: ran %d", memoCalls.Load())
	}
	ec.memoKeys["r"] = 0
	ec.callRule("r", ctx)
	if memoCalls.Load() != 4 {
		t.Fatalf("unkeyed: ran %d", memoCalls.Load())
	}
}
