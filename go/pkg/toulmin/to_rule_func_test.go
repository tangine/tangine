//ff:func feature=engine type=engine control=iteration dimension=1
//ff:what TestToRuleFunc — tests toRuleFunc for the verdict signature, the wrapped bool signature, and the invalid signatures
package toulmin

import (
	"testing"
)

func TestToRuleFunc(t *testing.T) {
	cases := []struct {
		name string
		run  func(t *testing.T)
	}{
		{"VerdictSignature", func(t *testing.T) {
			fn := func(ctx Context, backing Backing) (float64, any) { return 0.5, "ev" }
			wrapped := toRuleFunc(fn)
			v, evidence := wrapped(NewContext(), nil)
			if v != 0.5 {
				t.Errorf("expected verdict=0.5, got %v", v)
			}
			if evidence != "ev" {
				t.Errorf("expected evidence=%q, got %v", "ev", evidence)
			}
		}},
		{"BoolSignature", func(t *testing.T) {
			fn := func(ctx Context, backing Backing) (bool, any) { return true, "ev" }
			wrapped := toRuleFunc(fn)
			v, evidence := wrapped(NewContext(), nil)
			if v != 1.0 {
				t.Errorf("expected true → +1, got %v", v)
			}
			if evidence != "ev" {
				t.Errorf("expected evidence=%q, got %v", "ev", evidence)
			}
		}},
		{"WrongType", func(t *testing.T) {
			if toRuleFunc(func() {}) != nil {
				t.Fatal("accepted invalid signature")
			}
		}},
	}
	for _, c := range cases {
		t.Run(c.name, c.run)
	}
}
