//! Port of py `src/tangine/test_rule.py`, `test_attack_force.py`,
//! `test_to_verdict.py`, `test_detect_run_cycle.py`, `test_format_float.py`.
//!
//! `attack_force`, `to_verdict`, `format_float` and `detect_run_cycle` are private in
//! Rust, so they are tested through `Rule::attacks_with_force`, rule verdicts and
//! `Graph::run`.

use std::any::Any;
use std::cell::RefCell;
use std::error::Error as StdError;
use std::rc::Rc;

use tangine::{Context, Error, ErrorKind, Graph, MapContext, Spec, Trace, TraceEntry};

type BoxError = Box<dyn StdError>;
type Out<V> = Result<(V, Option<Rc<dyn Any>>), BoxError>;

#[derive(Debug)]
#[allow(dead_code)] // the value is read only through Debug (rule id)
struct Tag(String);

impl Spec for Tag {
    fn spec_name(&self) -> &str {
        "Tag"
    }
    fn validate(&self) -> Result<(), BoxError> {
        Ok(())
    }
}

/// A fresh closure literal per call site (Python: a new lambda each time).
macro_rules! k {
    ($v:expr) => {
        move |_: &dyn Context, _: &[Rc<dyn Spec>]| Ok(($v, None))
    };
}

fn r_fn(_: &dyn Context, _: &[Rc<dyn Spec>]) -> Out<bool> {
    Ok((true, None))
}

fn active(_: &dyn Context, _: &[Rc<dyn Spec>]) -> Out<bool> {
    Ok((true, None))
}

fn ctx() -> Rc<dyn Context> {
    Rc::new(MapContext::new())
}

/// Python `math.isclose` default (rel_tol 1e-9, abs_tol 0).
fn isclose(a: f64, b: f64) -> bool {
    (a - b).abs() <= 1e-9 * a.abs().max(b.abs())
}

/// Error message of a rule whose own verdict is `v` (counter attacking a true warrant).
fn verdict_error(v: f64) -> (String, Error) {
    let g = Graph::new("range");
    let w = g.rule(k!(true)).unwrap();
    let c = g
        .counter(move |_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((v, None)))
        .unwrap();
    c.attacks(&w).unwrap();
    (c.id(), g.evaluate(&ctx(), None).unwrap_err())
}

/// rule_verdict of a single rule whose function returns `v`, read from the Run trace.
fn rule_verdict_of(f: impl Fn(&Graph)) -> f64 {
    let g = Graph::new("v");
    f(&g);
    let rr = g.run(&ctx(), None).unwrap();
    rr.trace.all()[0].rule_verdict
}

// ================================================================ test_rule.py

// test_rule.py RuleRunTest.test_run_sets_sub_graph_and_returns_self
#[test]
fn test_run_sets_sub_graph_and_returns_self() {
    let sub = Graph::new("sub");
    sub.rule(r_fn).unwrap().run_on(|_: &TraceEntry, t: &Trace| {
        t.ctx().set("sub_ran", Rc::new(true));
        Ok(())
    });
    let parent = Graph::new("parent");
    let rule = parent.rule(r_fn).unwrap();
    let id = rule.id();
    let returned = rule.run(&sub);
    assert_eq!(returned.id(), id);
    // the sub-graph is attached: running the parent runs it
    let c = ctx();
    parent.run(&c, None).unwrap();
    assert!(c.get("sub_ran").is_some());
}

// test_rule.py RuleRunOnTest.test_run_on_sets_handler_and_returns_self
#[test]
fn test_run_on_sets_handler_and_returns_self() {
    let g = Graph::new("g");
    let rule = g.rule(r_fn).unwrap();
    let id = rule.id();
    let calls = Rc::new(RefCell::new(0));
    let c = calls.clone();
    let returned = rule.run_on(move |_: &TraceEntry, _: &Trace| {
        *c.borrow_mut() += 1;
        Ok(())
    });
    assert_eq!(returned.id(), id);
    g.run(&ctx(), None).unwrap();
    assert_eq!(*calls.borrow(), 1);
}

// test_rule.py test_attack_force_default_is_one
#[test]
fn test_attack_force_default_is_one() {
    let g = Graph::new("t");
    let w = g.rule(k!(true)).unwrap();
    let c = g.counter(k!(true)).unwrap();
    c.attacks(&w).unwrap();
    // force 1: S = 1 -> raw 1/2 -> verdict 0
    assert_eq!(g.evaluate(&ctx(), None).unwrap().0, 0.0);
}

