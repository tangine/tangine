//! Port of py `src/toulmin/test_graph.py`.

use std::any::Any;
use std::cell::RefCell;
use std::error::Error as StdError;
use std::rc::Rc;

use toulmin::{
    Context, ErrorKind, EvalOption, Graph, IntoVerdict, MapContext, Spec, Trace, TraceEntry,
};

type BoxError = Box<dyn StdError>;
type Out<V> = Result<(V, Option<Rc<dyn Any>>), BoxError>;

#[derive(Debug)]
#[allow(dead_code)] // the value is read only through Debug (rule id)
struct Tag(String);

impl Tag {
    fn new(v: &str) -> Self {
        Tag(v.to_string())
    }
}

impl Spec for Tag {
    fn spec_name(&self) -> &str {
        "Tag"
    }
    fn validate(&self) -> Result<(), BoxError> {
        Ok(())
    }
}

/// Python `_const(v)`: one call site = one function type. Calls of the same
/// factory in one graph share a type and need `with_spec` (as in Python).
fn konst<V: IntoVerdict + Copy + 'static>(
    v: V,
) -> impl Fn(&dyn Context, &[Rc<dyn Spec>]) -> Out<V> {
    move |_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((v, None))
}

/// A fresh closure literal per call site (Python: a new lambda each time).
macro_rules! k {
    ($v:expr) => {
        move |_: &dyn Context, _: &[Rc<dyn Spec>]| Ok(($v, None))
    };
}

fn ctx() -> Rc<dyn Context> {
    Rc::new(MapContext::new())
}

fn opt(trace: bool) -> EvalOption {
    EvalOption {
        trace,
        ..EvalOption::default()
    }
}

/// Short name as the engine reports it: drop the path up to the last `::`
/// in the part before `#`.
fn short(id: &str) -> String {
    let (base, spec) = match id.find('#') {
        Some(i) => id.split_at(i),
        None => (id, ""),
    };
    let base = match base.rfind("::") {
        Some(i) => &base[i + 2..],
        None => base,
    };
    format!("{base}{spec}")
}

/// Python `math.isclose` default (rel_tol 1e-9, abs_tol 0).
fn isclose(a: f64, b: f64) -> bool {
    (a - b).abs() <= 1e-9 * a.abs().max(b.abs())
}

fn close_abs(a: f64, b: f64) -> bool {
    (a - b).abs() <= 1e-12
}

// ---------------------------------------------------------------- RunTest

// test_graph.py RunTest.test_dispatch_calls_handler_and_skips_handlerless
#[test]
fn test_dispatch_calls_handler_and_skips_handlerless() {
    let g = Graph::new("t");
    let seen = Rc::new(RefCell::new(Vec::new()));
    let s = seen.clone();
    let a = g
        .rule(k!(true))
        .unwrap()
        .run_on(move |node: &TraceEntry, _: &Trace| {
            s.borrow_mut().push(node.verdict);
            Ok(())
        });
    let b = g.rule(k!(true)).unwrap();
    b.attacks_with_force(&a, 0.25).unwrap();
    let res = g.run(&ctx(), None).unwrap();
    assert_eq!(seen.borrow().len(), 1);
    assert!(seen.borrow()[0] > 0.0);
    assert_eq!(res.trace.all().len(), 2);
}

// test_graph.py RunTest.test_handler_exception_wrapped_with_cause
#[test]
fn test_handler_exception_wrapped_with_cause() {
    let g = Graph::new("t");
    g.rule(k!(true))
        .unwrap()
        .run_on(|_: &TraceEntry, _: &Trace| Err("boom".into()));
    let err = g.run(&ctx(), None).unwrap_err();
    assert_eq!(err.kind(), ErrorKind::Handler);
    assert_eq!(err.source().unwrap().to_string(), "boom");
    let msg = err.to_string();
    assert!(msg.contains("boom"), "{msg}");
    assert!(msg.contains("run_on"), "{msg}");
}

