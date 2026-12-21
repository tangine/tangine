//ff:func feature=engine type=util control=sequence
//ff:what TestReadPath — one step, absent key, and a second step into a map
package tangine

import "testing"

func TestReadPath(t *testing.T) {
	ctx := NewContext()
	ctx.Set("user", map[string]any{"user-id": int64(7)})
	if v, ok := readPath(ctx, []string{"user"}); !ok || v == nil {
		t.Fatal("one step")
	}
	if _, ok := readPath(ctx, []string{"none", "x"}); ok {
		t.Fatal("absent key")
	}
	if v, ok := readPath(ctx, []string{"user", "user-id"}); !ok || v != int64(7) {
		t.Fatalf("two steps: %v %v", v, ok)
	}
}
