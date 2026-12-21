//ff:func feature=engine type=util control=sequence
//ff:what memoKeyOf — memo identity of a rule function: its code address if named, else 0 (never memoized)
package tangine

import (
	"reflect"
	"runtime"
	"strings"
)

// memoKeyOf returns fn's code address when fn is a named function or method
// expression, whose address identifies it. Closures (".funcN"), method values
// ("-fm") and generic instantiations ("[...]") share code across different
// captured state, so they get 0: the engine never memoizes them.
func memoKeyOf(fn any) uintptr {
	ptr := reflect.ValueOf(fn).Pointer()
	name := runtime.FuncForPC(ptr).Name()
	short := name[strings.LastIndex(name, "/")+1:]
	if strings.Contains(short, ".func") || strings.HasSuffix(short, "-fm") || strings.Contains(short, "[") {
		return 0
	}
	return ptr
}
