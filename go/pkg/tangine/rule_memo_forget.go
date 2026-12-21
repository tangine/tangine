//ff:func feature=engine type=engine control=sequence
//ff:what forget — drops every memoized rule result (a Context write); nil memo is a no-op
package tangine

// forget drops every memoized result. Calls in flight still finish and hand
// their result to their waiters, but nothing later sees them.
func (m *ruleMemo) forget() {
	if m == nil {
		return
	}
	m.mu.Lock()
	m.entries = make(map[uintptr][]*memoEntry)
	m.mu.Unlock()
}
