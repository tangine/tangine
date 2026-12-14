//ff:func feature=engine type=engine control=sequence
//ff:what TestBackingFind — tests Backing.Find returns matching spec and nil for nonexistent
package toulmin

import (
	"testing"
)

func TestBackingFind(t *testing.T) {
	backing := Backing{&testSpec{Value: "hello"}}

	found := backing.Find("testSpec")
	if found == nil {
		t.Fatal("expected to find testSpec, got nil")
	}
	ts, ok := found.(*testSpec)
	if !ok {
		t.Fatal("expected *testSpec type")
	}
	if ts.Value != "hello" {
		t.Errorf("expected Value 'hello', got '%s'", ts.Value)
	}

	missing := backing.Find("nonexistent")
	if missing != nil {
		t.Errorf("expected nil for nonexistent spec, got %v", missing)
	}
}
