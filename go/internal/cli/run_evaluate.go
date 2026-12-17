//ff:func feature=cli type=command control=sequence
//ff:what runEvaluate — executes example evaluation and prints results
package cli

import (
	"encoding/json"
	"os"

	"github.com/spf13/cobra"
	"github.com/toulminhq/toulmin/go/pkg/toulmin"
)

// runEvaluate demonstrates the graph with example warrant + defeater rules.
func runEvaluate(cmd *cobra.Command, args []string) error {
	g := toulmin.NewGraph("evaluate")
	warrant := g.Rule(func(ctx toulmin.Context, backing toulmin.Backing) (float64, any) { return 1, nil }).
		With(&demoSpec{Value: "Bohm-Jacopini theorem"})
	g.Except(func(ctx toulmin.Context, backing toulmin.Backing) (float64, any) { return 1, nil }).
		With(&demoSpec{Value: "test files conventionally group multiple test funcs"}).
		Attacks(warrant)
	ctx := toulmin.NewContext()
	verdict, evidence, err := g.Evaluate(ctx)
	if err != nil {
		return err
	}
	enc := json.NewEncoder(os.Stdout)
	enc.SetIndent("", "  ")
	return enc.Encode(map[string]any{"verdict": verdict, "evidence": evidence})
}
