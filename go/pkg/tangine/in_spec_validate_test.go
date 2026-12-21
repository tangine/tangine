//ff:func feature=engine type=validator control=iteration dimension=1
//ff:what TestInSpecValidate — literal, 1–2 step paths valid; empty name and bad paths invalid
package tangine

import "testing"

func TestInSpecValidate(t *testing.T) {
	for _, s := range []InSpec{{Name: "a", Value: "x"}, {Name: "a", Path: []string{"k"}}, {Name: "a", Path: []string{"k", "j"}}} {
		if err := s.Validate(); err != nil {
			t.Errorf("%v: %v", s, err)
		}
	}
	for _, s := range []InSpec{{}, {Name: "a", Path: []string{"a", "b", "c"}}, {Name: "a", Path: []string{""}}} {
		if err := s.Validate(); err == nil {
			t.Errorf("%v: want error", s)
		}
	}
}
