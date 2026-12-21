//ff:func feature=engine type=util control=iteration dimension=1
//ff:what TestStepInto — map key, struct and pointer fields, nil pointer, non-struct, missing field
package tangine

import "testing"

func TestStepInto(t *testing.T) {
	h := specHolder{UserID: "u1"}
	var nilPtr *specHolder
	cases := []struct {
		cur  any
		step string
		want any
		ok   bool
	}{
		{map[string]any{"a": 1}, "a", 1, true},
		{map[string]any{}, "a", nil, false},
		{h, "UserID", "u1", true},
		{&h, "userid", "u1", true},
		{nilPtr, "UserID", nil, false},
		{42, "x", nil, false},
		{h, "missing", nil, false},
	}
	for _, c := range cases {
		v, ok := stepInto(c.cur, c.step)
		if v != c.want || ok != c.ok {
			t.Errorf("%v.%s: got %v %v", c.cur, c.step, v, ok)
		}
	}
}
