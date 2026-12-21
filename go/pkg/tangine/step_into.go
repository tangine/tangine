//ff:func feature=engine type=util control=sequence
//ff:what stepInto — one walk step into a map[string]any key or an exported struct field
package tangine

import "reflect"

// stepInto returns cur[step] for a map[string]any, or the exported field step
// of a struct or non-nil struct pointer. Anything else yields (nil, false).
func stepInto(cur any, step string) (any, bool) {
	if m, isMap := cur.(map[string]any); isMap {
		v, ok := m[step]
		return v, ok
	}
	rv := reflect.ValueOf(cur)
	if rv.Kind() == reflect.Ptr && !rv.IsNil() {
		rv = rv.Elem()
	}
	if rv.Kind() != reflect.Struct {
		return nil, false
	}
	fv, ok := structField(rv, step)
	if !ok {
		return nil, false
	}
	return fv.Interface(), true
}
