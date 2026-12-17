//! Port of py/tests/test_run.py.

use std::any::Any;
use std::cell::RefCell;
use std::error::Error as StdError;
use std::fmt;
use std::rc::Rc;

use toulmin::{Context, ErrorKind, Graph, MapContext, Rule, Spec, Trace, TraceEntry};

type RuleOut = Result<(bool, Option<Rc<dyn Any>>), Box<dyn StdError>>;

fn ev(s: &'static str) -> Option<Rc<dyn Any>> {
    Some(Rc::new(s))
}

fn flag(ctx: &dyn Context, key: &str) -> bool {
    ctx.get(key)
        .and_then(|v| v.downcast_ref::<bool>().copied())
        .unwrap_or(false)
}

fn auth(_: &dyn Context, _: &[Rc<dyn Spec>]) -> RuleOut {
    Ok((true, ev("auth")))
}

fn block(ctx: &dyn Context, _: &[Rc<dyn Spec>]) -> RuleOut {
    Ok((flag(ctx, "blocked"), ev("block")))
}

fn exempt(ctx: &dyn Context, _: &[Rc<dyn Spec>]) -> RuleOut {
    Ok((flag(ctx, "internal"), ev("exempt")))
}

/// authenticate (rule) <- blockIP (counter) <- exemptInternalIP (except).
fn build_access_control() -> (Graph, Rule, Rule, Rule) {
    let g = Graph::new("access-control");
    let a = g.rule(auth).unwrap();
    let b = g.counter(block).unwrap();
    let x = g.except(exempt).unwrap();
    b.attacks(&a).unwrap();
    x.attacks(&b).unwrap();
    (g, a, b, x)
}

/// Python `short_name(rule.id)`: strip up to the last `::` before any `#`.
fn short_of(rule: &Rule) -> String {
    let full = rule.id();
    let (base, spec) = match full.find('#') {
        Some(i) => full.split_at(i),
        None => (full.as_str(), ""),
    };
    let base = match base.rfind("::") {
        Some(i) => &base[i + 2..],
        None => base,
    };
    format!("{base}{spec}")
}

fn entry<'a>(trace: &'a [TraceEntry], name: &str) -> Option<&'a TraceEntry> {
    trace.iter().find(|e| e.name == name)
}

fn is_active(trace: &[TraceEntry], name: &str) -> bool {
    entry(trace, name).is_some_and(|e| e.activated && e.verdict > 0.0)
}

fn new_ctx() -> Rc<dyn Context> {
    Rc::new(MapContext::new())
}

fn access_ctx(blocked: bool, internal: bool) -> Rc<dyn Context> {
    let ctx = new_ctx();
    ctx.set("blocked", Rc::new(blocked));
    ctx.set("internal", Rc::new(internal));
    ctx
}

type Fired = Rc<RefCell<Vec<String>>>;

fn recorder(
    fired: &Fired,
    name: &'static str,
) -> impl Fn(&TraceEntry, &Trace) -> Result<(), Box<dyn StdError>> + 'static {
    let fired = fired.clone();
    move |_: &TraceEntry, _: &Trace| {
        fired.borrow_mut().push(name.to_string());
        Ok(())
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

// test_run.py::test_active_only_external_blocked_ip
#[test]
fn active_only_external_blocked_ip() {
    let (g, a, b, x) = build_access_control();
    let fired: Fired = Rc::default();
    let (an, bn, xn) = (short_of(&a), short_of(&b), short_of(&x));
    a.run_on(recorder(&fired, "auth"));
    b.run_on(recorder(&fired, "block"));
    x.run_on(recorder(&fired, "exempt"));

    let result = g.run(&access_ctx(true, false), None).unwrap();

    // block active (verdict>0); auth defeated (verdict 0.0); exempt inactive
    assert_eq!(*fired.borrow(), vec!["block"]);
    assert!(is_active(result.trace.all(), &bn));
    assert!(!is_active(result.trace.all(), &an));
    assert!(!is_active(result.trace.all(), &xn));
}

// test_run.py::test_active_only_internal_network
#[test]
fn active_only_internal_network() {
    let (g, a, b, x) = build_access_control();
    let fired: Fired = Rc::default();
    let (an, bn, xn) = (short_of(&a), short_of(&b), short_of(&x));
    a.run_on(recorder(&fired, "auth"));
    b.run_on(recorder(&fired, "block"));
    x.run_on(recorder(&fired, "exempt"));

    let result = g.run(&access_ctx(true, true), None).unwrap();

    // exempt active -> block defeated -> auth active again
    assert!(is_active(result.trace.all(), &xn));
    assert!(is_active(result.trace.all(), &an));
    assert!(!is_active(result.trace.all(), &bn));
    let mut got = fired.borrow().clone();
    got.sort();
    assert_eq!(got, vec!["auth", "exempt"]);
}

// test_run.py::test_full_pass_includes_unreached_node
#[test]
fn full_pass_includes_unreached_node() {
    // Lazy evaluate: warrant W is inactive, so its attacker C is never reached
    // during evaluate, but run's full pass still produces a trace entry for it.
    let g = Graph::new("test");
    let w = g
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((false, None)))
        .unwrap();
    let c = g
        .counter(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((false, None)))
        .unwrap();
    c.attacks(&w).unwrap();
    let cn = short_of(&c);

    let fired: Fired = Rc::default();
    c.run_on(recorder(&fired, "c"));

    // evaluate does not reach C and never fires handlers.
    g.evaluate(&new_ctx(), None).unwrap();
    assert!(fired.borrow().is_empty());

    let result = g.run(&new_ctx(), None).unwrap();
    // inactive node fires nothing, but appears in the trace.
    assert!(fired.borrow().is_empty());
    let names: Vec<&str> = result.trace.all().iter().map(|e| e.name.as_str()).collect();
    assert!(names.contains(&cn.as_str()));
}