// test_rule.py test_attack_force_rejects_invalid
#[test]
fn test_attack_force_rejects_invalid() {
    for bad in [-0.1, 1.1, f64::NAN, f64::INFINITY] {
        let g = Graph::new("t");
        let w = g.rule(k!(true)).unwrap();
        let c = g.counter(k!(true)).unwrap();
        let err = c.attacks_with_force(&w, bad).unwrap_err();
        assert_eq!(err.kind(), ErrorKind::InvalidArg);
        assert!(
            err.to_string()
                .contains("force must be between 0.0 and 1.0"),
            "{err}"
        );
        c.attacks_with_force(&w, 0.0).unwrap(); // no edge was added: w is unattacked
        assert_eq!(g.evaluate(&ctx(), None).unwrap().0, 1.0, "bad={bad}");
    }
}

// test_rule.py test_attack_force_survives_with_spec_rename
#[test]
fn test_attack_force_survives_with_spec_rename() {
    let g = Graph::new("t");
    let w = g.rule(k!(true)).unwrap();
    let c = g.counter(k!(true)).unwrap();
    c.attacks_with_force(&w, 0.5).unwrap();
    c.with_spec(Tag("x".to_string())).unwrap();
    let v = g.evaluate(&ctx(), None).unwrap().0;
    assert!(isclose(v, 1.0 / 3.0), "{v}");
}

// ================================================================ test_attack_force.py

// test_attack_force.py test_attack_force_valid
#[test]
fn test_attack_force_valid() {
    for f in [0.0, 0.3, 1.0] {
        let g = Graph::new("t");
        let w = g.rule(k!(true)).unwrap();
        let c = g.counter(k!(true)).unwrap();
        assert!(c.attacks_with_force(&w, f).is_ok(), "f={f}");
    }
}

// test_attack_force.py test_attack_force_invalid
#[test]
fn test_attack_force_invalid() {
    for f in [-0.01, 1.01, f64::NAN, f64::NEG_INFINITY] {
        let g = Graph::new("t");
        let w = g.rule(k!(true)).unwrap();
        let c = g.counter(k!(true)).unwrap();
        let err = c.attacks_with_force(&w, f).unwrap_err();
        assert_eq!(err.kind(), ErrorKind::InvalidArg);
        assert_eq!(
            err.to_string(),
            "tangine: force must be between 0.0 and 1.0",
            "f={f}"
        );
    }
}

// ================================================================ test_to_verdict.py

// test_to_verdict.py test_to_verdict_bool_before_int
// Rust has no int verdict; 0 is passed as f64.
#[test]
fn test_to_verdict_bool_before_int() {
    assert_eq!(
        rule_verdict_of(|g| {
            g.rule(k!(true)).unwrap();
        }),
        1.0
    );
    assert_eq!(
        rule_verdict_of(|g| {
            g.rule(k!(false)).unwrap();
        }),
        -1.0
    );
    assert_eq!(
        rule_verdict_of(|g| {
            g.rule(k!(0.0)).unwrap();
        }),
        0.0
    );
}

// test_to_verdict.py test_to_verdict_in_range
#[test]
fn test_to_verdict_in_range() {
    for v in [-1.0, -0.25, 0.0, 0.5, 1.0] {
        let got = rule_verdict_of(|g| {
            g.rule(move |_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((v, None)))
                .unwrap();
        });
        assert_eq!(got, v);
    }
}

// test_to_verdict.py test_to_verdict_out_of_range
#[test]
fn test_to_verdict_out_of_range() {
    let cases = [
        (1.0000001, "rule verdict 1.0000001 out of range [-1, 1]"),
        (-3.0, "rule verdict -3 out of range [-1, 1]"),
        (f64::NAN, "rule verdict NaN out of range [-1, 1]"),
    ];
    for (v, msg) in cases {
        let (id, err) = verdict_error(v);
        assert_eq!(err.kind(), ErrorKind::Rule);
        assert_eq!(err.to_string(), format!("rule \"{id}\": {msg}"));
    }
}

// ================================================================ test_detect_run_cycle.py

