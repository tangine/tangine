//ff:func feature=engine type=engine control=sequence
//ff:what TestDuplicateCounter — tests duplicate Counter registration returns an evaluation error
package tangine

import (
	"strings"
	"testing"
)

func TestDuplicateCounter(t *testing.T) {
	g := NewGraph("test")
	g.Counter(RebuttalB)
	g.Counter(RebuttalB)
	if _, _, err := g.Evaluate(NewContext()); err == nil || !strings.Contains(err.Error(), "duplicate rule registration") {
		t.Fatalf("expected duplicate registration error, got %v", err)
	}
}
