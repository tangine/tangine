//! Port of py/tests/test_run_compose.py.

use std::any::Any;
use std::cell::{Cell, RefCell};
use std::error::Error as StdError;
use std::fmt;
use std::rc::Rc;

use tangine::{Context, Error, ErrorKind, Graph, MapContext, Spec, Trace, TraceEntry};

type RuleOut = Result<(bool, Option<Rc<dyn Any>>), Box<dyn StdError>>;

fn ev(s: &'static str) -> Option<Rc<dyn Any>> {
    Some(Rc::new(s))
}

fn new_ctx() -> Rc<dyn Context> {
    Rc::new(MapContext::new())
}

fn get_bool(ctx: &dyn Context, key: &str) -> Option<bool> {
    ctx.get(key).and_then(|v| v.downcast_ref::<bool>().copied())
}

fn set_sub_ran(_: &TraceEntry, t: &Trace) -> Result<(), Box<dyn StdError>> {
    t.ctx().set("sub_ran", Rc::new(true));
    Ok(())
}

fn expect_err(r: Result<tangine::RunResult, Error>) -> Error {
    match r {
        Ok(_) => panic!("expected an error"),
        Err(e) => e,
    }
}

#[derive(Debug)]
struct Boom;

impl fmt::Display for Boom {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.write_str("boom")
    }
}

impl StdError for Boom {}

// --- 1. basic Active -> sub Run (ctx side effect) ---

// test_run_compose.py::test_basic_active_runs_sub_graph
#[test]
fn basic_active_runs_sub_graph() {
    fn parent_rule(_: &dyn Context, _: &[Rc<dyn Spec>]) -> RuleOut {
        Ok((true, ev("parent")))
    }
    fn sub_rule(_: &dyn Context, _: &[Rc<dyn Spec>]) -> RuleOut {
        Ok((true, ev("sub")))
    }

    let sub = Graph::new("sub");
    sub.rule(sub_rule).unwrap().run_on(set_sub_ran);

    let parent = Graph::new("parent");
    parent.rule(parent_rule).unwrap().run(&sub);

    let ctx = new_ctx();
    parent.run(&ctx, None).unwrap();
    assert_eq!(get_bool(ctx.as_ref(), "sub_ran"), Some(true));
}

// --- 2. Active-only: Defeated/Inactive node does not run sub ---

// test_run_compose.py::test_defeated_node_does_not_run_sub
#[test]
fn defeated_node_does_not_run_sub() {
    fn warrant(_: &dyn Context, _: &[Rc<dyn Spec>]) -> RuleOut {
        Ok((true, ev("w")))
    }
    fn attacker(_: &dyn Context, _: &[Rc<dyn Spec>]) -> RuleOut {
        Ok((true, ev("c")))
    }
    fn sub_rule(_: &dyn Context, _: &[Rc<dyn Spec>]) -> RuleOut {
        Ok((true, ev("sub")))
    }

    let sub = Graph::new("sub-defeated");
    sub.rule(sub_rule).unwrap().run_on(set_sub_ran);

    let parent = Graph::new("parent-defeated");
    let w = parent.rule(warrant).unwrap();
    let c = parent.counter(attacker).unwrap();
    c.attacks(&w).unwrap();
    w.run(&sub); // w is DEFEATED -> sub must NOT run

    let ctx = new_ctx();
    parent.run(&ctx, None).unwrap();
    assert!(ctx.get("sub_ran").is_none());
}

// test_run_compose.py::test_inactive_node_does_not_run_sub
#[test]
fn inactive_node_does_not_run_sub() {
    fn inactive_rule(_: &dyn Context, _: &[Rc<dyn Spec>]) -> RuleOut {
        Ok((false, None))
    }
    fn sub_rule(_: &dyn Context, _: &[Rc<dyn Spec>]) -> RuleOut {
        Ok((true, ev("sub")))
    }

    let sub = Graph::new("sub-inactive");
    sub.rule(sub_rule).unwrap().run_on(set_sub_ran);

    let parent = Graph::new("parent-inactive");
    parent.rule(inactive_rule).unwrap().run(&sub);

    let ctx = new_ctx();
    parent.run(&ctx, None).unwrap();
    assert!(ctx.get("sub_ran").is_none());
}

// --- 3. handler-then-sub ordering ---