// test_detect_run_cycle.py DetectRunCycleTest.test_single_graph_no_run_edges_is_acyclic
#[test]
fn test_single_graph_no_run_edges_is_acyclic() {
    let g = Graph::new("solo");
    g.rule(active).unwrap();
    assert!(g.run(&ctx(), None).is_ok());
}

// test_detect_run_cycle.py DetectRunCycleTest.test_linear_chain_is_acyclic
#[test]
fn test_linear_chain_is_acyclic() {
    fn child_rule(_: &dyn Context, _: &[Rc<dyn Spec>]) -> Out<bool> {
        Ok((true, None))
    }
    let sub = Graph::new("child");
    sub.rule(child_rule).unwrap();
    let root = Graph::new("root");
    root.rule(active).unwrap().run(&sub);
    assert!(root.run(&ctx(), None).is_ok());
}

// test_detect_run_cycle.py DetectRunCycleTest.test_direct_cycle_detected
#[test]
fn test_direct_cycle_detected() {
    fn a_rule(_: &dyn Context, _: &[Rc<dyn Spec>]) -> Out<bool> {
        Ok((true, None))
    }
    fn b_rule(_: &dyn Context, _: &[Rc<dyn Spec>]) -> Out<bool> {
        Ok((true, None))
    }
    let a = Graph::new("A");
    let b = Graph::new("B");
    a.rule(a_rule).unwrap().run(&b);
    b.rule(b_rule).unwrap().run(&a);
    let err = a.run(&ctx(), None).unwrap_err();
    assert_eq!(err.kind(), ErrorKind::RunCycle);
    let msg = err.to_string();
    assert!(msg.contains("run cycle"), "{msg}");
    assert!(msg.contains("\"A\""), "{msg}");
}

// test_detect_run_cycle.py DetectRunCycleTest.test_cycle_propagated_from_nested_dfs
#[test]
fn test_cycle_propagated_from_nested_dfs() {
    fn root_rule(_: &dyn Context, _: &[Rc<dyn Spec>]) -> Out<bool> {
        Ok((true, None))
    }
    fn mid_rule_a(_: &dyn Context, _: &[Rc<dyn Spec>]) -> Out<bool> {
        Ok((true, None))
    }
    let mid = Graph::new("mid");
    mid.rule(mid_rule_a).unwrap().run(&mid); // self-cycle
    let root = Graph::new("root2");
    root.rule(root_rule).unwrap().run(&mid);
    let err = root.run(&ctx(), None).unwrap_err();
    assert_eq!(err.kind(), ErrorKind::RunCycle);
    assert!(err.to_string().contains("\"mid\""), "{err}");
}

// test_detect_run_cycle.py DetectRunCycleTest.test_diamond_dag_is_acyclic
#[test]
fn test_diamond_dag_is_acyclic() {
    fn left_rule(_: &dyn Context, _: &[Rc<dyn Spec>]) -> Out<bool> {
        Ok((true, None))
    }
    fn right_rule(_: &dyn Context, _: &[Rc<dyn Spec>]) -> Out<bool> {
        Ok((true, None))
    }
    fn shared_rule(_: &dyn Context, _: &[Rc<dyn Spec>]) -> Out<bool> {
        Ok((true, None))
    }
    let shared = Graph::new("shared");
    shared.rule(shared_rule).unwrap();
    let root = Graph::new("root3");
    let a = root.rule(left_rule).unwrap().run(&shared);
    let b = root.rule(right_rule).unwrap().run(&shared);
    b.attacks_with_force(&a, 0.25).unwrap();
    assert!(root.run(&ctx(), None).is_ok());
}

// ================================================================ test_format_float.py

// test_format_float.py test_format_float
// format_float is private; checked through the out-of-range verdict message.
// The in-range case 0.0 -> "0" cannot reach that message and is not checked.
#[test]
fn test_format_float() {
    let cases = [
        (f64::NAN, "NaN"),
        (f64::INFINITY, "+Inf"),
        (f64::NEG_INFINITY, "-Inf"),
        (2.0, "2"),
        (-2.0, "-2"),
        (1.5, "1.5"),
        (1e21, "1e+21"),
    ];
    for (v, want) in cases {
        let (id, err) = verdict_error(v);
        assert_eq!(
            err.to_string(),
            format!("rule \"{id}\": rule verdict {want} out of range [-1, 1]")
        );
    }
}
