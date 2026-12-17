//! C 포트(c/tests/test_*.c)의 시험 중 Python 시험이 다루지 않는 경우를 옮긴 것.
//! 허용 오차는 원본을 따른다: 기본 시험 1e-9, 공식 시험 1e-12.

use std::any::Any;
use std::cell::Cell;
use std::error::Error as StdError;
use std::fmt;
use std::rc::Rc;

use toulmin::{
    no_result, verdict_above, verdict_at_most, verdict_between, Context, ErrorKind, EvalOption,
    Graph, MapContext, Spec, Trace, TraceEntry,
};

type Out<V> = Result<(V, Option<Rc<dyn Any>>), Box<dyn StdError>>;

fn new_ctx() -> Rc<dyn Context> {
    Rc::new(MapContext::new())
}

fn trace_opt() -> EvalOption {
    EvalOption {
        trace: true,
        ..EvalOption::default()
    }
}

fn near(got: f64, want: f64, eps: f64) {
    assert!(
        (got - want).abs() < eps,
        "got {got}, want {want} (eps {eps})"
    );
}

/// C의 (fn, user_data) 구별 대신 쓰는 태그 spec.
#[derive(Debug)]
struct Tag(&'static str);

impl Spec for Tag {
    fn spec_name(&self) -> &str {
        self.0
    }
    fn validate(&self) -> Result<(), Box<dyn StdError>> {
        Ok(())
    }
}

fn always_true(_: &dyn Context, _: &[Rc<dyn Spec>]) -> Out<bool> {
    Ok((true, None))
}

fn other_fn(_: &dyn Context, _: &[Rc<dyn Spec>]) -> Out<bool> {
    Ok((false, None))
}

fn ra_fn(_: &dyn Context, _: &[Rc<dyn Spec>]) -> Out<bool> {
    Ok((true, None))
}

fn rb_fn(_: &dyn Context, _: &[Rc<dyn Spec>]) -> Out<bool> {
    Ok((true, None))
}

fn toulmin_fn(_: &dyn Context, _: &[Rc<dyn Spec>]) -> Out<bool> {
    Ok((true, None))
}

fn vv_one(_: &dyn Context, _: &[Rc<dyn Spec>]) -> Out<f64> {
    Ok((1.0, None))
}

fn vb_true(_: &dyn Context, _: &[Rc<dyn Spec>]) -> Out<bool> {
    Ok((true, None))
}

/// 규칙 ID(spec 없음)의 짧은 이름: 마지막 `::` 뒤.
fn short(id: &str) -> String {
    id.rsplit("::").next().unwrap().to_string()
}

// ---------------------------------------------------------------------------
// test_verdict.c
// ---------------------------------------------------------------------------

// c/tests/test_verdict.c test_verdict_range: warrant 자신의 범위 밖·NaN verdict는
// evaluate(trace 켬·끔)와 run 모두 Rule 오류.
#[test]
fn verdict_range_self() {
    for bad in [1.5, -1.0001, f64::NAN, f64::INFINITY] {
        for trace in [false, true] {
            let g = Graph::new("range");
            g.rule(move |_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((bad, None)))
                .unwrap();
            let ctx = new_ctx();
            let opt = EvalOption {
                trace,
                ..EvalOption::default()
            };
            let err = g.evaluate(&ctx, Some(&opt)).unwrap_err();
            assert_eq!(err.kind(), ErrorKind::Rule);
            let msg = err.to_string();
            assert!(msg.contains("out of range [-1, 1]"), "{msg}");
            assert!(msg.contains("rule verdict"), "{msg}");

            let err = g.run(&ctx, None).unwrap_err();
            assert_eq!(err.kind(), ErrorKind::Rule);
        }
    }
}

// c/tests/test_verdict.c test_verdict_range: 공격자(verdict 2.0)의 범위 오류도 전파된다.
#[test]
fn verdict_range_attacker() {
    let g = Graph::new("range-attacker");
    let w = g
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((1.0, None)))
        .unwrap();
    let c = g
        .counter(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((2.0, None)))
        .unwrap();
    c.attacks(&w).unwrap();
    let err = g.evaluate(&new_ctx(), None).unwrap_err();
    assert_eq!(err.kind(), ErrorKind::Rule);
}

