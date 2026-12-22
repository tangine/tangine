//ff:func feature=engine type=engine control=sequence
//ff:what bindRule — capture the rule outcome once before combining attacks
package tangine

import "fmt"

func (ec *evalContext) bindRule(id string, ctx Context, opt EvalOption) error {
	if ec.ran[id] || ec.fnMap[id] == nil {
		return nil
	}
	if err := GoContext(ctx).Err(); err != nil {
		return err
	}
	if opt.Trace {
		ec.recordTrace(id, ctx, opt.Duration)
		return ec.err
	}
	ec.ran[id] = true
	v, evidence, _, err := ec.callRule(id, ctx)
	if err != nil {
		return fmt.Errorf("rule %q: %w", id, err)
	}
	ec.setOutcome(id, v, evidence)
	return nil
}