// test_run.py::test_evaluate_pure_and_idempotent
#[test]
fn evaluate_pure_and_idempotent() {
    let (g, a, b, x) = build_access_control();
    let fired: Fired = Rc::default();
    for r in [a, b, x] {
        r.run_on(recorder(&fired, "t"));
    }

    let ctx = access_ctx(true, false);
    let r1 = g.evaluate(&ctx, None).unwrap();
    let r2 = g.evaluate(&ctx, None).unwrap();

    assert!(fired.borrow().is_empty()); // evaluate never fires handlers
    assert_eq!(r1.0, r2.0);
}

// test_run.py::test_handler_raise_stops_and_propagates_with_context
#[test]
fn handler_raise_stops_and_propagates_with_context() {
    let g = Graph::new("test");
    let w = g.rule(auth).unwrap();
    let wn = short_of(&w);
    w.run_on(|_: &TraceEntry, _: &Trace| Err(Box::new(Boom)));

    let err = match g.run(&new_ctx(), None) {
        Ok(_) => panic!("expected handler error"),
        Err(e) => e,
    };

    assert_eq!(err.kind(), ErrorKind::Handler);
    let msg = err.to_string();
    assert!(msg.contains("auth"));
    assert!(msg.contains("run_on"));
    assert!(msg.contains("boom"));
    assert_eq!(msg, format!("run_on \"{wn}\": boom"));
    let cause = err.source().expect("cause");
    assert!(cause.downcast_ref::<Boom>().is_some());
}

// test_run.py::test_handlers_fire_in_registration_order
#[test]
fn handlers_fire_in_registration_order() {
    let g = Graph::new("test");
    let order: Fired = Rc::default();

    let a = g
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap();
    let b = g
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap();
    let c = g
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap();
    b.attacks_with_force(&a, 0.25).unwrap();
    c.attacks_with_force(&a, 0.25).unwrap();
    a.run_on(recorder(&order, "a"));
    b.run_on(recorder(&order, "b"));
    c.run_on(recorder(&order, "c"));

    let result = g.run(&new_ctx(), None).unwrap();
    assert_eq!(*order.borrow(), vec!["a", "b", "c"]);
    assert_eq!(result.trace.all().len(), 3);
}

