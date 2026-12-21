//ff:func feature=engine type=util control=iteration dimension=1
//ff:what structField — finds an exported struct field by exact, then case-insensitive name
package tangine

import (
	"reflect"
	"strings"
)

// structField finds the exported field name of struct v, trying the exact
// name before a case-insensitive match.
func structField(v reflect.Value, name string) (reflect.Value, bool) {
	t := v.Type()
	if f, ok := t.FieldByName(name); ok && f.IsExported() {
		return v.FieldByIndex(f.Index), true
	}
	for i := 0; i < t.NumField(); i++ {
		sf := t.Field(i)
		if sf.IsExported() && strings.EqualFold(sf.Name, name) {
			return v.Field(i), true
		}
	}
	return reflect.Value{}, false
}