// test_run_compose.py::test_handler_fires_before_sub_run
#[test]
fn handler_fires_before_sub_run() {
    fn parent_rule(_: &dyn Context, _: &[Rc<dyn Spec>]) -> RuleOut {
        Ok((true, ev("p")))
    }
    fn sub_rule(_: &dyn Context, _: &[Rc<dyn Spec>]) -> RuleOut {
        Ok((true, ev("s")))
    }
    let order: Rc<RefCell<Vec<&'static str>>> = Rc::default();

    let sub = Graph::new("sub-order");
    let o = order.clone();
    sub.rule(sub_rule)
        .unwrap()
        .run_on(move |_: &TraceEntry, _: &Trace| {
            o.borrow_mut().push("sub");
            Ok(())
        });

    let parent = Graph::new("parent-order");
    let o = order.clone();
    parent
        .rule(parent_rule)
        .unwrap()
        .run_on(move |_: &TraceEntry, _: &Trace| {
            o.borrow_mut().push("handler");
            Ok(())
        })
        .run(&sub);

    parent.run(&new_ctx(), None).unwrap();
    assert_eq!(*order.borrow(), vec!["handler", "sub"]);
}

// --- 4. ctx flows down ---

// test_run_compose.py::test_ctx_flows_down_to_sub
#[test]
fn ctx_flows_down_to_sub() {
    fn parent_rule(_: &dyn Context, _: &[Rc<dyn Spec>]) -> RuleOut {
        Ok((true, ev("p")))
    }
    fn sub_rule(_: &dyn Context, _: &[Rc<dyn Spec>]) -> RuleOut {
        Ok((true, ev("s")))
    }
    let captured: Rc<Cell<Option<i64>>> = Rc::default();

    let sub = Graph::new("sub-ctx");
    let cap = captured.clone();
    sub.rule(sub_rule)
        .unwrap()
        .run_on(move |_: &TraceEntry, t: &Trace| {
            let seen = t
                .ctx()
                .get("from_parent")
                .and_then(|v| v.downcast_ref::<i64>().copied());
            cap.set(seen);
            Ok(())
        });

    let parent = Graph::new("parent-ctx");
    parent
        .rule(parent_rule)
        .unwrap()
        .run_on(|_: &TraceEntry, t: &Trace| {
            t.ctx().set("from_parent", Rc::new(42_i64));
            Ok(())
        })
        .run(&sub);

    parent.run(&new_ctx(), None).unwrap();
    assert_eq!(captured.get(), Some(42));
}

// --- 5. cycle A -> B -> A -> run() raises ---

// test_run_compose.py::test_run_cycle_raises
#[test]
fn run_cycle_raises() {
    fn a_rule(_: &dyn Context, _: &[Rc<dyn Spec>]) -> RuleOut {
        Ok((true, ev("a")))
    }
    fn b_rule(_: &dyn Context, _: &[Rc<dyn Spec>]) -> RuleOut {
        Ok((true, ev("b")))
    }

    let a = Graph::new("A");
    let b = Graph::new("B");
    a.rule(a_rule).unwrap().run(&b);
    b.rule(b_rule).unwrap().run(&a);

    let err = expect_err(a.run(&new_ctx(), None));
    assert_eq!(err.kind(), ErrorKind::RunCycle);
    assert!(err.to_string().contains("run cycle"));
    assert_eq!(
        err.to_string(),
        "tangine: run cycle detected at graph \"A\""
    );
}

// --- 6. depth guard ---

// test_run_compose.py::test_depth_guard_raises_on_long_chain
#[test]
fn depth_guard_raises_on_long_chain() {
    // Python tangine.graph.run_max_depth; the Rust constant is private (64).
    const RUN_MAX_DEPTH: usize = 64;
    fn chain_rule(_: &dyn Context, _: &[Rc<dyn Spec>]) -> RuleOut {
        Ok((true, ev("chain")))
    }

    let graphs: Vec<Graph> = (0..RUN_MAX_DEPTH + 3)
        .map(|i| Graph::new(&format!("chain-{i}")))
        .collect();
    for (i, g) in graphs.iter().enumerate() {
        let r = g.rule(chain_rule).unwrap();
        if i + 1 < graphs.len() {
            r.run(&graphs[i + 1]);
        }
    }

    let err = expect_err(graphs[0].run(&new_ctx(), None));
    assert_eq!(err.kind(), ErrorKind::RunDepth);
    assert!(err.to_string().contains("depth exceeded"));

    // innermost error in the source chain is the depth guard itself
    let mut inner: &dyn StdError = &err;
    while let Some(next) = inner.source() {
        inner = next;
    }
    assert_eq!(
        inner.to_string(),
        "tangine: run depth exceeded 64 (possible runaway composition)"
    );
}

// --- 7. verdict isolation ---