// test_graph.py RunTest.test_only_active_node_fires
#[test]
fn test_only_active_node_fires() {
    let g = Graph::new("t");
    let fired = Rc::new(RefCell::new(Vec::new()));
    let w = g.rule(k!(true)).unwrap();
    let c = g.counter(k!(true)).unwrap();
    c.attacks(&w).unwrap();
    let f = fired.clone();
    w.run_on(move |node: &TraceEntry, _: &Trace| {
        f.borrow_mut().push(("w", node.verdict));
        Ok(())
    });
    let f = fired.clone();
    c.run_on(move |node: &TraceEntry, _: &Trace| {
        f.borrow_mut().push(("c", node.verdict));
        Ok(())
    });
    g.run(&ctx(), None).unwrap();
    let names: Vec<&str> = fired.borrow().iter().map(|(n, _)| *n).collect();
    assert_eq!(names, vec!["c"]);
}

// test_graph.py RunTest.test_trace_exposes_verdict_for_other_nodes
#[test]
fn test_trace_exposes_verdict_for_other_nodes() {
    let g = Graph::new("t");
    let branch = Rc::new(RefCell::new(Vec::new()));
    let w = g.rule(k!(true)).unwrap();
    let c = g.counter(k!(true)).unwrap();
    c.attacks(&w).unwrap();
    let w_name = short(&w.id());
    let b = branch.clone();
    c.run_on(move |_: &TraceEntry, t: &Trace| {
        let other = t.all().iter().find(|e| e.name == w_name);
        let hard = matches!(other, Some(e) if e.verdict >= 0.5);
        b.borrow_mut().push(if hard { "hard" } else { "soft" });
        Ok(())
    });
    g.run(&ctx(), None).unwrap();
    assert_eq!(*branch.borrow(), vec!["soft"]);
}

// ---------------------------------------------------------------- RunCycleTest

// test_graph.py RunCycleTest.test_run_raises_on_run_cycle
#[test]
fn test_run_raises_on_run_cycle() {
    fn a_rule(_: &dyn Context, _: &[Rc<dyn Spec>]) -> Out<bool> {
        Ok((true, None))
    }
    let g = Graph::new("cyc");
    g.rule(a_rule).unwrap().run(&g);
    let err = g.run(&ctx(), None).unwrap_err();
    assert_eq!(err.kind(), ErrorKind::RunCycle);
    assert!(err.to_string().contains("run cycle"), "{err}");
}

// ---------------------------------------------------------------- RunDepthTest

// test_graph.py RunDepthTest.test_depth_guard_raises
// Python calls the private `_run_depth(..., run_max_depth + 1)`; here the guard is
// reached through the public API with an acyclic chain of 66 graphs (depth 0..65 > 64).
#[test]
fn test_depth_guard_raises() {
    let graphs: Vec<Graph> = (0..66).map(|i| Graph::new(&format!("deep{i}"))).collect();
    for (i, g) in graphs.iter().enumerate() {
        let r = g.rule(k!(true)).unwrap();
        if i + 1 < graphs.len() {
            r.run(&graphs[i + 1]);
        }
    }
    let err = graphs[0].run(&ctx(), None).unwrap_err();
    assert_eq!(err.kind(), ErrorKind::RunDepth);
    assert!(err.to_string().contains("depth exceeded"), "{err}");
}

// test_graph.py RunDepthTest.test_active_node_runs_sub_graph
#[test]
fn test_active_node_runs_sub_graph() {
    let sub = Graph::new("sub-run");
    sub.rule(k!(true))
        .unwrap()
        .run_on(|_: &TraceEntry, t: &Trace| {
            t.ctx().set("ran", Rc::new(true));
            Ok(())
        });
    let parent = Graph::new("parent-run");
    parent.rule(k!(true)).unwrap().run(&sub);
    let c = ctx();
    parent.run(&c, None).unwrap();
    let ran = c.get("ran").expect("ran set");
    assert_eq!(ran.downcast_ref::<bool>(), Some(&true));
}

// test_graph.py RunDepthTest.test_inactive_node_with_run_graph_skips_sub
#[test]
fn test_inactive_node_with_run_graph_skips_sub() {
    let sub = Graph::new("sub-skip");
    sub.rule(k!(true))
        .unwrap()
        .run_on(|_: &TraceEntry, t: &Trace| {
            t.ctx().set("ran", Rc::new(true));
            Ok(())
        });
    let parent = Graph::new("parent-skip");
    parent.rule(k!(false)).unwrap().run(&sub);
    let c = ctx();
    parent.run(&c, None).unwrap();
    assert!(c.get("ran").is_none());
}

