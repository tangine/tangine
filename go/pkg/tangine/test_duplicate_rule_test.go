//ff:func feature=engine type=engine control=sequence
//ff:what TestDuplicateRule — tests duplicate Rule registration returns an evaluation error
package tangine

import (
	"strings"
	"testing"
)

func TestDuplicateRule(t *testing.T) {
	g := NewGraph("test")
	g.Rule(WarrantA)
	g.Rule(WarrantA)
	if _, _, err := g.Evaluate(NewContext()); err == nil || !strings.Contains(err.Error(), "duplicate rule registration") {
		t.Fatalf("expected duplicate registration error, got %v", err)
	}
}
