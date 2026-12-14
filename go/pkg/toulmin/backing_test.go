//ff:func feature=engine type=analyzer control=selection
//ff:what TestTraceBacking checks the public trace JSON field
package toulmin

import (
	"encoding/json"
	"testing"
)

func TestTraceBacking(t *testing.T) {
	data, err := json.Marshal(TraceEntry{Backing: Backing{InSpec{Name: "max", Value: 1}}})
	if err != nil {
		t.Fatal(err)
	}
	var fields map[string]json.RawMessage
	if err := json.Unmarshal(data, &fields); err != nil {
		t.Fatal(err)
	}
	if fields["backing"] == nil || fields["specs"] != nil {
		t.Fatal(string(data))
	}
}