// test_graph.py RunDepthTest.test_sub_run_error_is_wrapped
#[test]
fn test_sub_run_error_is_wrapped() {
    let sub = Graph::new("sub-err");
    sub.rule(k!(true))
        .unwrap()
        .run_on(|_: &TraceEntry, _: &Trace| Err("boom".into()));
    let parent = Graph::new("parent-err");
    parent.rule(k!(true)).unwrap().run(&sub);
    let err = parent.run(&ctx(), None).unwrap_err();
    let msg = err.to_string();
    assert!(msg.starts_with("run \""), "{msg}");
    assert!(msg.contains("sub-err"), "{msg}");
    assert_eq!(err.kind(), ErrorKind::Handler);
}

// ---------------------------------------------------------------- EvaluateInternalTest

// test_graph.py EvaluateInternalTest.test_duplicate_target_and_attackers
#[test]
fn test_duplicate_target_and_attackers() {
    let g = Graph::new("t");
    let w = g.rule(k!(true)).unwrap();
    let c1 = g.counter(k!(true)).unwrap();
    let c2 = g.counter(k!(true)).unwrap();
    c1.attacks(&w).unwrap();
    c2.attacks(&w).unwrap();
    let results = g.evaluate(&ctx(), None).unwrap();
    assert!(results.0.is_finite());
}

// test_graph.py EvaluateInternalTest.test_cycle_raises
#[test]
fn test_cycle_raises() {
    let g = Graph::new("t");
    let a = g.rule(k!(true)).unwrap();
    let b = g.counter(k!(true)).unwrap();
    a.attacks(&b).unwrap();
    b.attacks(&a).unwrap();
    let err = g.evaluate(&ctx(), None).unwrap_err();
    assert_eq!(err.kind(), ErrorKind::Cycle);
}

// ---------------------------------------------------------------- bool compat

// test_graph.py _compat_graph
fn compat_graph<V: IntoVerdict + Copy + 'static>(t: V, f: V) -> Graph {
    // w <- c1 (q 0.7), c2 (q 0.4, inactive), c3 (q 0.3); c1 <- c4 (q 0.9)
    let g = Graph::new("compat");
    let w = g
        .rule(konst(t))
        .unwrap()
        .with_spec(Tag::new("w"))
        .unwrap()
        .qualifier(0.8)
        .unwrap();
    let c1 = g
        .counter(konst(t))
        .unwrap()
        .with_spec(Tag::new("c1"))
        .unwrap()
        .qualifier(0.7)
        .unwrap();
    let c2 = g
        .counter(konst(f))
        .unwrap()
        .with_spec(Tag::new("c2"))
        .unwrap()
        .qualifier(0.4)
        .unwrap();
    let c3 = g
        .counter(konst(t))
        .unwrap()
        .with_spec(Tag::new("c3"))
        .unwrap()
        .qualifier(0.3)
        .unwrap();
    let c4 = g
        .counter(konst(t))
        .unwrap()
        .with_spec(Tag::new("c4"))
        .unwrap()
        .qualifier(0.9)
        .unwrap();
    c1.attacks(&w).unwrap();
    c2.attacks(&w).unwrap();
    c3.attacks(&w).unwrap();
    c4.attacks(&c1).unwrap();
    g
}

// test_graph.py test_bool_compat_equals_legacy_formula
#[test]
fn test_bool_compat_equals_legacy_formula() {
    let vc4 = 2.0 * 0.9 - 1.0;
    let vc1 = 2.0 * (0.7 / (1.0 + (vc4 + 1.0) / 2.0)) - 1.0;
    let vc3 = 2.0 * 0.3 - 1.0;
    let legacy = 2.0 * (0.8 / (1.0 + ((vc1 + 1.0) / 2.0 + 0.0 + (vc3 + 1.0) / 2.0))) - 1.0;
    for trace in [false, true] {
        let o = opt(trace);
        let rb = recorded(&compat_graph(true, false), &ctx(), Some(&o));
        let rf = recorded(&compat_graph(1.0, -1.0), &ctx(), Some(&o));
        assert_eq!(rb.verdict, legacy, "trace={trace}");
        assert_eq!(rf.verdict, legacy, "trace={trace}");
        assert_eq!(rb.applicability, 1.0, "trace={trace}");
    }
}