// test_run.py::test_verdict_zero_node_does_not_fire
#[test]
fn verdict_zero_node_does_not_fire() {
    // warrant attacked by one active counter -> verdict 0.0 -> not Active
    let g = Graph::new("test");
    let w = g
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap();
    let c = g
        .counter(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap();
    c.attacks(&w).unwrap();
    let wn = short_of(&w);

    let seen: Rc<RefCell<Vec<f64>>> = Rc::default();
    let s = seen.clone();
    w.run_on(move |e: &TraceEntry, _: &Trace| {
        s.borrow_mut().push(e.verdict);
        Ok(())
    });

    let result = g.run(&new_ctx(), None).unwrap();
    assert!(seen.borrow().is_empty()); // defeated (verdict 0.0) -> no fire
    let w_entry = entry(result.trace.all(), &wn).unwrap();
    assert_eq!(w_entry.verdict, 0.0);
    assert!(w_entry.activated);
}

// --- trace-based node queries from handlers ---

// test_run.py::test_trace_sees_all_three_nodes
#[test]
fn trace_sees_all_three_nodes() {
    let (g, a, b, x) = build_access_control();
    let seen: Rc<RefCell<Vec<Vec<String>>>> = Rc::default();
    let mut expected = vec![short_of(&a), short_of(&b), short_of(&x)];
    expected.sort();

    // block is the active node here.
    let s = seen.clone();
    b.run_on(move |_: &TraceEntry, t: &Trace| {
        let mut names: Vec<String> = t.all().iter().map(|e| e.name.clone()).collect();
        names.sort();
        s.borrow_mut().push(names);
        Ok(())
    });

    g.run(&access_ctx(true, false), None).unwrap();

    let seen = seen.borrow();
    assert!(!seen.is_empty());
    assert_eq!(seen[0], expected);
}

// test_run.py::test_trace_self_is_firing_node
#[test]
fn trace_self_is_firing_node() {
    let (g, _a, b, _x) = build_access_control();
    let bn = short_of(&b);
    let captured: Fired = Rc::default();
    let cap = captured.clone();
    b.run_on(move |e: &TraceEntry, _: &Trace| {
        cap.borrow_mut().push(e.name.clone());
        Ok(())
    });

    g.run(&access_ctx(true, false), None).unwrap();

    assert_eq!(*captured.borrow(), vec![bn]);
}

// test_run.py::test_trace_ground_is_ctx
#[test]
fn trace_ground_is_ctx() {
    let (g, _a, b, _x) = build_access_control();
    type Grounds = Vec<Option<Rc<dyn Context>>>;
    let grounds: Rc<RefCell<Grounds>> = Rc::default();
    let gr = grounds.clone();
    b.run_on(move |e: &TraceEntry, _: &Trace| {
        gr.borrow_mut().push(e.ground.clone());
        Ok(())
    });

    let ctx = access_ctx(true, false);
    g.run(&ctx, None).unwrap();

    let grounds = grounds.borrow();
    assert!(!grounds.is_empty());
    assert!(grounds
        .iter()
        .all(|gr| gr.as_ref().is_some_and(|gr| Rc::ptr_eq(gr, &ctx))));
}

// test_run.py::test_returned_trace_is_queryable_posthoc
#[test]
fn returned_trace_is_queryable_posthoc() {
    let (g, a, b, _x) = build_access_control();

    let result = g.run(&access_ctx(true, false), None).unwrap();

    let trace = &result.trace;
    assert_eq!(trace.all().len(), 3);
    assert_eq!(trace.get(&short_of(&a)).unwrap().verdict, 0.0); // defeated
    assert!(trace.get(&short_of(&b)).unwrap().verdict > 0.0); // active
    assert!(trace.get("nope").is_none());
}

fn branch_handler(
    branch: &Fired,
    auth_name: String,
) -> impl Fn(&TraceEntry, &Trace) -> Result<(), Box<dyn StdError>> + 'static {
    let branch = branch.clone();
    move |_: &TraceEntry, t: &Trace| {
        let other = entry(t.all(), &auth_name);
        let hard = other.is_some_and(|o| o.verdict >= 0.5);
        branch
            .borrow_mut()
            .push(if hard { "hard" } else { "soft" }.to_string());
        Ok(())
    }
}

// test_run.py::test_gradient_branch_via_verdict
#[test]
fn gradient_branch_via_verdict() {
    // blocked=False: block inactive -> auth unattacked -> verdict 1.0 -> hard
    let (g, a, _b, _x) = build_access_control();
    let branch: Fired = Rc::default();
    let auth_name = short_of(&a);
    a.run_on(branch_handler(&branch, auth_name));

    g.run(&access_ctx(false, false), None).unwrap();
    assert_eq!(*branch.borrow(), vec!["hard"]);
}

// test_run.py::test_gradient_branch_soft_when_defeated
#[test]
fn gradient_branch_soft_when_defeated() {
    // internal=True, half-strength (F=0.5) exempt: block applicability 0.5 ->
    // block verdict 0.0 -> auth verdict ~0.33 -> soft.
    let g = Graph::new("access-control");
    let a = g.rule(auth).unwrap();
    let b = g.counter(block).unwrap();
    let x = g.except(exempt).unwrap();
    b.attacks(&a).unwrap();
    x.attacks_with_force(&b, 0.5).unwrap();
    let branch: Fired = Rc::default();
    let auth_name = short_of(&a);
    x.run_on(branch_handler(&branch, auth_name));

    g.run(&access_ctx(true, true), None).unwrap();

    assert_eq!(*branch.borrow(), vec!["soft"]);
}
