//! Port of py/tests/test_expectations.py.
//! Python raises AssertionError on failure; Rust expectations return `Err(reason)`.

use tangine::{no_result, verdict_above, verdict_at_most, verdict_between, EvalResult};

fn result(v: f64) -> Vec<EvalResult> {
    vec![EvalResult {
        name: "test".to_string(),
        verdict: v,
        ..EvalResult::default()
    }]
}

// test_expectations.py::test_verdict_above
#[test]
fn test_verdict_above() {
    assert!(verdict_above(0.0)(&result(0.5)).is_ok());
    assert!(verdict_above(0.0)(&result(-0.1)).is_err());
    assert!(verdict_above(0.0)(&[]).is_err());
}

// test_expectations.py::test_verdict_at_most
#[test]
fn test_verdict_at_most() {
    assert!(verdict_at_most(0.0)(&result(0.0)).is_ok());
    assert!(verdict_at_most(0.0)(&result(0.1)).is_err());
}

// test_expectations.py::test_verdict_between
#[test]
fn test_verdict_between() {
    assert!(verdict_between(0.0, 0.5)(&result(0.3)).is_ok());
    assert!(verdict_between(0.0, 0.5)(&result(0.0)).is_err());
    assert!(verdict_between(0.0, 0.5)(&result(0.6)).is_err());
}

// test_expectations.py::test_no_result
#[test]
fn test_no_result() {
    assert!(no_result()(&[]).is_ok());
    assert!(no_result()(&result(1.0)).is_err());
}