// test_graph.py test_bool_false_is_not_applicable
#[test]
fn test_bool_false_is_not_applicable() {
    let g = Graph::new("t");
    g.rule(k!(false)).unwrap();
    assert_eq!(g.evaluate(&ctx(), None).unwrap().0, -1.0);
}

// test_graph.py test_int_verdict_is_numeric_not_bool
// Rust has no int verdict; the numeric values 1 and 0 are passed as f64.
#[test]
fn test_int_verdict_is_numeric_not_bool() {
    for v in [1.0, 0.0] {
        let g = Graph::new("t");
        g.rule(konst(v)).unwrap();
        let r = recorded(&g, &ctx(), None);
        assert_eq!(r.verdict, v);
        assert_eq!(r.applicability, (v + 1.) / 2.);
    }
}

// ---------------------------------------------------------------- partial verdict

// test_graph.py test_zero_means_half_applies
#[test]
fn test_zero_means_half_applies() {
    let g = Graph::new("t");
    g.rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((0.0, Some(Rc::new("half") as Rc<dyn Any>))))
        .unwrap();
    let res = recorded(&g, &ctx(), None);

    assert_eq!(res.verdict, 0.0);
    assert_eq!(res.applicability, 0.5);
    let ev = res.evidence.as_ref().unwrap();
    assert_eq!(ev.downcast_ref::<&str>(), Some(&"half"));
}

// test_graph.py test_qualifier_scales_partial_verdict
#[test]
fn test_qualifier_scales_partial_verdict() {
    let g = Graph::new("t");
    g.rule(k!(0.5)).unwrap().qualifier(0.8).unwrap();
    let res = recorded(&g, &ctx(), None);
    assert!(close_abs(res.verdict, 0.2), "{}", res.verdict);
    assert_eq!(res.applicability, 0.75);
}

// test_graph.py test_minus_one_is_inactive_and_lazy
#[test]
fn test_minus_one_is_inactive_and_lazy() {
    let attacked = Rc::new(RefCell::new(Vec::new()));
    let g = Graph::new("t");
    let w = g.rule(k!(-1.0)).unwrap();
    let a = attacked.clone();
    g.counter(move |_: &dyn Context, _: &[Rc<dyn Spec>]| {
        a.borrow_mut().push(true);
        Ok((1.0, None))
    })
    .unwrap()
    .attacks(&w)
    .unwrap();
    assert_eq!(g.evaluate(&ctx(), None).unwrap().0, -1.0);
    assert!(attacked.borrow().is_empty());
}

// test_graph.py test_barely_applies_evaluates_attackers
#[test]
fn test_barely_applies_evaluates_attackers() {
    let attacked = Rc::new(RefCell::new(Vec::new()));
    let g = Graph::new("t");
    let w = g.rule(k!(-0.5)).unwrap();
    let a = attacked.clone();
    g.counter(move |_: &dyn Context, _: &[Rc<dyn Spec>]| {
        a.borrow_mut().push(true);
        Ok((-1.0, None))
    })
    .unwrap()
    .attacks(&w)
    .unwrap();
    let res = recorded(&g, &ctx(), None);

    assert_eq!(res.verdict, -0.5);
    assert_eq!(*attacked.borrow(), vec![true]);
}

// ---------------------------------------------------------------- range / NaN

// test_graph.py test_verdict_out_of_range_is_error
#[test]
fn test_verdict_out_of_range_is_error() {
    let cases = [
        (1.5, "1.5"),
        (-2.0, "-2"),
        (f64::NAN, "NaN"),
        (f64::INFINITY, "+Inf"),
    ];
    for (bad, shown) in cases {
        for mode in ["plain", "trace", "run"] {
            let g = Graph::new("range");
            let w = g.rule(k!(true)).unwrap();
            let c = g
                .counter(move |_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((bad, None)))
                .unwrap();
            c.attacks(&w).unwrap();
            let err = match mode {
                "plain" => g.evaluate(&ctx(), None).unwrap_err(),
                "trace" => g.evaluate(&ctx(), Some(&opt(true))).unwrap_err(),
                _ => g.run(&ctx(), None).unwrap_err(),
            };
            assert_eq!(err.kind(), ErrorKind::Rule);
            assert_eq!(
                err.to_string(),
                format!(
                    "rule \"{}\": rule verdict {shown} out of range [-1, 1]",
                    c.id()
                ),
                "bad={bad} mode={mode}"
            );
        }
    }
}

