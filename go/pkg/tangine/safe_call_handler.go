//ff:func feature=engine type=engine control=sequence
//ff:what safeCallHandler — executes a node handler with panic recovery
package tangine

import "fmt"

// safeCallHandler runs h with panic recovery. Returns error if h panics or returns an error.
func safeCallHandler(h NodeHandler, self TraceEntry, t Trace) (err error) {
	defer func() {
		if r := recover(); r != nil {
			err = fmt.Errorf("handler panicked: %v", r)
		}
	}()
	return h(self, t)
}
