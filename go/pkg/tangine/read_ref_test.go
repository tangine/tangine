//ff:func feature=engine type=util control=sequence
//ff:what TestReadRef — empty path, one step, nested map and struct steps, absent steps
package tangine

import "testing"

func TestReadRef(t *testing.T) {
	ctx := NewContext()
	ctx.Set("user", map[string]any{"profile": specHolder{UserID: "u7"}})
	if _, ok := readRef(ctx, nil); ok {
		t.Fatal("empty path")
	}
	if v, ok := readRef(ctx, []string{"user", "profile", "UserID"}); !ok || v != "u7" {
		t.Fatalf("three steps: %v %v", v, ok)
	}
	if _, ok := readRef(ctx, []string{"none", "x"}); ok {
		t.Fatal("absent first step")
	}
	if _, ok := readRef(ctx, []string{"user", "none", "x"}); ok {
		t.Fatal("absent middle step")
	}
}
