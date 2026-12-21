//ff:type feature=engine type=model
//ff:what MapContext — default Context implementation backed by map, carrying the rule result memo
package tangine

import "sync"

// MapContext is the default Context implementation using a map. It also
// carries the rule result memo of its lifetime (one request or workflow
// execution): the engine runs the same rule function with value-equal backing
// at most once while the context is unchanged, and every Set starts a new
// generation that forgets earlier results. A host Context that embeds
// *MapContext keeps the memo as long as its writes go through MapContext.Set.
type MapContext struct {
	judgmentMu sync.RWMutex
	judgments  sync.Map
	data       map[string]any
	memo       *ruleMemo
}
