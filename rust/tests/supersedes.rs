//! Port of py/tests/test_supersedes.py.
//!
//! Supersede: the superseder excludes its target only while its applicability a_eff > 0.
//! Exception gates count, counters do not.
//!
//! Skipped: test_strict_superseder_ignores_exception_gate (needs internals: forcing
//! `Strength::Strict` on a registered rule is not possible from the public API).

use std::any::Any;
use std::error::Error as StdError;
use std::rc::Rc;

use toulmin::{Context, ErrorKind, EvalOption, Graph, MapContext, Rule, Spec};

type Out = Result<(bool, Option<Rc<dyn Any>>), Box<dyn StdError>>;

fn general_discount(_: &dyn Context, _: &[Rc<dyn Spec>]) -> Out {
    Ok((true, None))
}

fn vip_discount(_: &dyn Context, _: &[Rc<dyn Spec>]) -> Out {
    Ok((true, None))
}

fn suspended_vip(_: &dyn Context, _: &[Rc<dyn Spec>]) -> Out {
    Ok((true, None))
}

fn vip_disputed(_: &dyn Context, _: &[Rc<dyn Spec>]) -> Out {
    Ok((true, None))
}

fn x_fn(_: &dyn Context, _: &[Rc<dyn Spec>]) -> Out {
    Ok((true, None))
}

fn y_fn(_: &dyn Context, _: &[Rc<dyn Spec>]) -> Out {
    Ok((true, None))
}

fn z_fn(_: &dyn Context, _: &[Rc<dyn Spec>]) -> Out {
    Ok((true, None))
}

fn ctx() -> Rc<dyn Context> {
    Rc::new(MapContext::new())
}

/// Short name as the engine reports it: strip the path up to the last `::` before `#`.
fn short_name(full: &str) -> String {
    let (base, spec) = match full.find('#') {
        Some(i) => full.split_at(i),
        None => (full, ""),
    };
    let base = match base.rfind("::") {
        Some(i) => &base[i + 2..],
        None => base,
    };
    format!("{base}{spec}")
}

fn vip_graph(wire: impl Fn(&Graph, &Rule)) -> (Graph, String, String) {
    let g = Graph::new("vip");
    let general = g.rule(general_discount).unwrap();
    let vip = g.rule(vip_discount).unwrap();
    vip.supersedes(&general).unwrap();
    general.attacks_with_force(&vip, 0.0).unwrap();
    wire(&g, &vip);
    let gn = short_name(&general.id());
    let vn = short_name(&vip.id());
    (g, gn, vn)
}

fn check_vip_supersede(
    wire: impl Fn(&Graph, &Rule),
    vip_verdict: f64,
    vip_a_eff: f64,
    want_excluded: bool,
) {
    let (g, gn, vn) = vip_graph(wire);
    let rr = g.run(&ctx(), None).unwrap();
    let ge = rr.trace.get(&gn).expect("general entry");
    let ve = rr.trace.get(&vn).expect("vip entry");
    assert_eq!(ge.excluded, want_excluded);
    assert_eq!(ge.verdict, 1.0); // report only
    assert!(!ve.excluded);
    assert!(ve.activated);
    assert_eq!(ve.verdict, vip_verdict);
    let vr = rr
        .results
        .iter()
        .find(|r| r.name == vn)
        .expect("vip result");
    assert_eq!(vr.applicability, vip_a_eff);

    let opt = EvalOption {
        trace: true,
        ..EvalOption::default()
    };
    let traced = g.evaluate_trace(ctx().as_ref(), Some(&opt)).unwrap();
    let gt = traced
        .2
        .iter()
        .find(|t| t.name == gn)
        .expect("general trace");
    assert_eq!(gt.excluded, want_excluded);
}

// test_supersedes.py::test_vip_supersede[no exception]
#[test]
fn test_vip_supersede_no_exception() {
    check_vip_supersede(|_, _| {}, 1.0, 1.0, true);
}

