//ff:func feature=engine type=engine control=sequence
//ff:what TestDuplicateExcept — tests duplicate Except registration returns an evaluation error
package toulmin

import (
	"strings"
	"testing"
)

func TestDuplicateExcept(t *testing.T) {
	g := NewGraph("test")
	g.Except(DefeaterC)
	g.Except(DefeaterC)
	if _, _, err := g.Evaluate(NewContext()); err == nil || !strings.Contains(err.Error(), "duplicate rule registration") {
		t.Fatalf("expected duplicate registration error, got %v", err)
	}
}
