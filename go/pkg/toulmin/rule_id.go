//ff:func feature=engine type=util control=iteration dimension=1
//ff:what ruleID — generates unique rule identifier from funcID and backing
package toulmin

import (
	"encoding/json"
	"fmt"
	"sort"
	"strings"
)

// ruleID returns a unique identifier for a rule.
// If backing is empty, returns funcID only.
// If backing is non-empty, returns funcID + "#" + sorted spec identifiers,
// where each identifier combines the spec's type name (SpecName) with a
// JSON value serialization of its fields. JSON serializes nested pointers
// and interface values by value, so equal backing produce equal identifiers
// regardless of instance address. Backing that fail to serialize fall back to
// %+v (collision-avoidance preferred over stability).
func ruleID(fn any, backing Backing) string {
	id := funcID(fn)
	if len(backing) == 0 {
		return id
	}
	names := make([]string, len(backing))
	for i, s := range backing {
		b, err := json.Marshal(s)
		if err != nil {
			b = []byte(fmt.Sprintf("%+v", s))
		}
		names[i] = s.SpecName() + string(b)
	}
	sort.Strings(names)
	return id + "#" + strings.Join(names, "+")
}