// c/tests/test_verdict.c test_except_gate: bool 예외 w ← c ← d(Except).
// 강도 0.5면 c 적용도 0.5 → c verdict 0 → w = 1/3. 강도 1이면 w = 1.
#[test]
fn except_gate_bool_except_force() {
    for full in [false, true] {
        let g = Graph::new("bool-except");
        let w = g
            .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
            .unwrap();
        let c = g
            .counter(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
            .unwrap();
        let d = g
            .except(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
            .unwrap();
        c.attacks(&w).unwrap();
        if full {
            d.attacks(&c).unwrap();
        } else {
            d.attacks_with_force(&c, 0.5).unwrap();
        }
        let r = recorded(&g, &new_ctx(), None);

        near(r.verdict, if full { 1.0 } else { 1.0 / 3.0 }, 1e-12);
        assert_eq!(r.applicability, 1.0); // w 자신은 예외에 맞지 않음
    }
}

// c/tests/test_verdict.c test_attack_force: attacks == attacks_with_force(…, 1.0)
// (비트 단위). w(v 1) ← c(v 0.5, counter), d(v 1, q 0.3, except) → verdict -0.2.
#[test]
fn attack_force_default_equals_explicit() {
    let mut got = [0.0; 2];
    for (variant, slot) in got.iter_mut().enumerate() {
        let g = Graph::new("default");
        let w = g
            .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((1.0, None)))
            .unwrap();
        let c = g
            .counter(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((0.5, None)))
            .unwrap();
        let d = g
            .except(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((1.0, None)))
            .unwrap()
            .qualifier(0.3)
            .unwrap();
        if variant == 0 {
            c.attacks(&w).unwrap();
            d.attacks(&w).unwrap();
        } else {
            c.attacks_with_force(&w, 1.0).unwrap();
            d.attacks_with_force(&w, 1.0).unwrap();
        }
        let r = recorded(&g, &new_ctx(), None);
        *slot = r.verdict;
    }
    assert_eq!(got[0].to_bits(), got[1].to_bits());
    // d: q 0.3 → v_d = -0.4 → x = 0.3; c: x = 0.75. a_eff 0.7, raw 0.7/1.75 = 0.4 → -0.2
    near(got[0], -0.2, 1e-12);
}

// c/tests/test_verdict.c test_attack_force: NaN·-0.1·1.1 force는 InvalidArg.
// C는 빌더 오류를 래치해 evaluate가 TOULMIN_ERR_BUILDER를 내지만, Rust에는 래치가 없고
// 간선만 추가되지 않는다. 그래서 c는 공격자가 아니라 warrant로 남고, evaluate는
// 공격 없는 두 warrant(verdict 1)를 낸다.
#[test]
fn attack_force_rejects_bad() {
    for bad in [f64::NAN, -0.1, 1.1] {
        let g = Graph::new("force-bad");
        let w = g
            .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((1.0, None)))
            .unwrap();
        let c = g
            .counter(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((1.0, None)))
            .unwrap();
        let err = c.attacks_with_force(&w, bad).unwrap_err();
        assert_eq!(err.kind(), ErrorKind::InvalidArg);
        assert!(err
            .to_string()
            .contains("force must be between 0.0 and 1.0"));
        assert!(g.evaluate(&new_ctx(), None).is_err());
    }
}

// c/tests/test_verdict.c test_attack_force: 경계 0·1은 합법, 다른 graph는 InvalidArg.
#[test]
fn attack_force_bounds_and_cross_graph() {
    let g = Graph::new("force-ok");
    let g2 = Graph::new("other");
    let w = g
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((1.0, None)))
        .unwrap();
    let c = g
        .counter(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((1.0, None)))
        .unwrap();
    let x = g2
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((1.0, None)))
        .unwrap();
    c.attacks_with_force(&w, 0.0).unwrap();
    c.attacks_with_force(&w, 1.0).unwrap();
    assert_eq!(
        x.attacks_with_force(&w, 0.5).unwrap_err().kind(),
        ErrorKind::InvalidArg
    );
    assert!(g.evaluate(&new_ctx(), None).is_err());
}

// c/tests/test_verdict.c test_trace_rule_verdict: Evaluate trace w(v 0.5) ← c(v 0).
// 엔트리마다 규칙 자신의 v, 0은 Active. a 0.75, S 0.5 → raw 0.5 → verdict 0.
#[test]
fn trace_rule_verdict_evaluate() {
    let g = Graph::new("trace-v");
    let w = g
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((0.5, None)))
        .unwrap();
    let c = g
        .counter(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((0.0, None)))
        .unwrap();
    c.attacks(&w).unwrap();
    let r = recorded(&g, &new_ctx(), Some(&trace_opt()));

    let t = &r.trace;
    assert_eq!(t.len(), 2);
    assert_eq!(t[0].rule_verdict, 0.5);
    assert!(t[0].activated);
    assert_eq!(t[1].rule_verdict, 0.0);
    assert!(t[1].activated);
    near(r.verdict, 0.0, 1e-12);
}