// test_supersedes.py::test_vip_supersede[exception fully gates]
#[test]
fn test_vip_supersede_exception_fully_gates() {
    check_vip_supersede(
        |g, vip| g.except(suspended_vip).unwrap().attacks(vip).unwrap(),
        -1.0,
        0.0,
        false,
    );
}

// test_supersedes.py::test_vip_supersede[exception force 0.5]
#[test]
fn test_vip_supersede_exception_force_0_5() {
    check_vip_supersede(
        |g, vip| {
            g.except(suspended_vip)
                .unwrap()
                .attacks_with_force(vip, 0.5)
                .unwrap()
        },
        0.0,
        0.5,
        true,
    );
}

// test_supersedes.py::test_vip_supersede[counter keeps priority]
#[test]
fn test_vip_supersede_counter_keeps_priority() {
    check_vip_supersede(
        |g, vip| g.counter(vip_disputed).unwrap().attacks(vip).unwrap(),
        0.0,
        1.0,
        true,
    );
}

fn chain(gate_x: bool) -> Vec<bool> {
    let g = Graph::new("chain");
    let z = g.rule(z_fn).unwrap();
    let y = g.rule(y_fn).unwrap();
    let x = g.rule(x_fn).unwrap();
    x.supersedes(&y).unwrap();
    y.supersedes(&z).unwrap();
    if gate_x {
        g.except(suspended_vip).unwrap().attacks(&x).unwrap();
    }
    x.attacks(&y).unwrap();
    y.attacks(&z).unwrap();
    let tr = g.run(&ctx(), None).unwrap().trace;
    [&x, &y, &z]
        .iter()
        .map(|r| tr.get(&short_name(&r.id())).expect("entry").excluded)
        .collect()
}

// test_supersedes.py::test_excluded_superseder_still_excludes
#[test]
fn test_excluded_superseder_still_excludes() {
    assert_eq!(chain(false), vec![false, true, true]);
}

// test_supersedes.py::test_gated_superseder_loses_only_its_own_exclusion
#[test]
fn test_gated_superseder_loses_only_its_own_exclusion() {
    assert_eq!(chain(true), vec![false, false, true]);
}

// test_supersedes.py::test_supersede_cycle_rejected
#[test]
fn test_supersede_cycle_rejected() {
    let g = Graph::new("cycle");
    let a = g.rule(x_fn).unwrap();
    let b = g.rule(y_fn).unwrap();
    a.supersedes(&b).unwrap();
    b.supersedes(&a).unwrap();
    let err = g.evaluate(&ctx(), None).unwrap_err();
    assert_eq!(err.kind(), ErrorKind::Cycle);
    assert!(
        err.to_string().contains("supersede cycle detected"),
        "{err}"
    );
}

#[derive(Debug)]
struct S;

impl Spec for S {
    fn spec_name(&self) -> &str {
        "s"
    }
    fn validate(&self) -> Result<(), Box<dyn StdError>> {
        Ok(())
    }
}

// test_supersedes.py::test_with_spec_rewrites_supersede_edges
#[test]
fn test_with_spec_rewrites_supersede_edges() {
    let g = Graph::new("with");
    let general = g.rule(general_discount).unwrap();
    let vip = g.rule(vip_discount).unwrap();
    vip.supersedes(&general).unwrap();
    general.attacks_with_force(&vip, 0.0).unwrap();
    let vip = vip.with_spec(S).unwrap();
    let general = general.with_spec(S).unwrap();
    // Python inspects g.supersedes (not public here); edges are index-based, so check
    // the renamed ids and that the exclusion still follows the renamed rules.
    assert!(vip.id().contains('#'));
    assert!(general.id().contains('#'));
    let tr = g.run(&ctx(), None).unwrap().trace;
    assert!(
        tr.get(&short_name(&general.id()))
            .expect("general")
            .excluded
    );
    assert!(!tr.get(&short_name(&vip.id())).expect("vip").excluded);
}
