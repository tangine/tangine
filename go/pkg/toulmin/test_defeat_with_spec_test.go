//ff:func feature=engine type=engine control=sequence
//ff:what TestDefeatWithSpec — tests defeat chain with spec parameters
package toulmin

import (
	"math"
	"testing"
)

func TestDefeatWithSpec(t *testing.T) {
	isIPInList := func(ctx Context, backing Backing) (float64, any) { return 1, nil }
	isAuth := func(ctx Context, backing Backing) (float64, any) { return 1, nil }
	g := NewGraph("test")
	auth := g.Rule(isAuth)
	blocked := g.Counter(isIPInList).With(&testSpec{Value: "blocklist"})
	allowed := g.Except(isIPInList).With(&testSpec{Value: "whitelist"})
	blocked.Attacks(auth)
	allowed.Attacks(blocked)
	_, results, err := g.evaluateRows(NewContext())
	if err != nil {
		t.Fatalf("unexpected error: %v", err)
	}
	if len(results) != 1 {
		t.Fatalf("expected 1 result, got %d", len(results))
	}
	// The whitelist Except gates blocklist's applicability to 0 (verdict -1), so the
	// blocklist no longer weighs on auth: auth = 1.0 (was 1/3 when Except sat in the denominator).
	expected := 1.0
	if math.Abs(results[0].Verdict-expected) > 0.001 {
		t.Errorf("expected ≈%f (whitelist defeats blocklist), got %f", expected, results[0].Verdict)
	}
}
