//ff:func feature=engine type=engine control=sequence
//ff:what TestEmptyGraph — tests that empty graph rejects an absent claim
package tangine

import (
	"testing"
)

func TestEmptyGraph(t *testing.T) {
	g := NewGraph("test")
	_, results, err := g.evaluateRows(NewContext())
	if err == nil || len(results) != 0 {
		t.Fatal("empty graph accepted")
	}
}