// test_run_compose.py::test_sub_verdict_does_not_leak_into_parent_results
#[test]
fn sub_verdict_does_not_leak_into_parent_results() {
    fn parent_rule(_: &dyn Context, _: &[Rc<dyn Spec>]) -> RuleOut {
        Ok((true, ev("p")))
    }
    fn sub_rule(_: &dyn Context, _: &[Rc<dyn Spec>]) -> RuleOut {
        Ok((true, ev("s")))
    }

    let sub = Graph::new("sub-verdict");
    sub.rule(sub_rule).unwrap();

    let parent = Graph::new("parent-verdict");
    parent.rule(parent_rule).unwrap().run(&sub);

    let sub_result = sub.run(&new_ctx(), None).unwrap();
    let result = parent.run(&new_ctx(), None).unwrap();
    // parent results contain only the parent's own warrant: sub verdict does
    // not leak upward, even though the sub graph also produced a result.
    assert_eq!(result.results.len(), 1);
    assert_eq!(sub_result.results.len(), 1);
}

// --- 8. diamond DAG legal ---

// test_run_compose.py::test_diamond_dag_runs_shared_sub_twice
#[test]
fn diamond_dag_runs_shared_sub_twice() {
    fn left_rule(_: &dyn Context, _: &[Rc<dyn Spec>]) -> RuleOut {
        Ok((true, ev("l")))
    }
    fn right_rule(_: &dyn Context, _: &[Rc<dyn Spec>]) -> RuleOut {
        Ok((true, ev("r")))
    }
    fn shared_rule(_: &dyn Context, _: &[Rc<dyn Spec>]) -> RuleOut {
        Ok((true, ev("shared")))
    }
    let counter: Rc<Cell<u32>> = Rc::default();

    let shared = Graph::new("shared");
    let c = counter.clone();
    shared
        .rule(shared_rule)
        .unwrap()
        .run_on(move |_: &TraceEntry, _: &Trace| {
            c.set(c.get() + 1);
            Ok(())
        });

    let root = Graph::new("root-diamond");
    let a = root.rule(left_rule).unwrap().run(&shared);
    let b = root.rule(right_rule).unwrap().run(&shared);

    b.attacks_with_force(&a, 0.25).unwrap();
    root.run(&new_ctx(), None).unwrap(); // must not fail (legal DAG)
    assert_eq!(counter.get(), 2);
}

// --- 9. wrapped run "..." -> "..." propagation ---

// test_run_compose.py::test_sub_handler_error_wrapped_and_propagated
#[test]
fn sub_handler_error_wrapped_and_propagated() {
    fn parent_rule(_: &dyn Context, _: &[Rc<dyn Spec>]) -> RuleOut {
        Ok((true, ev("p")))
    }
    fn sub_rule(_: &dyn Context, _: &[Rc<dyn Spec>]) -> RuleOut {
        Ok((true, ev("s")))
    }

    let sub = Graph::new("sub-error");
    let s = sub
        .rule(sub_rule)
        .unwrap()
        .run_on(|_: &TraceEntry, _: &Trace| Err(Box::new(Boom)));
    let sn = s.id();
    let sn = &sn[sn.rfind("::").map_or(0, |i| i + 2)..];

    let parent = Graph::new("parent-error");
    let p = parent.rule(parent_rule).unwrap().run(&sub);
    let pid = p.id();
    let pn = &pid[pid.rfind("::").map_or(0, |i| i + 2)..];

    let err = expect_err(parent.run(&new_ctx(), None));

    let msg = err.to_string();
    assert!(msg.starts_with("run \""));
    assert!(msg.contains('→'));
    assert!(msg.contains("sub-error"));
    assert_eq!(
        msg,
        format!("run \"{pn}\" → \"sub-error\": run_on \"{sn}\": boom")
    );
    assert_eq!(err.kind(), ErrorKind::Handler);
    // outer wraps the sub's handler-wrap, which wraps the original cause
    let inner = err.source().expect("inner cause");
    let inner_err = inner.downcast_ref::<Error>().expect("tangine::Error");
    assert_eq!(inner_err.kind(), ErrorKind::Handler);
    let root = inner.source().expect("root cause");
    assert!(root.downcast_ref::<Boom>().is_some());
}

#[test]
fn invalid_descendant_rejected_before_execution() {
    let bad = Graph::new("empty");
    let parent = Graph::new("parent");
    parent
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| -> RuleOut { panic!("ran before validation") })
        .unwrap()
        .run(&bad);
    assert!(parent.run(&new_ctx(), None).is_err());
}
