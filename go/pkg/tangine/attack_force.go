//ff:func feature=engine type=util control=sequence
//ff:what attackForce — resolves the optional force argument of Attacks (default 1, error if invalid)
package tangine

import (
	"errors"
	"math"
)

// attackForce returns the attack force for Attacks' variadic argument.
// No value → 1. Returns an error if more than one value is given, or the value is NaN
// or outside [0.0, 1.0] (same convention as Qualifier).
func attackForce(force []float64) (float64, error) {
	if len(force) == 0 {
		return 1.0, nil
	}
	if len(force) > 1 {
		return 0, errors.New("tangine: edge accepts at most one force value")
	}
	f := force[0]
	if math.IsNaN(f) || f < 0.0 || f > 1.0 {
		return 0, errors.New("tangine: force must be between 0.0 and 1.0")
	}
	return f, nil
}