// c/tests/test_verdict.c test_trace_rule_verdict: Run trace는 전 노드 rule_verdict,
// Active(v > -1 && verdict > 0)만 발화.
#[test]
fn trace_rule_verdict_run() {
    let fired = Rc::new(Cell::new(0));
    let g = Graph::new("run-v");
    let (f1, f2, f3) = (fired.clone(), fired.clone(), fired.clone());
    let a = g
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((0.5, None)))
        .unwrap()
        .run_on(move |_: &TraceEntry, _: &Trace| {
            f1.set(f1.get() + 1);
            Ok(())
        });
    let b = g
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((0.0, None)))
        .unwrap()
        .run_on(move |_: &TraceEntry, _: &Trace| {
            f2.set(f2.get() + 1);
            Ok(())
        });
    let c = g
        .except(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((-1.0, None)))
        .unwrap()
        .run_on(move |_: &TraceEntry, _: &Trace| {
            f3.set(f3.get() + 1);
            Ok(())
        });
    b.attacks_with_force(&a, 0.25).unwrap();
    c.attacks_with_force(&a, 0.25).unwrap();
    let rr = g.run(&new_ctx(), None).unwrap();
    assert_eq!(fired.get(), 1);
    let all = rr.trace.all();
    assert_eq!(all.len(), 3);
    assert_eq!(all[0].rule_verdict, 0.5);
    assert_eq!(all[1].rule_verdict, 0.0);
    assert!(all[1].activated);
    assert_eq!(all[2].rule_verdict, -1.0);
    assert!(!all[2].activated);
    assert_eq!(all[2].role, "except");
    assert_eq!(rr.results.len(), 1);
    assert_eq!(rr.results[0].applicability, 0.75);
    assert_eq!(all[1].verdict, 0.0);
}

// c/tests/test_verdict.c test_verdict_register: 같은 함수를 역할만 바꿔 다시 등록하면
// 중복이고, 다른 함수(bool 규칙)는 별개 정체성이다.
#[test]
fn verdict_register_duplicate_across_roles() {
    let g = Graph::new("reg");
    g.rule(vv_one).unwrap();
    g.counter(vv_one).unwrap();
    let err = g.evaluate(&new_ctx(), None).unwrap_err();
    assert_eq!(err.kind(), ErrorKind::Duplicate);
    assert!(err.to_string().contains("duplicate"));
    g.rule(vb_true).unwrap();
}

// ---------------------------------------------------------------------------
// test_evaluate.c — 모두 Python 시험과 같다(보고서 참조).
// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// test_graph.c
// ---------------------------------------------------------------------------

#[derive(Debug)]
struct StubSpec {
    v: i32,
}

impl Spec for StubSpec {
    fn spec_name(&self) -> &str {
        "StubSpec"
    }
    fn validate(&self) -> Result<(), Box<dyn StdError>> {
        if self.v < 0 {
            return Err(Box::new(Invalid));
        }
        Ok(())
    }
}

#[derive(Debug)]
struct BadSpec;

#[derive(Debug)]
struct Invalid;

impl fmt::Display for Invalid {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.write_str("bad spec")
    }
}

impl StdError for Invalid {}

impl Spec for BadSpec {
    fn spec_name(&self) -> &str {
        "StubSpec"
    }
    fn validate(&self) -> Result<(), Box<dyn StdError>> {
        Err(Box::new(Invalid))
    }
}

