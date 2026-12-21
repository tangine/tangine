//ff:func feature=engine type=engine control=sequence
//ff:what memoOf — the rule result memo ctx carries, or nil when ctx is not a memoHolder
package tangine

// memoOf returns ctx's rule result memo, or nil for a Context that neither
// is nor embeds *MapContext (its rules then run on every visit, as before).
func memoOf(ctx Context) *ruleMemo {
	if h, ok := ctx.(memoHolder); ok {
		return h.memoStore()
	}
	return nil
}
