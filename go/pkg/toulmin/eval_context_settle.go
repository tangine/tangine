//ff:func feature=engine type=engine control=sequence
//ff:what settle — apply exception gate and qualifier after shunting
package toulmin

func (ec *evalContext) settle(id string, applicability, v, gate float64) float64 {
	ec.applicability[id] = applicability
	q := ec.qualMap[id] * gate
	if q != 1 {
		v = q*(1+v) - 1
	}
	v = max(-1., min(1., v))
	ec.verdictCache[id] = v
	return v
}
