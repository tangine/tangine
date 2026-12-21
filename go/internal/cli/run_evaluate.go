//ff:func feature=cli type=command control=sequence
//ff:what runEvaluate — executes example evaluation and prints results
package cli

import (
	"encoding/json"
	"os"

	"github.com/spf13/cobra"
	"github.com/tangine/tangine/go/pkg/tangine"
)

// runEvaluate demonstrates the graph with example warrant + defeater rules.
func runEvaluate(cmd *cobra.Command, args []string) error {
	g := tangine.NewGraph("evaluate")
	warrant := g.Rule(func(ctx tangine.Context, backing tangine.Backing) (float64, any) { return 1, nil }).
		With(&demoSpec{Value: "Bohm-Jacopini theorem"})
	g.Except(func(ctx tangine.Context, backing tangine.Backing) (float64, any) { return 1, nil }).
		With(&demoSpec{Value: "test files conventionally group multiple test funcs"}).
		Attacks(warrant)
	ctx := tangine.NewContext()
	verdict, evidence, err := g.Evaluate(ctx)
	if err != nil {
		return err
	}
	enc := json.NewEncoder(os.Stdout)
	enc.SetIndent("", "  ")
	return enc.Encode(map[string]any{"verdict": verdict, "evidence": evidence})
}
