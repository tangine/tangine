//ff:func feature=engine type=engine control=iteration dimension=1
//ff:what claim — finds the memo entry for key and value-equal backing, or adds one the caller must fill
package toulmin

import "reflect"

// claim returns the entry recorded for key with backing value-equal to backing
// (owner false: wait on done and read it), or adds a new entry and returns it
// with owner true: the caller runs the rule and must call settle. Entries of
// failed calls are skipped.
func (m *ruleMemo) claim(key uintptr, backing Backing) (e *memoEntry, owner bool) {
	m.mu.Lock()
	defer m.mu.Unlock()
	for _, x := range m.entries[key] {
		if !x.failed && reflect.DeepEqual(x.backing, backing) {
			return x, false
		}
	}
	e = &memoEntry{backing: backing, done: make(chan struct{})}
	m.entries[key] = append(m.entries[key], e)
	return e, true
}
