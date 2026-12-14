//ff:func feature=engine type=engine control=sequence
//ff:what TestTimedCall — returns safeCall's result and a non-negative duration; errors pass through
package toulmin

import "testing"

func TestTimedCall(t *testing.T) {
	v, ev, dur, err := timedCall(func(Context, Backing) (float64, any) { return 1, "e" }, NewContext(), nil)
	if v != 1 || ev != "e" || dur < 0 || err != nil {
		t.Fatalf("got %v %v %v %v", v, ev, dur, err)
	}
	if _, _, _, err := timedCall(func(Context, Backing) (float64, any) { return 2, nil }, NewContext(), nil); err == nil {
		t.Fatal("want out-of-range error")
	}
}
