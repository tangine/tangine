//ff:func feature=engine type=util control=sequence
//ff:what TestBackingInput — finds an InSpec by name, skipping an OutSpec of the same name; none found
package toulmin

import "testing"

func TestBackingInput(t *testing.T) {
	backing := Backing{OutSpec{Name: "a"}, InSpec{Name: "b"}, InSpec{Name: "a", Value: 1}}
	if in, found := backing.input("a"); !found || in.Value != 1 {
		t.Fatalf("found: %v %v", in, found)
	}
	if _, found := backing.input("none"); found {
		t.Fatal("none")
	}
}
