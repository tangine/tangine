//ff:type feature=engine type=model
//ff:what memoCalls — counts how many times MemoCountedRule actually ran
package tangine

import "sync/atomic"

var memoCalls atomic.Int64