// test_graph.py test_verdict_bounds_are_inclusive
#[test]
fn test_verdict_bounds_are_inclusive() {
    for v in [-1.0, 1.0] {
        let g = Graph::new("t");
        g.rule(konst(v)).unwrap();
        assert_eq!(g.evaluate(&ctx(), None).unwrap().0, v);
    }
}

// ---------------------------------------------------------------- except gate

// test_graph.py _gate_graph
fn gate_graph(v: f64, as_except: bool, n: usize) -> Graph {
    let g = Graph::new("gate");
    let w = g.rule(k!(true)).unwrap();
    for i in 0..n {
        // one closure literal = the same function, distinguished by spec (as in Python)
        let f = move |_: &dyn Context, _: &[Rc<dyn Spec>]| -> Out<f64> { Ok((v, None)) };
        let r = if as_except { g.except(f) } else { g.counter(f) };
        let tag = ((b'a' + i as u8) as char).to_string();
        r.unwrap().with_spec(Tag(tag)).unwrap().attacks(&w).unwrap();
    }
    g
}

// test_graph.py test_except_gate
#[test]
fn test_except_gate() {
    let cases = [
        (1.0, false, -0.5, 1.0),
        (1.0, true, -1.0, 0.0),
        (0.5, true, 2.0 * 0.25f64.powi(3) - 1.0, 0.25f64.powi(3)),
        (-1.0, true, 1.0, 1.0),
    ];
    for (v, as_except, verdict, applic) in cases {
        for trace in [false, true] {
            let res = recorded(&gate_graph(v, as_except, 3), &ctx(), Some(&opt(trace)));

            assert!(
                close_abs(res.verdict, verdict),
                "v={v} except={as_except} trace={trace}: {}",
                res.verdict
            );
            assert!(
                close_abs(res.applicability, applic),
                "v={v} except={as_except} trace={trace}: {}",
                res.applicability
            );
        }
    }
}

// test_graph.py test_except_gate_and_counter_combine
#[test]
fn test_except_gate_and_counter_combine() {
    let g = Graph::new("t");
    let w = g.rule(k!(true)).unwrap();
    g.counter(k!(1.0)).unwrap().attacks(&w).unwrap();
    g.except(k!(0.0)).unwrap().attacks(&w).unwrap();
    let res = recorded(&g, &ctx(), None);
    assert_eq!(res.applicability, 0.5);
    assert_eq!(res.verdict, -0.5);
}

// ---------------------------------------------------------------- force

// test_graph.py test_attack_force
#[test]
fn test_attack_force() {
    let cases = [
        (false, 0.0, 1.0),
        (false, 0.5, 1.0 / 3.0),
        (false, 1.0, 0.0),
        (true, 0.0, 1.0),
        (true, 0.5, 0.0),
        (true, 0.25, 0.5),
    ];
    for (as_except, force, verdict) in cases {
        for trace in [false, true] {
            let g = Graph::new("force");
            let w = g.rule(k!(true)).unwrap();
            let a = if as_except {
                g.except(k!(true)).unwrap()
            } else {
                g.counter(k!(true)).unwrap()
            };
            a.attacks_with_force(&w, force).unwrap();
            let res = recorded(&g, &ctx(), Some(&opt(trace)));
            assert!(
                close_abs(res.verdict, verdict),
                "except={as_except} force={force} trace={trace}: {}",
                res.verdict
            );
        }
    }
}

// ---------------------------------------------------------------- qualifier NaN

