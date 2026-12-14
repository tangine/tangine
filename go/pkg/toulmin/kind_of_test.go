//ff:func feature=engine type=util control=sequence
//ff:what TestKindOf — rule, bool rule, do, deprecated value form, and non-func values
package toulmin

import "testing"

func TestKindOf(t *testing.T) {
	value := func(Context, Backing) (any, error) { return nil, nil }
	if KindOf(RegRule) != KindRule || KindOf(RegBool) != KindRule || KindOf(RegDo) != KindDo {
		t.Fatal("rule/do kinds wrong")
	}
	if KindOf(value) != KindInvalid || KindOf(42) != KindInvalid || KindOf(nil) != KindInvalid {
		t.Fatal("invalid kinds wrong")
	}
}
