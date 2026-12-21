//ff:func feature=engine type=engine control=sequence
//ff:what TestRunRecursiveMethod — Run returns the option-resolution error for unsupported method
package tangine

import "testing"

func TestRunRecursiveMethod(t *testing.T) {
	g := NewGraph("recursive")
	g.Rule(WarrantA)

	results, trace, err := g.Run(NewContext(), EvalOption{Method: EvalMethod(99)})
	if err == nil {
		t.Fatal("expected error for unknown method")
	}
	if results != nil || trace.All() != nil {
		t.Errorf("on option error Run must return nil results and an empty trace, got results=%v trace=%v", results, trace.All())
	}
}
