//ff:func feature=engine type=util control=sequence
//ff:what TestBackingSet — writes to the out path, ignores in spec of same name, no-op without out, invalid path error
package tangine

import "testing"

func TestBackingSet(t *testing.T) {
	ctx := NewContext()
	backing := Backing{InSpec{Name: "total", Path: []string{"in"}}, OutSpec{Name: "total", Path: []string{"sum"}}, OutSpec{Name: "bad"}}
	if err := backing.Set(ctx, "total", int64(3)); err != nil {
		t.Fatal(err)
	}
	if v, _ := ctx.Get("sum"); v != int64(3) {
		t.Fatalf("got %v", v)
	}
	if _, ok := ctx.Get("in"); ok {
		t.Fatal("wrote to in path")
	}
	if err := backing.Set(ctx, "none", 1); err != nil {
		t.Fatal("undeclared output must be a no-op")
	}
	if err := backing.Set(ctx, "bad", 1); err == nil {
		t.Fatal("want invalid path error")
	}
}
