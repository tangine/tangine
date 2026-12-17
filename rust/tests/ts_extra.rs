//! TypeScript 포트(ts/src/__tests__/*.test.ts, ts/tests/*.test.ts)의 시험 중
//! Python 시험이 다루지 않는 경우를 옮긴 것. 허용 오차는 원본을 따른다:
//! `close`(1e-12), `toBeCloseTo(x, 5)`(|차| < 5e-6).

use std::any::Any;
use std::cell::{Cell, RefCell};
use std::error::Error as StdError;
use std::rc::Rc;

use toulmin::{Context, ErrorKind, EvalOption, Graph, MapContext, Spec, Trace, TraceEntry};

type Out<V> = Result<(V, Option<Rc<dyn Any>>), Box<dyn StdError>>;

fn new_ctx() -> Rc<dyn Context> {
    Rc::new(MapContext::new())
}

fn close(a: f64, b: f64) {
    assert!((a - b).abs() < 1e-12, "got {a}, want {b}");
}

/// 짧은 이름에서 `_<N>` 꼬리를 뗀다(TS `name.replace(/_\d+$/, "")`).
fn base(name: &str) -> &str {
    match name.rsplit_once('_') {
        Some((b, n)) if n.chars().all(|c| c.is_ascii_digit()) => b,
        _ => name,
    }
}

fn by_prefix<'a>(entries: &'a [TraceEntry], prefix: &str) -> &'a TraceEntry {
    entries
        .iter()
        .find(|e| e.name.starts_with(prefix))
        .unwrap_or_else(|| panic!("no entry for {prefix}"))
}

fn flag(ctx: &dyn Context, key: &str) -> bool {
    ctx.get(key)
        .and_then(|v| v.downcast_ref::<bool>().copied())
        .unwrap_or(false)
}

// 접근 제어 그래프:
//   authenticate       (rule)                — user 있음
//   block_ip           (counter → auth)      — 차단됨
//   exempt_internal_ip (except → block)      — 내부망
fn authenticate(ctx: &dyn Context, _: &[Rc<dyn Spec>]) -> Out<bool> {
    Ok((ctx.get("user").is_some(), None))
}

fn block_ip(ctx: &dyn Context, _: &[Rc<dyn Spec>]) -> Out<bool> {
    Ok((flag(ctx, "blocked"), None))
}

fn exempt_internal_ip(ctx: &dyn Context, _: &[Rc<dyn Spec>]) -> Out<bool> {
    Ok((flag(ctx, "internal"), None))
}

/// 세 노드 모두에 발화 기록 핸들러를 단 접근 제어 그래프.
fn build_access_control() -> (Graph, Rc<RefCell<Vec<String>>>) {
    let fired = Rc::new(RefCell::new(Vec::new()));
    let g = Graph::new("access");
    let auth = g.rule(authenticate).unwrap();
    let block = g.counter(block_ip).unwrap();
    let exempt = g.except(exempt_internal_ip).unwrap();
    block.attacks(&auth).unwrap();
    exempt.attacks(&block).unwrap();
    for r in [auth, block, exempt] {
        let f = fired.clone();
        r.run_on(move |e: &TraceEntry, _: &Trace| {
            f.borrow_mut().push(base(&e.name).to_string());
            Ok(())
        });
    }
    (g, fired)
}

fn access_ctx(blocked: bool, internal: bool) -> Rc<dyn Context> {
    let ctx = new_ctx();
    ctx.set("user", Rc::new("alice"));
    ctx.set("blocked", Rc::new(blocked));
    ctx.set("internal", Rc::new(internal));
    ctx
}