// test_graph.py test_qualifier_rejects_nan
#[test]
fn test_qualifier_rejects_nan() {
    let g = Graph::new("t");
    let r = g.rule(k!(true)).unwrap();
    // Rule has no Debug, so unwrap_err is not available
    let Err(err) = r.clone().qualifier(f64::NAN) else {
        panic!("qualifier(NaN) must fail");
    };
    assert_eq!(err.kind(), ErrorKind::InvalidArg);
    assert!(
        err.to_string()
            .contains("qualifier must be between 0.0 and 1.0"),
        "{err}"
    );
    // qualifier stays 1.0: an unattacked true rule keeps verdict 1
    let res = recorded(&g, &ctx(), None);
    assert_eq!(res.verdict, 1.0);
}

// ---------------------------------------------------------------- trace rule_verdict

// test_graph.py test_rule_verdict_in_run_and_evaluate_trace
#[test]
fn test_rule_verdict_in_run_and_evaluate_trace() {
    let fired = Rc::new(RefCell::new(Vec::new()));
    let g = Graph::new("rv");
    let w = g.rule(k!(0.8)).unwrap();
    let f = fired.clone();
    let w = w.run_on(move |node: &TraceEntry, _: &Trace| {
        f.borrow_mut().push(("w", node.rule_verdict));
        Ok(())
    });
    g.counter(k!(-1.0)).unwrap().attacks(&w).unwrap();

    let want = |role: &str| match role {
        "rule" => 0.8,
        "counter" => -1.0,
        other => panic!("unexpected role {other}"),
    };

    let rr = g.run(&ctx(), None).unwrap();
    assert_eq!(*fired.borrow(), vec![("w", 0.8)]);
    for e in rr.trace.all() {
        assert_eq!(e.rule_verdict, want(&e.role));
        assert_eq!(e.activated, e.rule_verdict > -1.0);
    }

    let res = recorded(&g, &ctx(), Some(&opt(true)));
    let mut roles: Vec<&str> = Vec::new();
    for e in &res.trace {
        assert_eq!(e.rule_verdict, want(&e.role));
        roles.push(&e.role);
    }
    roles.sort();
    assert_eq!(roles, vec!["counter", "rule"]);
}

// test_graph.py test_trace_entry_rule_verdict_default
#[test]
fn test_trace_entry_rule_verdict_default() {
    let e = TraceEntry::default();
    assert_eq!(e.rule_verdict, -1.0);
    assert!(!e.activated);
}

// ---------------------------------------------------------------- evaluation paths

// test_graph.py test_shared_attacker_is_cached
#[test]
fn test_shared_attacker_is_cached() {
    for trace in [false, true] {
        let calls = Rc::new(RefCell::new(0));
        let g = Graph::new("t");
        let w = g.rule(k!(true)).unwrap();
        let r1 = g
            .counter(konst(true))
            .unwrap()
            .with_spec(Tag::new("r1"))
            .unwrap();
        let r2 = g
            .counter(konst(true))
            .unwrap()
            .with_spec(Tag::new("r2"))
            .unwrap();
        let c = calls.clone();
        let d = g
            .counter(move |_: &dyn Context, _: &[Rc<dyn Spec>]| {
                *c.borrow_mut() += 1;
                Ok((0.0, None))
            })
            .unwrap();
        r1.attacks(&w).unwrap();
        r2.attacks(&w).unwrap();
        d.attacks(&r1).unwrap();
        d.attacks(&r2).unwrap();
        let res = recorded(&g, &ctx(), Some(&opt(trace)));
        assert_eq!(*calls.borrow(), 1, "trace={trace}");
        assert!(
            isclose(res.verdict, 2.0 * 3.0 / 7.0 - 1.0),
            "{}",
            res.verdict
        );
        if trace {
            assert_eq!(res.trace.len(), 4);
        }
    }
}

// test_graph.py test_shared_inactive_attacker_runs_once
#[test]
fn test_shared_inactive_attacker_runs_once() {
    for trace in [false, true] {
        let calls = Rc::new(RefCell::new(0));
        let g = Graph::new("t");
        let w = g.rule(k!(true)).unwrap();
        let r1 = g
            .counter(konst(true))
            .unwrap()
            .with_spec(Tag::new("r1"))
            .unwrap();
        let r2 = g
            .counter(konst(true))
            .unwrap()
            .with_spec(Tag::new("r2"))
            .unwrap();
        let c = calls.clone();
        let d = g
            .except(move |_: &dyn Context, _: &[Rc<dyn Spec>]| {
                *c.borrow_mut() += 1;
                Ok((-1.0, None))
            })
            .unwrap();
        r1.attacks(&w).unwrap();
        r2.attacks(&w).unwrap();
        d.attacks(&r1).unwrap();
        d.attacks(&r2).unwrap();
        let res = recorded(&g, &ctx(), Some(&opt(trace)));
        assert_eq!(*calls.borrow(), 1, "trace={trace}");
        assert!(
            isclose(res.verdict, 2.0 * (1.0 / 3.0) - 1.0),
            "{}",
            res.verdict
        );
    }
}

