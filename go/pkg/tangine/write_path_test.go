//ff:func feature=engine type=util control=sequence
//ff:what TestWritePath — one step, new map, copy-on-write into a map, and a non-map error
package tangine

import "testing"

func TestWritePath(t *testing.T) {
	ctx := NewContext()
	if err := writePath(ctx, []string{"a"}, 1); err != nil {
		t.Fatal(err)
	}
	if err := writePath(ctx, []string{"user", "token"}, "t"); err != nil {
		t.Fatal(err)
	}
	old, _ := ctx.Get("user")
	if err := writePath(ctx, []string{"user", "id"}, int64(1)); err != nil {
		t.Fatal(err)
	}
	cur, _ := ctx.Get("user")
	m := cur.(map[string]any)
	if m["token"] != "t" || m["id"] != int64(1) || len(old.(map[string]any)) != 1 {
		t.Fatalf("copy-on-write failed: old=%v new=%v", old, m)
	}
	if err := writePath(ctx, []string{"a", "b"}, 2); err == nil {
		t.Fatal("want error writing into a non-map")
	}
}