#[derive(Debug)]
struct TagSpec(&'static str);

impl Spec for TagSpec {
    fn spec_name(&self) -> &str {
        self.0
    }
    fn validate(&self) -> Result<(), Box<dyn StdError>> {
        Ok(())
    }
}

// ---------------------------------------------------------------------------
// src/__tests__/graph.test.ts, tests/run.test.ts — Run 핸들러
// ---------------------------------------------------------------------------

// ts/src/__tests__/graph.test.ts "external blocked IP: only block fires (Active); auth
// Defeated, exempt Inactive" (+ tests/run.test.ts 같은 이름): 역할과 trace 길이까지 본다.
#[test]
fn run_external_blocked_ip() {
    let (g, fired) = build_access_control();
    let rr = g.run(&access_ctx(true, false), None).unwrap();
    let all = rr.trace.all();
    assert_eq!(*fired.borrow(), vec!["block_ip".to_string()]);
    assert!(by_prefix(all, "block_ip").verdict > 0.0);
    assert_eq!(by_prefix(all, "authenticate").verdict, 0.0);
    assert!(by_prefix(all, "authenticate").activated);
    assert!(!by_prefix(all, "exempt_internal_ip").activated);
    assert_eq!(by_prefix(all, "authenticate").role, "rule");
    assert_eq!(by_prefix(all, "block_ip").role, "counter");
    assert_eq!(by_prefix(all, "exempt_internal_ip").role, "except");
    assert_eq!(all.len(), 3);
}

// ts/tests/run.test.ts "internal network → exempt + auth fire (Active); block Defeated
// does not" (+ "roles are carried", "run().trace is queryable post-hoc", graph.test.ts 같은
// 시나리오): except가 block을 정확히 -1로 게이트하고 auth는 정확히 1.
#[test]
fn run_internal_network() {
    let (g, fired) = build_access_control();
    let rr = g.run(&access_ctx(true, true), None).unwrap();
    let all = rr.trace.all();
    let mut names = fired.borrow().clone();
    names.sort();
    assert_eq!(names, vec!["authenticate", "exempt_internal_ip"]);
    assert_eq!(all.len(), 3);
    assert!(by_prefix(all, "exempt_internal_ip").verdict > 0.0);
    assert_eq!(by_prefix(all, "block_ip").verdict, -1.0);
    assert!(by_prefix(all, "block_ip").activated);
    assert_eq!(by_prefix(all, "authenticate").verdict, 1.0);
    assert_eq!(by_prefix(all, "authenticate").role, "rule");
    assert_eq!(by_prefix(all, "block_ip").role, "counter");
    assert_eq!(by_prefix(all, "exempt_internal_ip").role, "except");
}

// ts/tests/run.test.ts "run forces trace/duration off (Active nodes fire once)"
// (+ graph.test.ts "forces trace/duration off").
#[test]
fn run_forces_trace_off() {
    let (g, fired) = build_access_control();
    let opt = EvalOption {
        trace: true,
        duration: true,
        ..EvalOption::default()
    };
    g.run(&access_ctx(true, true), Some(&opt)).unwrap();
    let mut names = fired.borrow().clone();
    names.sort();
    assert_eq!(names, vec!["authenticate", "exempt_internal_ip"]);
}

// ts/tests/run.test.ts "run results match evaluate results".
#[test]
fn run_results_match_evaluate() {
    let (g, _) = build_access_control();
    let ctx = access_ctx(true, true);
    let ev = vec![g.evaluate(&ctx, None).unwrap().0];
    let rr: Vec<f64> = g
        .run(&ctx, None)
        .unwrap()
        .results
        .iter()
        .map(|r| r.verdict)
        .collect();
    assert_eq!(rr, ev);
}

// ts/src/__tests__/graph.test.ts "propagates a cycle error from evaluation".
#[test]
fn run_propagates_cycle_error() {
    let g = Graph::new("cycle");
    let a = g
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap();
    let b = g
        .counter(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap();
    a.attacks(&b).unwrap();
    b.attacks(&a).unwrap();
    let err = g.run(&new_ctx(), None).unwrap_err();
    assert_eq!(err.kind(), ErrorKind::Cycle);
    assert!(err.to_string().contains("cycle"));
}

// ts/src/__tests__/graph.test.ts "handler sees the full trace, in registration order".
#[test]
fn handler_sees_full_trace() {
    let seen = Rc::new(RefCell::new(Vec::<Vec<String>>::new()));
    let fired = Rc::new(Cell::new(0));
    let g = Graph::new("trace-all");
    let (s1, s2, f) = (seen.clone(), seen.clone(), fired.clone());
    let a = g
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap()
        .run_on(move |_: &TraceEntry, t: &Trace| {
            s1.borrow_mut()
                .push(t.all().iter().map(|e| e.name.clone()).collect());
            f.set(f.get() + 1);
            Ok(())
        });
    let b = g
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap()
        .run_on(move |_: &TraceEntry, t: &Trace| {
            s2.borrow_mut()
                .push(t.all().iter().map(|e| e.name.clone()).collect());
            Ok(())
        });
    b.attacks_with_force(&a, 0.25).unwrap();
    g.run(&new_ctx(), None).unwrap();
    assert_eq!(fired.get(), 1);
    let seen = seen.borrow();
    assert_eq!(seen.len(), 2);
    assert_eq!(seen[0], seen[1]);
    assert_eq!(seen[0].len(), 2);
}

// ts/src/__tests__/detect-run-cycle.test.ts "acyclic chain returns null": 하위 그래프가
// 없는 규칙과 있는 규칙(비활성)이 섞여도 run은 성공한다. 원본은 detectRunCycle을 직접
// 부르지만 내부 함수라 공개 run()으로 확인한다.
#[test]
fn run_acyclic_chain_ok() {
    let sub = Graph::new("sub");
    sub.rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap();
    let root = Graph::new("root");
    let a = root
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap();
    let b = root
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((false, None)))
        .unwrap()
        .run(&sub);
    b.attacks_with_force(&a, 0.25).unwrap();
    assert_eq!(root.run(&new_ctx(), None).unwrap().results.len(), 1);
}

// ts/src/__tests__/detect-run-cycle.test.ts "direct self-cycle A→A returns an Error":
// 공개 run()으로 확인한다.
#[test]
fn run_self_cycle() {
    let g = Graph::new("self");
    g.rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap()
        .run(&g);
    let err = g.run(&new_ctx(), None).unwrap_err();
    assert_eq!(err.kind(), ErrorKind::RunCycle);
    let msg = err.to_string();
    assert!(
        msg.contains("run cycle detected at graph \"self\""),
        "{msg}"
    );
}

// ts/src/__tests__/graph.test.ts "gradient branch via self.verdict":
// q 0.75, 공격 없음 → verdict 0.5 → strong.
#[test]
fn gradient_branch_strong() {
    let branch = Rc::new(RefCell::new(String::new()));
    let b = branch.clone();
    let g = Graph::new("gradient");
    g.rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap()
        .qualifier(0.75)
        .unwrap()
        .run_on(move |e: &TraceEntry, _: &Trace| {
            *b.borrow_mut() = if e.verdict >= 0.5 { "strong" } else { "weak" }.to_string();
            Ok(())
        });
    g.run(&new_ctx(), None).unwrap();
    assert_eq!(*branch.borrow(), "strong");
}

// ts/src/__tests__/graph.test.ts "gradient branch — below threshold reads weak verdict":
// q 0.6 → verdict 0.2 (< 0.5).
#[test]
fn gradient_branch_weak() {
    let captured = Rc::new(Cell::new(1.0));
    let c = captured.clone();
    let g = Graph::new("gradient-weak");
    g.rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap()
        .qualifier(0.6)
        .unwrap()
        .run_on(move |e: &TraceEntry, _: &Trace| {
            c.set(e.verdict);
            Ok(())
        });
    g.run(&new_ctx(), None).unwrap();
    assert!(captured.get() < 0.5);
}

// ts/src/__tests__/graph.test.ts "trace verdict matches the evaluation result; ground is
// the ctx as-is": 비활성 노드의 verdict는 0, 모든 엔트리의 ground와 trace.ctx()는 같은 ctx.
#[test]
fn trace_verdict_matches_result_ground_is_ctx() {
    let g = Graph::new("trace-verdict");
    let w = g
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap();
    let r = g
        .counter(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((false, None)))
        .unwrap();
    r.attacks(&w).unwrap();
    let ctx = new_ctx();
    ctx.set("k", Rc::new("v"));
    let rr = g.run(&ctx, None).unwrap();
    let entries = rr.trace.all();
    assert_eq!(entries[0].verdict, rr.results[0].verdict);
    assert!(!entries[1].activated);
    assert_eq!(entries[1].verdict, 0.0);
    assert!(Rc::ptr_eq(entries[0].ground.as_ref().unwrap(), &ctx));
    assert!(Rc::ptr_eq(entries[1].ground.as_ref().unwrap(), &ctx));
    assert!(Rc::ptr_eq(rr.trace.ctx(), &ctx));
}

// ts/tests/run.test.ts "full pass — unreached nodes still appear in the trace as inactive".
#[test]
fn full_pass_unreached_inactive() {
    fn inactive_w(_: &dyn Context, _: &[Rc<dyn Spec>]) -> Out<bool> {
        Ok((false, None))
    }
    fn unreached_c(_: &dyn Context, _: &[Rc<dyn Spec>]) -> Out<bool> {
        Ok((false, None))
    }
    let g = Graph::new("full");
    let w = g.rule(inactive_w).unwrap();
    let c = g.counter(unreached_c).unwrap();
    c.attacks(&w).unwrap();
    let rr = g.run(&new_ctx(), None).unwrap();
    let act: Vec<bool> = rr.trace.all().iter().map(|e| e.activated).collect();
    assert_eq!(act, vec![false, false]);
    assert!(!by_prefix(rr.trace.all(), "unreached_c").activated);
}

// ts/tests/run.test.ts "handler throw stops & propagates with node + runOn context":
// 메시지에 노드 이름·run_on·원인이 들어간다(Rust 메시지는 "run_on").
#[test]
fn handler_error_names_node() {
    let g = Graph::new("throw");
    g.rule(authenticate)
        .unwrap()
        .run_on(|_: &TraceEntry, _: &Trace| Err("boom".into()));
    let ctx = new_ctx();
    ctx.set("user", Rc::new("alice"));
    let err = g.run(&ctx, None).unwrap_err();
    assert_eq!(err.kind(), ErrorKind::Handler);
    let msg = err.to_string();
    assert!(msg.contains("authenticate"), "{msg}");
    assert!(msg.contains("run_on"), "{msg}");
    assert!(msg.contains("boom"), "{msg}");
}

// ts/tests/run.test.ts "trace order = registration order".
#[test]
fn trace_order_is_registration_order() {
    fn rule_a(_: &dyn Context, _: &[Rc<dyn Spec>]) -> Out<bool> {
        Ok((true, None))
    }
    fn rule_b(_: &dyn Context, _: &[Rc<dyn Spec>]) -> Out<bool> {
        Ok((true, None))
    }
    fn rule_c(_: &dyn Context, _: &[Rc<dyn Spec>]) -> Out<bool> {
        Ok((true, None))
    }
    let g = Graph::new("order");
    let a = g.rule(rule_a).unwrap();
    let b = g.rule(rule_b).unwrap();
    let c = g.rule(rule_c).unwrap();
    b.attacks_with_force(&a, 0.25).unwrap();
    c.attacks_with_force(&a, 0.25).unwrap();
    let rr = g.run(&new_ctx(), None).unwrap();
    let order: Vec<&str> = rr.trace.all().iter().map(|e| base(&e.name)).collect();
    assert_eq!(order, vec!["rule_a", "rule_b", "rule_c"]);
}

// ts/tests/run.test.ts "handler sees all nodes via the trace argument, in registration
// order": 발화 2회(exempt, auth), 매번 세 노드를 등록 순서로 본다.
#[test]
fn handler_sees_all_nodes_in_order() {
    let seen = Rc::new(RefCell::new(Vec::<Vec<String>>::new()));
    let g = Graph::new("view-all");
    let auth = g.rule(authenticate).unwrap();
    let block = g.counter(block_ip).unwrap();
    let exempt = g.except(exempt_internal_ip).unwrap();
    block.attacks(&auth).unwrap();
    exempt.attacks(&block).unwrap();
    for r in [auth, block, exempt] {
        let s = seen.clone();
        r.run_on(move |_: &TraceEntry, t: &Trace| {
            s.borrow_mut()
                .push(t.all().iter().map(|e| base(&e.name).to_string()).collect());
            Ok(())
        });
    }
    g.run(&access_ctx(true, true), None).unwrap();
    let seen = seen.borrow();
    assert_eq!(seen.len(), 2);
    for names in seen.iter() {
        assert_eq!(
            *names,
            vec!["authenticate", "block_ip", "exempt_internal_ip"]
        );
    }
}

// ts/tests/run.test.ts "trace verdict is the full-pass snapshot — visible to every handler".
#[test]
fn trace_verdict_is_full_pass_snapshot() {
    fn rule_a(_: &dyn Context, _: &[Rc<dyn Spec>]) -> Out<bool> {
        Ok((true, None))
    }
    fn rule_b(_: &dyn Context, _: &[Rc<dyn Spec>]) -> Out<bool> {
        Ok((true, None))
    }
    let seen_for_a = Rc::new(RefCell::new(Vec::<Option<f64>>::new()));
    let s = seen_for_a.clone();
    let g = Graph::new("trace-snapshot");
    let a = g.rule(rule_a).unwrap().run_on(|_: &TraceEntry, t: &Trace| {
        t.ctx().set("mutated", Rc::new(true));
        Ok(())
    });
    let b = g
        .rule(rule_b)
        .unwrap()
        .run_on(move |_: &TraceEntry, t: &Trace| {
            s.borrow_mut().push(
                t.all()
                    .iter()
                    .find(|e| e.name.starts_with("rule_a"))
                    .map(|e| e.verdict),
            );
            Ok(())
        });
    b.attacks_with_force(&a, 0.0).unwrap();
    let rr = g.run(&new_ctx(), None).unwrap();
    let a_verdict = rr
        .trace
        .all()
        .iter()
        .find(|e| e.name.starts_with("rule_a"))
        .map(|e| e.verdict);
    let seen = seen_for_a.borrow();
    assert_eq!(seen.len(), 1);
    assert_eq!(seen[0], a_verdict);
}

// ts/tests/run.test.ts "self carries the firing node's continuous verdict (gradient
// branch)": block verdict 1 ≥ 0.5, auth verdict 0 ≤ 0 → hardBlock.
#[test]
fn self_verdict_hard_block() {
    let branch = Rc::new(RefCell::new(Vec::<&'static str>::new()));
    let b = branch.clone();
    let g = Graph::new("view-gradient");
    let auth = g.rule(authenticate).unwrap();
    let block = g.counter(block_ip).unwrap();
    block.attacks(&auth).unwrap();
    block.run_on(move |e: &TraceEntry, t: &Trace| {
        let v = t
            .all()
            .iter()
            .find(|x| x.name.starts_with("authenticate"))
            .map(|x| x.verdict)
            .unwrap_or(0.0);
        b.borrow_mut().push(if e.verdict >= 0.5 && v <= 0.0 {
            "hardBlock"
        } else {
            "softFlag"
        });
        Ok(())
    });
    let ctx = new_ctx();
    ctx.set("user", Rc::new("alice"));
    ctx.set("blocked", Rc::new(true));
    g.run(&ctx, None).unwrap();
    assert_eq!(*branch.borrow(), vec!["hardBlock"]);
}

// ---------------------------------------------------------------------------
// Run 합성
// ---------------------------------------------------------------------------

// ts/src/__tests__/graph.test.ts "throws when run composition depth exceeds the backstop"
// (+ tests/run-compose.test.ts "depth guard"): 70개 그래프 사슬. 원본은 runGraph를 직접
// 대입하지만 여기서는 공개 API `Rule::run`으로 잇는다.
#[test]
fn run_depth_guard_chain_70() {
    let chain: Vec<Graph> = (0..70).map(|i| Graph::new(&format!("chain-{i}"))).collect();
    for i in 0..chain.len() {
        let r = chain[i]
            .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
            .unwrap();
        if i + 1 < chain.len() {
            r.run(&chain[i + 1]);
        }
    }
    let err = chain[0].run(&new_ctx(), None).unwrap_err();
    assert_eq!(err.kind(), ErrorKind::RunDepth);
    assert!(err.to_string().contains("run depth exceeded"));
}

// ts/tests/run-compose.test.ts "ctx flows down: sub rule reads value set by parent handler".
#[test]
fn ctx_flows_down_token() {
    let seen = Rc::new(RefCell::new(None::<String>));
    let s = seen.clone();
    let sub = Graph::new("sub-ctx");
    sub.rule(|ctx: &dyn Context, _: &[Rc<dyn Spec>]| {
        let tok = ctx
            .get("token")
            .and_then(|v| v.downcast_ref::<&str>().copied());
        Ok((true, tok.map(|t| Rc::new(t) as Rc<dyn Any>)))
    })
    .unwrap()
    .run_on(move |e: &TraceEntry, _: &Trace| {
        *s.borrow_mut() = e
            .evidence
            .as_ref()
            .and_then(|v| v.downcast_ref::<&str>())
            .map(|t| t.to_string());
        Ok(())
    });
    let parent = Graph::new("parent-ctx");
    parent
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap()
        .run_on(|_: &TraceEntry, t: &Trace| {
            t.ctx().set("token", Rc::new("from-parent"));
            Ok(())
        })
        .run(&sub);
    parent.run(&new_ctx(), None).unwrap();
    assert_eq!(seen.borrow().as_deref(), Some("from-parent"));
}

// ts/tests/run-compose.test.ts "verdict isolation: sub verdicts do not affect parent
// results": 하위 그래프의 warrant가 패배해도 부모 결과는 1 (toBeCloseTo(1, 5)).
#[test]
fn verdict_isolation_defeated_sub() {
    let sub = Graph::new("sub-iso");
    let sw = sub
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap();
    let sc = sub
        .counter(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap();
    sc.attacks(&sw).unwrap();
    let parent = Graph::new("parent-iso");
    parent
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap()
        .run(&sub);
    let ctx = new_ctx();
    let ev = vec![parent.evaluate(&ctx, None).unwrap().0];
    let rr = parent.run(&ctx, None).unwrap();
    let got: Vec<f64> = rr.results.iter().map(|r| r.verdict).collect();
    assert_eq!(got, ev);
    assert_eq!(rr.results.len(), 1);
    assert!((rr.results[0].verdict - 1.0).abs() < 5e-6);
}

// ts/tests/run-compose.test.ts "diamond DAG is legal: shared sub-graph Run via two paths":
// top → left·right → bottom, bottom 핸들러 2회.
#[test]
fn diamond_three_level_runs_bottom_twice() {
    let runs = Rc::new(Cell::new(0));
    let r = runs.clone();
    let bottom = Graph::new("diamond-bottom");
    bottom
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap()
        .run_on(move |_: &TraceEntry, _: &Trace| {
            r.set(r.get() + 1);
            Ok(())
        });
    let left = Graph::new("diamond-left");
    left.rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap()
        .run(&bottom);
    let right = Graph::new("diamond-right");
    right
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap()
        .run(&bottom);
    let top = Graph::new("diamond-top");
    let a = top
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap()
        .run(&left);
    let b = top
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap()
        .run(&right);
    b.attacks_with_force(&a, 0.25).unwrap();
    top.run(&new_ctx(), None).unwrap();
    assert_eq!(runs.get(), 2);
}

// ---------------------------------------------------------------------------
// verdict 의미론 (src/__tests__/graph.test.ts)
// ---------------------------------------------------------------------------

// ts/src/__tests__/graph.test.ts "false maps to -1 (not applicable): no result,
// ruleVerdict -1": Run trace에 evidence는 그대로 남는다.
#[test]
fn false_maps_to_minus_one_keeps_evidence() {
    let g = Graph::new("false");
    g.rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((false, Some(Rc::new("ev") as Rc<dyn Any>))))
        .unwrap();
    assert_eq!(g.evaluate_trace(new_ctx().as_ref(), None).unwrap().0, -1.);
    let rr = g.run(&new_ctx(), None).unwrap();
    let e = &rr.trace.all()[0];
    assert_eq!(e.rule_verdict, -1.0);
    assert!(!e.activated);
    let ev = e.evidence.as_ref().unwrap().downcast_ref::<&str>().copied();
    assert_eq!(ev, Some("ev"));
}

// ts/src/__tests__/graph.test.ts "half-force except leaves a partial defeat (counter
// verdict 0 → warrant 1/3)".
#[test]
fn half_force_except_on_counter() {
    let g = Graph::new("half-except");
    let w = g
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap();
    let r = g
        .counter(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap();
    r.attacks(&w).unwrap();
    g.except(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap()
        .attacks_with_force(&r, 0.5)
        .unwrap();
    close(
        g.evaluate_trace(new_ctx().as_ref(), None).unwrap().0,
        1.0 / 3.0,
    );
}

// ts/src/__tests__/graph.test.ts "duration records a per-rule elapsed time alongside
// ruleVerdict".
#[test]
fn duration_with_rule_verdict() {
    let g = Graph::new("duration");
    g.rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((0.5, None)))
        .unwrap();
    let opt = EvalOption {
        duration: true,
        ..EvalOption::default()
    };
    let res = g.evaluate_trace(new_ctx().as_ref(), Some(&opt)).unwrap();
    let e = &res.2[0];
    assert!(e.duration.is_some());
    assert_eq!(e.rule_verdict, 0.5);
    assert_eq!(e.qualifier, 1.0);
}

// ---------------------------------------------------------------------------
// src/__tests__/rule.test.ts
// ---------------------------------------------------------------------------

// ts/src/__tests__/rule.test.ts "rejects more than one value, NaN, and values outside
// [0, 1]": 잘못된 force는 간선을 남기지 않고, 0과 1은 받아들인다. 원본은 defeats 목록을
// 직접 보지만 여기서는 평가로 확인한다(F0 + F1 → S = 1 → verdict 0).
#[test]
fn attacks_force_rejects_then_accepts_bounds() {
    let g = Graph::new("validate");
    let w = g
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap();
    let c = g
        .counter(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap();
    for bad in [f64::NAN, -0.1, 1.1] {
        let err = c.attacks_with_force(&w, bad).unwrap_err();
        assert_eq!(err.kind(), ErrorKind::InvalidArg);
        assert!(err
            .to_string()
            .contains("force must be between 0.0 and 1.0"));
    }
    assert!(g.evaluate_trace(new_ctx().as_ref(), None).is_err());
    c.attacks_with_force(&w, 0.).unwrap();
    assert_eq!(g.evaluate_trace(new_ctx().as_ref(), None).unwrap().0, 1.);
    c.attacks(&w).unwrap();
    assert!(g.evaluate_trace(new_ctx().as_ref(), None).is_err());
}

// ts/src/__tests__/rule.test.ts "accepts values in [0, 1] and returns the rule for
// chaining": qualifier 0과 1. 원본은 메타를 직접 보지만 여기서는 Run trace의 qualifier를 본다.
#[test]
fn qualifier_accepts_bounds() {
    let g = Graph::new("q-ok");
    let r = g
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap();
    let r = r.qualifier(0.0).unwrap();
    assert_eq!(
        g.run(&new_ctx(), None).unwrap().trace.all()[0].qualifier,
        0.0
    );
    r.qualifier(1.0).unwrap();
    assert_eq!(
        g.run(&new_ctx(), None).unwrap().trace.all()[0].qualifier,
        1.0
    );
}

// ts/src/__tests__/rule.test.ts "rejects values below 0 and above 1": 거부된 뒤에도
// 이전 qualifier 0.6이 남는다.
#[test]
fn qualifier_rejects_keeps_previous() {
    let g = Graph::new("q-range");
    let r = g
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap()
        .qualifier(0.6)
        .unwrap();
    for bad in [-0.1, 1.1] {
        let err = r.clone().qualifier(bad).err().unwrap();
        assert_eq!(err.kind(), ErrorKind::InvalidArg);
        assert!(err
            .to_string()
            .contains("qualifier must be between 0.0 and 1.0"));
    }
    assert_eq!(
        g.run(&new_ctx(), None).unwrap().trace.all()[0].qualifier,
        0.6
    );
}

// ---------------------------------------------------------------------------
// src/__tests__/safe-call.test.ts
// ---------------------------------------------------------------------------

// ts/src/__tests__/safe-call.test.ts "passes ctx and specs to the rule function":
// 규칙 함수가 ctx 값(0.5)과 붙인 spec을 받는다.
#[test]
fn passes_ctx_and_specs_to_rule() {
    let seen = Rc::new(RefCell::new(Vec::<String>::new()));
    let s = seen.clone();
    let g = Graph::new("safe-call");
    g.rule(move |ctx: &dyn Context, specs: &[Rc<dyn Spec>]| {
        s.borrow_mut()
            .extend(specs.iter().map(|x| x.spec_name().to_string()));
        let k = ctx
            .get("k")
            .and_then(|v| v.downcast_ref::<f64>().copied())
            .unwrap_or(-1.0);
        Ok((k, None))
    })
    .unwrap()
    .with_spec(TagSpec("s"))
    .unwrap();
    let ctx = new_ctx();
    ctx.set("k", Rc::new(0.5f64));
    let rr = g.run(&ctx, None).unwrap();
    assert_eq!(rr.trace.all()[0].rule_verdict, 0.5);
    assert_eq!(*seen.borrow(), vec!["s".to_string()]);
}
