//ff:func feature=engine type=engine control=sequence
//ff:what resolveOption — resolves EvalOption from variadic args with defaults
package toulmin

import (
	"fmt"
	"math"
)

// resolveOption returns the first option or a zero-value default.
// Duration implies Trace.
// Returns error if an unsupported method is requested.
func resolveOption(opts []EvalOption) (EvalOption, error) {
	if len(opts) == 0 {
		return EvalOption{}, nil
	}
	opt := opts[0]
	if !(opt.Retention >= 0 && opt.Retention <= 1) {
		return opt, fmt.Errorf("toulmin: retention outside [0,1]")
	}
	if opt.Method != Matrix && opt.Method != Recursive {
		return EvalOption{}, fmt.Errorf("toulmin: unsupported evaluation method %d", opt.Method)
	}
	if !(opt.Alpha >= 0 && opt.Alpha < math.Inf(1)) || !(opt.N >= 0 && opt.N < math.Inf(1)) {
		return EvalOption{}, fmt.Errorf("toulmin: Alpha and N must be finite and positive or zero for defaults")
	}
	if opt.Duration {
		opt.Trace = true
	}
	return opt, nil
}
