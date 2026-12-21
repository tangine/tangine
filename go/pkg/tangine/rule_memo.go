//ff:type feature=engine type=model
//ff:what ruleMemo — per-Context memo of rule results keyed by function identity and value-equal backing
package tangine

import "sync"

// ruleMemo remembers rule results for one Context generation. entries maps a
// rule function's code address (memoKeyOf) to the calls made with it; backing
// are compared by value (reflect.DeepEqual). forget drops the whole map, so a
// result never outlives a Context write. mu guards entries; a call in flight
// is shared through its entry's done channel.
type ruleMemo struct {
	mu      sync.Mutex
	entries map[uintptr][]*memoEntry
}