// test_graph.py test_foreign_attacker_is_not_applicable
// Python lets a foreign graph's edge be copied in and ignores it; Rust (like C)
// rejects a cross-graph attack up front with InvalidArg, so the target stays unattacked.
#[test]
fn test_foreign_attacker_is_not_applicable() {
    for trace in [false, true] {
        let g = Graph::new("t");
        let other = Graph::new("other");
        let w = g.rule(k!(true)).unwrap();
        let err = other.counter(k!(true)).unwrap().attacks(&w).unwrap_err();
        assert_eq!(err.kind(), ErrorKind::InvalidArg);
        assert_eq!(
            err.to_string(),
            "toulmin: attacks target belongs to a different graph"
        );
        let res = recorded(&g, &ctx(), Some(&opt(trace)));
        assert_eq!(res.verdict, 1.0);
        assert_eq!(res.applicability, 1.0);
    }
}

// test_graph.py test_error_stops_remaining_attackers
#[test]
fn test_error_stops_remaining_attackers() {
    for trace in [false, true] {
        let seen = Rc::new(RefCell::new(0));
        let g = Graph::new("t");
        let w = g.rule(k!(true)).unwrap();
        let boom = g
            .counter(|_: &dyn Context, _: &[Rc<dyn Spec>]| -> Out<bool> { Err("boom".into()) })
            .unwrap();
        boom.attacks(&w).unwrap();
        let s = seen.clone();
        g.counter(move |_: &dyn Context, _: &[Rc<dyn Spec>]| {
            *s.borrow_mut() += 1;
            Ok((true, None))
        })
        .unwrap()
        .attacks(&w)
        .unwrap();
        let err = g.evaluate(&ctx(), Some(&opt(trace))).unwrap_err();
        assert_eq!(err.kind(), ErrorKind::Rule);
        assert_eq!(err.to_string(), format!("rule \"{}\": boom", boom.id()));
        assert_eq!(*seen.borrow(), 0, "trace={trace}");
    }
}

// test_graph.py test_run_full_pass_surfaces_error_in_unreached_node
#[test]
fn test_run_full_pass_surfaces_error_in_unreached_node() {
    let g = Graph::new("t");
    let w = g.rule(k!(false)).unwrap();
    g.counter(k!(2.0)).unwrap().attacks(&w).unwrap();
    assert_eq!(g.evaluate(&ctx(), None).unwrap().0, -1.0);
    let err = g.run(&ctx(), None).unwrap_err();
    assert_eq!(err.kind(), ErrorKind::Rule);
    assert!(
        err.to_string()
            .contains("rule verdict 2 out of range [-1, 1]"),
        "{err}"
    );
}

// Verify that the trace and applicability snapshot describes the returned claim.
fn recorded(
    g: &toulmin::Graph,
    ctx: &std::rc::Rc<dyn toulmin::Context>,
    opt: Option<&toulmin::EvalOption>,
) -> toulmin::EvalResult {
    type Map = std::collections::HashMap<String, std::rc::Rc<dyn std::any::Any>>;
    let (v, ev) = g.evaluate(ctx, opt).unwrap();
    let index = ctx.get("judgments").unwrap().downcast::<Map>().unwrap();
    let record = index
        .values()
        .next()
        .unwrap()
        .downcast_ref::<Map>()
        .unwrap();
    let rows = record["results"]
        .downcast_ref::<Vec<toulmin::EvalResult>>()
        .unwrap();
    assert_eq!(rows.len(), 1);
    assert_eq!(rows[0].verdict, v);
    assert_eq!(rows[0].evidence.is_some(), ev.is_some());
    rows[0].clone()
}