// c/tests/test_graph.c test_register_and_duplicate: 같은 함수 재등록은 중복,
// 구별자(C의 user_data, Rust의 spec)가 다르면 별개, 다른 함수도 별개.
#[test]
fn register_and_duplicate() {
    let g = Graph::new("test");
    g.rule(always_true).unwrap();
    g.rule(always_true).unwrap();
    let err = g.evaluate(&new_ctx(), None).unwrap_err();
    assert_eq!(err.kind(), ErrorKind::Duplicate);
    assert!(err.to_string().contains("duplicate"));
    // 원본은 user_data를 달리해 counter로 등록한다. Rust에서는 같은 함수 타입이 같은
    // 그래프에 한 번만 등록되므로 별개 함수로 등록한 뒤 spec으로 구별자를 붙인다.
    g.counter(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap()
        .with_spec(Tag("tag"))
        .unwrap();
    g.except(other_fn).unwrap();
}

// c/tests/test_graph.c test_with_changes_id: with_spec은 규칙 ID를 바꾸고 spec 정체성을 담는다.
#[test]
fn with_changes_id() {
    let g = Graph::new("test");
    let r = g.rule(always_true).unwrap();
    let before = r.id();
    let r = r.with_spec(StubSpec { v: 1 }).unwrap();
    let after = r.id();
    assert_ne!(before, after);
    assert!(
        after.contains(&format!("{:?}", StubSpec { v: 1 })),
        "{after}"
    );
}

// c/tests/test_graph.c test_with_deferred_errors: validate 실패는 InvalidArg이고
// spec을 붙이지 않는다(C는 빌더 오류로 래치).
#[test]
fn with_validate_failure() {
    let g = Graph::new("test");
    let r = g.rule(always_true).unwrap();
    let before = r.id();
    let err = r.clone().with_spec(BadSpec).err().unwrap();
    assert_eq!(err.kind(), ErrorKind::InvalidArg);
    assert_eq!(r.id(), before);
}

// c/tests/test_graph.c test_attacks: 유효 간선은 Ok, 다른 그래프와의 간선은 InvalidArg.
#[test]
fn attacks_cross_graph() {
    let g = Graph::new("test");
    let a = g.rule(always_true).unwrap();
    let b = g.counter(other_fn).unwrap();
    b.attacks(&a).unwrap();
    let g2 = Graph::new("other");
    let c = g2.rule(always_true).unwrap();
    assert_eq!(a.attacks(&c).unwrap_err().kind(), ErrorKind::InvalidArg);
}

// ---------------------------------------------------------------------------
// test_trace.c
// ---------------------------------------------------------------------------

// c/tests/test_trace.c test_trace_entries: Evaluate trace 엔트리 필드 — specs 없음,
// qualifier 1, ground 없음(Evaluate 경로), duration 끔, warrant가 먼저.
#[test]
fn trace_entries_fields() {
    let g = Graph::new("test");
    let w = g
        .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap();
    let r = g
        .counter(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
        .unwrap();
    r.attacks(&w).unwrap();
    let res = recorded(&g, &new_ctx(), Some(&trace_opt()));

    near(res.verdict, 0.0, 1e-9);
    let t = &res.trace;
    assert_eq!(t.len(), 2);
    assert_eq!(t[0].role, "rule");
    assert_eq!(t[1].role, "counter");
    assert!(t[0].activated);
    assert!(t[1].activated);
    assert!(t[0].specs.is_empty());
    near(t[0].qualifier, 1.0, 1e-9);
    assert!(t[0].ground.is_none());
    assert!(t[0].duration.is_none());
}

// ---------------------------------------------------------------------------
// test_map_context.c
// ---------------------------------------------------------------------------

// c/tests/test_map_context.c test_map_context: 미존재 키, set/get 같은 값, 재설정은 갱신,
// 여러 키 공존.
#[test]
fn map_context() {
    let ctx = MapContext::new();
    assert!(ctx.get("missing").is_none());
    let a: Rc<dyn Any> = Rc::new(42i32);
    ctx.set("age", a.clone());
    assert!(Rc::ptr_eq(&ctx.get("age").unwrap(), &a));
    assert!(ctx.get("name").is_none());
    let b: Rc<dyn Any> = Rc::new(7i32);
    ctx.set("age", b.clone());
    assert!(Rc::ptr_eq(&ctx.get("age").unwrap(), &b));
    let nm: Rc<dyn Any> = Rc::new("toulmin");
    ctx.set("name", nm.clone());
    assert!(Rc::ptr_eq(&ctx.get("name").unwrap(), &nm));
    assert!(Rc::ptr_eq(&ctx.get("age").unwrap(), &b));
}

// ---------------------------------------------------------------------------
// test_run.c
// ---------------------------------------------------------------------------

// c/tests/test_run.c test_run_on_active_only: w(Active)와 w2(counter에 패배, verdict 0)
// — w의 핸들러만 발화.
#[test]
fn run_on_active_only() {
    let g = Graph::new("g");
    let w_ran = Rc::new(Cell::new(false));
    let w2_ran = Rc::new(Cell::new(false));
    let (a, b) = (w_ran.clone(), w2_ran.clone());
    let w = g.rule(ra_fn).unwrap();
    let w2 = g.rule(rb_fn).unwrap();
    let c = g.counter(toulmin_fn).unwrap();
    c.attacks(&w2).unwrap();
    w2.attacks_with_force(&w, 0.0).unwrap();
    w.run_on(move |_: &TraceEntry, _: &Trace| {
        a.set(true);
        Ok(())
    });
    w2.run_on(move |_: &TraceEntry, _: &Trace| {
        b.set(true);
        Ok(())
    });
    g.run(&new_ctx(), None).unwrap();
    assert!(w_ran.get());
    assert!(!w2_ran.get());
}

// c/tests/test_run.c test_run_trace_fields: 전 노드 trace(비활성 포함), ground == ctx
// (같은 포인터), duration 없음, 이름으로 조회.
#[test]
fn run_trace_fields() {
    let g = Graph::new("g");
    let w = g.rule(ra_fn).unwrap();
    let w2 = g.rule(rb_fn).unwrap();
    let c = g.counter(toulmin_fn).unwrap();
    c.attacks(&w2).unwrap();
    w2.attacks_with_force(&w, 0.0).unwrap();
    let ctx = new_ctx();
    let rr = g.run(&ctx, None).unwrap();
    let tr = &rr.trace;
    let all = tr.all();
    assert_eq!(all.len(), 3);
    assert!(Rc::ptr_eq(tr.ctx(), &ctx));
    for e in all {
        assert!(Rc::ptr_eq(e.ground.as_ref().unwrap(), &ctx));
        assert!(e.duration.is_none());
    }
    let we = tr.get(&short(&w.id())).unwrap();
    near(we.verdict, 1.0, 1e-9);
    let w2e = tr.get(&short(&w2.id())).unwrap();
    assert!(w2e.activated);
    near(w2e.verdict, 0.0, 1e-9);
    assert!(tr.get("no-such-node").is_none());
}

// c/tests/test_run.c test_run_handler_error: 실패 핸들러는 TOULMIN_ERR_HANDLER(= ErrorKind::Handler).
#[test]
fn run_handler_error() {
    let g = Graph::new("g");
    g.rule(ra_fn)
        .unwrap()
        .run_on(|_: &TraceEntry, _: &Trace| Err("handler failed".into()));
    let err = g.run(&new_ctx(), None).unwrap_err();
    assert_eq!(err.kind(), ErrorKind::Handler);
}

// c/tests/test_run.c test_run_depth_guard: 66개 그래프 선형 사슬(순환 없음) → RunDepth.
#[test]
fn run_depth_guard() {
    const N: usize = 66;
    let gs: Vec<Graph> = (0..N).map(|_| Graph::new("chain")).collect();
    for i in 0..N {
        let r = gs[i].rule(ra_fn).unwrap();
        if i + 1 < N {
            r.run(&gs[i + 1]);
        }
    }
    let err = gs[0].run(&new_ctx(), None).unwrap_err();
    assert_eq!(err.kind(), ErrorKind::RunDepth);
}

// ---------------------------------------------------------------------------
// test_expectations.c
// ---------------------------------------------------------------------------

fn ew_fn(_: &dyn Context, _: &[Rc<dyn Spec>]) -> Out<bool> {
    Ok((true, None))
}

fn er_fn(_: &dyn Context, _: &[Rc<dyn Spec>]) -> Out<bool> {
    Ok((true, None))
}

fn ed_fn(_: &dyn Context, _: &[Rc<dyn Spec>]) -> Out<bool> {
    Ok((true, None))
}

fn eoff_fn(_: &dyn Context, _: &[Rc<dyn Spec>]) -> Out<bool> {
    Ok((false, None))
}

// c/tests/test_expectations.c test_expectations: 실제 그래프 결과(verdict 1, 1/3, 0건)에
// 기대값을 적용한다.
#[test]
fn expectations_on_graph_results() {
    let ctx = new_ctx();

    let g1 = Graph::new("v1");
    g1.rule(ew_fn).unwrap();
    let res_v1 = g1.run(&ctx, None).unwrap().results;
    assert!(verdict_above(0.5)(&res_v1).is_ok());
    assert!(verdict_at_most(0.5)(&res_v1).is_err());
    assert!(verdict_between(0.9, 1.1)(&res_v1).is_ok());
    assert!(no_result()(&res_v1).is_err());

    // 보상 사슬 w ← r ← d(반 강도 Except): r verdict 0 → w = 1/3
    let g13 = Graph::new("v13");
    let w = g13.rule(ew_fn).unwrap();
    let r = g13.counter(er_fn).unwrap();
    let d = g13.except(ed_fn).unwrap();
    r.attacks(&w).unwrap();
    d.attacks_with_force(&r, 0.5).unwrap();
    let res_v13 = g13.run(&ctx, None).unwrap().results;
    assert!(verdict_between(0.0, 0.5)(&res_v13).is_ok());
    assert!(verdict_above(0.5)(&res_v13).is_err());

    let ge = Graph::new("empty");
    ge.rule(eoff_fn).unwrap();
    let res_empty = ge.run(&ctx, None).unwrap().results;
    assert!(no_result()(&res_empty).is_ok());
    assert!(verdict_above(0.0)(&res_empty).is_err());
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
