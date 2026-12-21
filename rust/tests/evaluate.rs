//! Port of py/tests/test_evaluate.py.
//!
//! Skipped: test_none_ctx (Rust `evaluate` takes `&Rc<dyn Context>`; a null ctx cannot be passed).

use std::any::Any;
use std::error::Error as StdError;
use std::rc::Rc;

use tangine::{Context, ErrorKind, Graph, MapContext, Spec};

fn ctx() -> Rc<dyn Context> {
    Rc::new(MapContext::new())
}

// test_evaluate.py::test_single_warrant
#[test]
fn test_single_warrant() {
    let g = Graph::new("test");
    g.rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap();
    let results = g.evaluate(&ctx(), None).unwrap();

    assert_eq!(results.0, 1.0);
}

// test_evaluate.py::test_warrant_counter
#[test]
fn test_warrant_counter() {
    let g = Graph::new("test");
    let w = g
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap();
    let r = g
        .counter(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap();
    r.attacks(&w).unwrap();
    let results = g.evaluate(&ctx(), None).unwrap();
    assert_eq!(results.0, 0.0);
}

// test_evaluate.py::test_compensation_chain
#[test]
fn test_compensation_chain() {
    let g = Graph::new("test");
    let w = g
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap();
    let r = g
        .counter(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap();
    let d = g
        .except(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap();
    r.attacks(&w).unwrap();
    d.attacks(&r).unwrap();
    let results = g.evaluate(&ctx(), None).unwrap();
    // except gates the counter to -1 -> full compensation, warrant = 1.0
    assert_eq!(results.0, 1.0);
}

// test_evaluate.py::test_diamond_dag
#[test]
fn test_diamond_dag() {
    let g = Graph::new("test");
    let w = g
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap();
    let r1 = g
        .counter(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap();
    let r2 = g
        .counter(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap();
    let d = g
        .except(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap();
    r1.attacks(&w).unwrap();
    r2.attacks(&w).unwrap();
    d.attacks(&r1).unwrap();
    d.attacks(&r2).unwrap();
    let results = g.evaluate(&ctx(), None).unwrap();
    // the defeater gates both counters to -1 -> warrant stays 1.0
    assert_eq!(results.0, 1.0);
}

// test_evaluate.py::test_inactive_rule
#[test]
fn test_inactive_rule() {
    let g = Graph::new("test");
    g.rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((false, None)))
        .unwrap();
    let results = g.evaluate(&ctx(), None).unwrap();
    assert_eq!(results.0, -1.0);
}

// test_evaluate.py::test_cycle_detection
#[test]
fn test_cycle_detection() {
    let g = Graph::new("test");
    let a = g
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap();
    let b = g
        .counter(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap();
    a.attacks(&b).unwrap();
    b.attacks(&a).unwrap();
    let err = g.evaluate(&ctx(), None).unwrap_err();
    assert_eq!(err.kind(), ErrorKind::Cycle);
    assert!(err.to_string().contains("cycle"), "{err}");
}

type Out = Result<(bool, Option<Rc<dyn Any>>), Box<dyn StdError>>;

fn bad_fn(_: &dyn Context, _: &[Rc<dyn Spec>]) -> Out {
    Err("boom".into())
}

// test_evaluate.py::test_rule_exception
#[test]
fn test_rule_exception() {
    let g = Graph::new("test");
    g.rule(bad_fn).unwrap();
    let err = g.evaluate(&ctx(), None).unwrap_err();
    assert_eq!(err.kind(), ErrorKind::Rule);
    assert!(err.to_string().contains("boom"), "{err}");
}

// test_evaluate.py::test_qualifier_zero
#[test]
fn test_qualifier_zero() {
    let g = Graph::new("test");
    g.rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap()
        .qualifier(0.0)
        .unwrap();
    let results = g.evaluate(&ctx(), None).unwrap();
    assert_eq!(results.0, -1.0);
}

// test_evaluate.py::test_evaluate_idempotent
#[test]
fn test_evaluate_idempotent() {
    let g = Graph::new("test");
    g.rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap();
    let r1 = g.evaluate(&ctx(), None).unwrap();
    let r2 = g.evaluate(&ctx(), None).unwrap();
    assert_eq!(r1.0, r2.0);
}

use tangine::{EvalMethod, EvalOption};

fn recursive() -> EvalOption {
    EvalOption {
        method: EvalMethod::Recursive,
        ..Default::default()
    }
}

#[test]
fn go_weighted_cycle_parity() {
    let g = Graph::new("weighted");
    let a = g
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((1.0, None)))
        .unwrap();
    let b = g
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((0.4, None)))
        .unwrap();
    let e = g
        .except(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((0.0, None)))
        .unwrap();
    a.attacks_with_force(&b, 0.7).unwrap();
    b.attacks_with_force(&a, 0.3).unwrap();
    e.attacks_with_force(&a, 0.25).unwrap();
    let opt = EvalOption {
        alpha: 1.5,
        n: 2.,
        trace: true,
        ..recursive()
    };
    assert!(g.evaluate(&ctx(), Some(&opt)).is_err());
    let claim = g
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap();
    a.attacks(&claim).unwrap();
    let (v, _, trace) = g.evaluate_trace(ctx().as_ref(), Some(&opt)).unwrap();
    let run = g.run(&ctx(), Some(&opt)).unwrap();
    assert_eq!(run.results[0].verdict, v);
    for want in [1.0, -0.1 / 2.2] {
        assert!(trace.iter().any(|t| (t.verdict - want).abs() < 1e-11));
    }
    assert!(g.evaluate(&ctx(), None).is_err());
}

#[test]
fn terminal_and_nested_rebuttals() {
    let g = Graph::new("cycle");
    let a = g
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap();
    let b = g
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap();
    a.attacks(&b).unwrap();
    b.attacks(&a).unwrap();
    assert!(g.evaluate(&ctx(), Some(&recursive())).is_err());
    let want = 2f64.sqrt() - 1.;
    let c = g
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap();
    a.attacks_with_force(&c, 0.5).unwrap();
    let nested = g.evaluate(&ctx(), Some(&recursive())).unwrap();

    assert!((nested.0 - (2. / (1. + 0.5 * want) - 1.)).abs() < 1e-11);
}

#[test]
fn recursive_guardrails() {
    let g = Graph::new("self");
    let a = g
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap();
    a.attacks(&a).unwrap();
    let claim = g
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap();
    a.attacks(&claim).unwrap();
    let opt = EvalOption {
        alpha: 2.,
        n: 2.,
        ..recursive()
    };
    let x = g.evaluate(&ctx(), Some(&opt)).unwrap().0;
    assert!((x - (2. - x * x) / (2. + x * x)).abs() < 1e-11);
    let err = g
        .run(
            &ctx(),
            Some(&EvalOption {
                n: 100.,
                ..recursive()
            }),
        )
        .err()
        .unwrap();
    assert!(err.to_string().contains("did not converge"));
    let e = g
        .except(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap();
    e.attacks(&a).unwrap();
    a.attacks(&e).unwrap();
    assert_eq!(
        g.evaluate(&ctx(), Some(&opt)).err().unwrap().kind(),
        ErrorKind::Cycle
    );
}

#[test]
fn dag_normalization_and_validation() {
    let g = Graph::new("dag");
    let a = g
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap();
    g.counter(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((0.5, None)))
        .unwrap()
        .attacks_with_force(&a, 0.5)
        .unwrap();
    g.except(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap()
        .attacks_with_force(&a, 0.25)
        .unwrap();
    for method in [EvalMethod::Matrix, EvalMethod::Recursive] {
        let opt = EvalOption {
            alpha: 2.,
            n: 2.,
            method,
            ..Default::default()
        };
        assert!((g.evaluate(&ctx(), Some(&opt)).unwrap().0 - (1.5 / 1.0625 - 1.)).abs() < 1e-12);
    }
    for v in [-1., f64::INFINITY, f64::NAN] {
        for opt in [
            EvalOption {
                alpha: v,
                ..Default::default()
            },
            EvalOption {
                n: v,
                ..recursive()
            },
        ] {
            assert_eq!(
                g.evaluate(&ctx(), Some(&opt)).err().unwrap().kind(),
                ErrorKind::InvalidArg
            );
        }
    }
}

#[test]
fn supports_shunting_parity() {
    for (base, s, a, alpha, n, want) in [
        (-1., 1., 0., 1., 1., 0.),
        (-0.5, 1., 0., 1., 1., 0.25),
        (0., 1., 1., 1., 1., 0.),
        (0.5, 0., -0.1, 1., 1., 0.5),
        (0.5, -0.3, 0., 1., 0.5, 0.5),
        (0., 0.5, 1., 2., 2., -0.75 / 3.25),
        (0., 1., 0., f64::from_bits(1), 1., 1.),
    ] {
        let g = Graph::new("support");
        let r = g
            .rule(move |_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((base, None)))
            .unwrap();
        g.rule(move |_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((s, None)))
            .unwrap()
            .supports(&r)
            .unwrap();
        g.counter(move |_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((a, None)))
            .unwrap()
            .attacks(&r)
            .unwrap();
        for method in [EvalMethod::Matrix, EvalMethod::Recursive] {
            let opt = EvalOption {
                method,
                alpha,
                n,
                ..Default::default()
            };
            let (v, _, trace) = g.evaluate_trace(ctx().as_ref(), Some(&opt)).unwrap();
            assert!((v - want).abs() < 1e-12);
            assert_eq!(trace.len(), 3);
            assert!(trace[0].activated);
            assert_eq!(trace[0].verdict, v);
            assert_eq!(g.run(&ctx(), Some(&opt)).unwrap().results[0].verdict, v);
        }
    }
}

#[test]
fn supports_feedback() {
    for mixed in [false, true] {
        let g = Graph::new("feedback");
        let a = g
            .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((0.5, None)))
            .unwrap();
        let b = g
            .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((0.4, None)))
            .unwrap();
        let c = g
            .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((0., None)))
            .unwrap();
        a.supports_with_force(&b, 0.5).unwrap();
        b.supports(&c).unwrap();
        let sign = if mixed {
            b.attacks_with_force(&a, 0.25).unwrap();
            -1.
        } else {
            b.supports_with_force(&a, 0.25).unwrap();
            1.
        };
        assert!(g.evaluate(&ctx(), None).is_err());
        let run = g.run(&ctx(), Some(&recursive())).unwrap();
        let x = run.trace.all()[0].verdict;
        let y = run.trace.all()[1].verdict;
        assert!((x * (1. + 0.25 * y) - (0.5 + sign * 0.25 * y)).abs() < 1e-11);
        assert!((y * (1. + 0.5 * x) - (0.4 + 0.5 * x)).abs() < 1e-11);
        assert!((run.results[0].verdict - y / (1. + y)).abs() < 1e-11);
    }
}

#[test]
fn supports_validation_and_silence() {
    let g = Graph::new("silent");
    let a = g
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((0., None)))
        .unwrap();
    let b = g
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((-1., None)))
        .unwrap();
    for f in [-1., 2., f64::NAN] {
        assert!(a.supports_with_force(&b, f).is_err());
    }
    a.supports(&b).unwrap();
    assert!(g.run(&ctx(), None).unwrap().results.is_empty());
    a.supports(&b).unwrap();
    assert_eq!(
        g.evaluate(&ctx(), None).unwrap_err().kind(),
        ErrorKind::Duplicate
    );
}

#[test]
fn zero_force_support_keeps_inactive_claim_lazy() {
    let g = Graph::new("zero");
    let source = g
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((1., None)))
        .unwrap();
    let target = g
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((-1., None)))
        .unwrap();
    source.supports_with_force(&target, 0.).unwrap();
    let (v, _, trace) = g.evaluate_trace(ctx().as_ref(), None).unwrap();
    assert_eq!(v, -1.);
    assert_eq!(trace.len(), 1);
}
