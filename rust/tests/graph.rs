//! Port of py/tests/test_graph.py.
//!
//! `Graph::rules` / `Graph::defeats` are not public in Rust, so rule counts are read from
//! the Run trace (one entry per registered rule) and edge rewiring is checked by behaviour.

use std::any::Any;
use std::error::Error as StdError;
use std::rc::Rc;

use tangine::{Context, ErrorKind, Graph, MapContext, Spec};

#[derive(Debug)]
struct TestSpec {
    #[allow(dead_code)]
    value: String,
}

impl Spec for TestSpec {
    fn spec_name(&self) -> &str {
        "TestSpec"
    }
    fn validate(&self) -> Result<(), Box<dyn StdError>> {
        Ok(())
    }
}

fn spec(v: &str) -> TestSpec {
    TestSpec {
        value: v.to_string(),
    }
}

fn ctx() -> Rc<dyn Context> {
    Rc::new(MapContext::new())
}

type Out = Result<(bool, Option<Rc<dyn Any>>), Box<dyn StdError>>;

fn yes(_: &dyn Context, _: &[Rc<dyn Spec>]) -> Out {
    Ok((true, None))
}

// test_graph.py::test_register_rule_counter_except
#[test]
fn test_register_rule_counter_except() {
    let g = Graph::new("test");
    let a = g
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap();
    let b = g
        .counter(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap();
    let c = g
        .except(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap();
    b.attacks_with_force(&a, 0.25).unwrap();
    c.attacks_with_force(&a, 0.25).unwrap();
    let rr = g.run(&ctx(), None).unwrap();
    assert_eq!(rr.trace.all().len(), 3);
}

// test_graph.py::test_duplicate_registration
#[test]
fn test_duplicate_registration() {
    let g = Graph::new("test");
    g.rule(yes).unwrap();
    g.rule(yes).unwrap();
    let err = g.evaluate(&ctx(), None).unwrap_err();
    assert_eq!(err.kind(), ErrorKind::Duplicate);
    assert!(err.to_string().contains("duplicate"), "{err}");
}

// test_graph.py::test_with_spec_updates_defeat_edges
#[test]
fn test_with_spec_updates_defeat_edges() {
    let g = Graph::new("test");
    let r1 = g
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap();
    let r2 = g
        .counter(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap();
    r2.attacks(&r1).unwrap();
    let r1 = r1.with_spec(spec("admin")).unwrap();
    // Python checks `"#" in g.defeats[0].to`; edges are index-based here, so check the
    // renamed id and that the edge still applies to the renamed rule.
    assert!(r1.id().contains('#'), "{}", r1.id());
    let results = g.evaluate_trace(ctx().as_ref(), None).unwrap();

    assert!(results.2[0].name.contains('#'), "{}", results.2[0].name);
    assert_eq!(results.0, 0.0);
}

// test_graph.py::test_same_func_different_spec
#[test]
fn test_same_func_different_spec() {
    let g = Graph::new("test");
    let a = g.rule(yes).unwrap().with_spec(spec("admin")).unwrap();
    let b = g.rule(yes).unwrap().with_spec(spec("editor")).unwrap();
    b.attacks_with_force(&a, 0.25).unwrap();
    let rr = g.run(&ctx(), None).unwrap();
    assert_eq!(rr.trace.all().len(), 2);
    assert_ne!(a.id(), b.id());
    assert_ne!(rr.trace.all()[0].name, rr.trace.all()[1].name);
}

// test_graph.py::test_qualifier_validates_range
#[test]
fn test_qualifier_validates_range() {
    let g = Graph::new("test");
    let err = g
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap()
        .qualifier(1.5)
        .err()
        .expect("qualifier 1.5 must fail");
    assert_eq!(err.kind(), ErrorKind::InvalidArg);
    assert!(err.to_string().contains("qualifier"), "{err}");
    let err = g
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap()
        .qualifier(-0.1)
        .err()
        .expect("qualifier -0.1 must fail");
    assert_eq!(err.kind(), ErrorKind::InvalidArg);
    assert!(err.to_string().contains("qualifier"), "{err}");
}
