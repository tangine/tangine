use std::any::Any;
use std::cell::RefCell;
use std::error::Error as StdError;
use std::rc::Rc;

use crate::detect_run_cycle::detect_run_cycle;
use crate::error::{Error, ErrorKind};
use crate::evaluate::{evaluate, Snapshot};
use crate::rule::Rule;
use crate::rule_id::{func_id, short_name};
use crate::trace::Trace;
use crate::types::{
    Context, EvalOption, EvalResult, IntoVerdict, NodeHandler, RuleFunc, RunResult, Spec, Strength,
    TraceEntry,
};

/// 깊이 백스톱.
const RUN_MAX_DEPTH: usize = 64;

type TracedClaim = (f64, Option<Rc<dyn Any>>, Vec<TraceEntry>);
type BoxError = Box<dyn StdError + 'static>;
pub(crate) type RuleFn =
    Rc<dyn Fn(&dyn Context, &[Rc<dyn Spec>]) -> Result<(f64, Option<Rc<dyn Any>>), BoxError>>;
pub(crate) type HandlerFn = Rc<dyn Fn(&TraceEntry, &Trace) -> Result<(), BoxError>>;

pub(crate) struct RuleMeta {
    pub name: String,
    pub fid: String,
    pub quantifier: String,
    pub qualifier: f64,
    pub strength: Strength,
    pub role: String,
    pub specs: Vec<Rc<dyn Spec>>,
    pub func: Option<RuleFn>,
    pub run_on: Option<HandlerFn>,
    pub run_graph: Option<Graph>,
}

/// 공격·배제 간선(규칙 인덱스). 배제 간선은 force를 쓰지 않는다.
#[derive(Clone, Copy)]
pub(crate) struct Edge {
    pub from: usize,
    pub to: usize,
    pub force: f64,
    pub support: bool,
    pub rates: Option<TickRates>,
}

#[derive(Clone, Copy)]
pub(crate) struct TickRates {
    pub base: f64,
    pub growth: f64,
    pub recovery: f64,
    pub floor: f64,
    pub ceiling: f64,
}

pub(crate) struct GraphInner {
    pub name: String,
    pub rules: Vec<RuleMeta>,
    pub defeats: Vec<Edge>,
    pub supersedes: Vec<Edge>,
}

/// 규칙 그래프. 복제하면 같은 그래프를 가리키는 핸들이 하나 더 생긴다.
#[derive(Clone)]
pub struct Graph {
    pub(crate) inner: Rc<RefCell<GraphInner>>,
}

impl Graph {
    /// 이름이 `name`인 빈 그래프를 만든다.
    pub fn new(name: &str) -> Self {
        Graph {
            inner: Rc::new(RefCell::new(GraphInner {
                name: name.to_string(),
                rules: Vec::new(),
                defeats: Vec::new(),
                supersedes: Vec::new(),
            })),
        }
    }

    /// 규칙(warrant)을 등록한다. 강도는 Defeasible.
    pub fn rule<V: IntoVerdict, F: RuleFunc<V>>(&self, f: F) -> Result<Rule, Error> {
        self.register(f, Strength::Defeasible, "rule")
    }

    /// 반박(rebuttal)을 등록한다. 강도는 Defeasible.
    pub fn counter<V: IntoVerdict, F: RuleFunc<V>>(&self, f: F) -> Result<Rule, Error> {
        self.register(f, Strength::Defeasible, "counter")
    }

    /// 예외(exception)를 등록한다. 강도는 Defeater.
    pub fn except<V: IntoVerdict, F: RuleFunc<V>>(&self, f: F) -> Result<Rule, Error> {
        self.register(f, Strength::Defeater, "except")
    }

    fn register<V: IntoVerdict, F: RuleFunc<V>>(
        &self,
        f: F,
        strength: Strength,
        role: &str,
    ) -> Result<Rule, Error> {
        let fid = func_id::<F>();
        let mut g = self.inner.borrow_mut();
        let func: RuleFn = Rc::new(move |ctx, specs| {
            let (v, ev) = f(ctx, specs)?;
            Ok((v.into_verdict(), ev))
        });
        let idx = g.rules.len();
        g.rules.push(RuleMeta {
            name: fid.clone(),
            fid,
            quantifier: String::new(),
            qualifier: 1.0,
            strength,
            role: role.to_string(),
            specs: Vec::new(),
            func: Some(func),
            run_on: None,
            run_graph: None,
        });
        Ok(Rule {
            graph: self.clone(),
            idx,
        })
    }

    /// 단일 결론의 판정값과 근거를 반환한다. `option`이 `None`이면 기본값.
    pub fn evaluate(
        &self,
        ctx: &Rc<dyn Context>,
        option: Option<&EvalOption>,
    ) -> Result<(f64, Option<Rc<dyn Any>>), Error> {
        self.evaluate_ref(ctx.as_ref(), option)
    }

    /// Borrow the current context and publish the successful judgment in this scope.
    pub fn evaluate_ref(
        &self,
        ctx: &dyn Context,
        option: Option<&EvalOption>,
    ) -> Result<(f64, Option<Rc<dyn Any>>), Error> {
        let row = self.evaluate_claim(ctx, resolve_option(option))?;
        Ok((row.verdict, row.evidence))
    }

    /// Return the claim and its trace from the same evaluation.
    pub fn evaluate_trace(
        &self,
        ctx: &dyn Context,
        option: Option<&EvalOption>,
    ) -> Result<TracedClaim, Error> {
        let mut opt = resolve_option(option);
        opt.trace = true;
        let row = self.evaluate_claim(ctx, opt)?;
        Ok((row.verdict, row.evidence, row.trace))
    }

    fn evaluate_claim(&self, ctx: &dyn Context, opt: EvalOption) -> Result<EvalResult, Error> {
        let snap = self.snapshot();
        let results = evaluate(&snap, ctx, opt, false)?.results;
        let name = self.inner.borrow().name.clone();
        let row = results
            .into_iter()
            .next()
            .ok_or_else(|| Error::new(ErrorKind::InvalidArg, "missing claim"))?;
        crate::judgment::publish(ctx, &name, &row);
        Ok(row)
    }

    /// 전 노드를 평가하고 Active 노드(`activated && verdict > 0`)마다 등록 순서로
    /// RunOn 핸들러를 부른 뒤 실행 간선의 하위 그래프를 같은 ctx로 Run한다.
    /// trace·duration은 강제로 끈다.
    pub fn run(
        &self,
        ctx: &Rc<dyn Context>,
        option: Option<&EvalOption>,
    ) -> Result<RunResult, Error> {
        let opt = EvalOption {
            trace: false,
            duration: false,
            ..resolve_option(option)
        };
        detect_run_cycle(self, &|g| {
            crate::evaluate::validate(&g.snapshot(), ctx.as_ref(), opt)
        })?;
        self.run_depth(ctx, opt, 0)
    }

    fn run_depth(
        &self,
        ctx: &Rc<dyn Context>,
        opt: EvalOption,
        depth: usize,
    ) -> Result<RunResult, Error> {
        if depth > RUN_MAX_DEPTH {
            return Err(Error::new(
                ErrorKind::RunDepth,
                format!(
                    "toulmin: run depth exceeded {RUN_MAX_DEPTH} (possible runaway composition)"
                ),
            ));
        }
        let snap = self.snapshot();
        let out = evaluate(&snap, ctx.as_ref(), opt, true)?;

        // 디스패치 전 1회: 전 노드 TraceEntry를 등록 순서로 조립(인덱스 i ↔ rules[i])
        let mut dispatch = Vec::new();
        let mut entries = Vec::new();
        {
            let g = self.inner.borrow();
            for (i, r) in g.rules.iter().enumerate() {
                entries.push(TraceEntry {
                    name: short_name(&r.name),
                    role: r.role.clone(),
                    activated: out.active[i],
                    rule_verdict: out.rule_verdict[i].unwrap_or(-1.0),
                    qualifier: r.qualifier,
                    verdict: out.verdict[i].unwrap_or(0.0),
                    evidence: out.evidence[i].clone(),
                    ground: Some(ctx.clone()),
                    specs: r.specs.clone(),
                    duration: None,
                    excluded: out.excluded[i],
                });
                dispatch.push((r.run_on.clone(), r.run_graph.clone()));
            }
        }
        let tr = Trace::new(entries, ctx.clone());

        for (i, (run_on, run_graph)) in dispatch.into_iter().enumerate() {
            let e = &tr.all()[i];
            if !(e.activated && e.verdict > 0.0) {
                continue; // Active 하나만 발화
            }
            // (a) run_on 핸들러: 먼저
            if let Some(h) = run_on {
                if let Err(cause) = h(e, &tr) {
                    return Err(Error::with_source(
                        ErrorKind::Handler,
                        format!("run_on \"{}\": {cause}", e.name),
                        cause,
                    ));
                }
            }
            // (b) 실행 간선: Active면 하위 그래프 Run(ctx 아래로, depth+1)
            if let Some(sub) = run_graph {
                if let Err(cause) = sub.run_depth(ctx, opt, depth + 1) {
                    let kind = cause.kind();
                    let sub_name = sub.inner.borrow().name.clone();
                    return Err(Error::with_source(
                        kind,
                        format!("run \"{}\" → \"{sub_name}\": {cause}", e.name),
                        Box::new(cause),
                    ));
                }
            }
        }
        Ok(RunResult {
            results: out.results,
            trace: tr,
        })
    }

    pub(crate) fn snapshot(&self) -> Snapshot {
        let g = self.inner.borrow();
        Snapshot {
            names: g.rules.iter().map(|r| r.name.clone()).collect(),
            funcs: g.rules.iter().map(|r| r.func.clone()).collect(),
            quals: g.rules.iter().map(|r| r.qualifier).collect(),
            strengths: g.rules.iter().map(|r| r.strength).collect(),
            roles: g.rules.iter().map(|r| r.role.clone()).collect(),
            specs: g.rules.iter().map(|r| r.specs.clone()).collect(),
            defeats: g.defeats.clone(),
            supersedes: g.supersedes.clone(),
        }
    }

    pub(crate) fn set_run_on<H: NodeHandler>(&self, idx: usize, h: H) {
        self.inner.borrow_mut().rules[idx].run_on = Some(Rc::new(h));
    }
}

fn resolve_option(opt: Option<&EvalOption>) -> EvalOption {
    let mut o = opt.copied().unwrap_or_default();
    if o.duration {
        o.trace = true;
    }
    o
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::context::MapContext;

    fn ctx() -> Rc<dyn Context> {
        Rc::new(MapContext::new())
    }

    fn set_strength(r: &Rule, s: Strength) {
        r.graph.inner.borrow_mut().rules[r.idx].strength = s;
    }

    // Python test_graph.py: strict 규칙은 공격을 모두 무시한다.
    #[test]
    fn strict_ignores_attackers() {
        let g = Graph::new("t");
        let w = g
            .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((0.5, None)))
            .unwrap();
        let c = g
            .counter(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
            .unwrap();
        let x = g
            .except(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
            .unwrap();
        c.attacks(&w).unwrap();
        x.attacks(&w).unwrap();
        set_strength(&w, Strength::Strict);
        let r = g
            .evaluate_claim(ctx().as_ref(), Default::default())
            .unwrap();
        assert!((r.applicability - 0.75).abs() < 1e-12);
        assert!((r.verdict - 0.5).abs() < 1e-12);
    }

    // TS: strict + qualifier 0.9 → 0.8, applicability 1.
    #[test]
    fn strict_with_qualifier() {
        let g = Graph::new("t");
        let w = g
            .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
            .unwrap()
            .qualifier(0.9)
            .unwrap();
        let c = g
            .counter(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
            .unwrap();
        c.attacks(&w).unwrap();
        set_strength(&w, Strength::Strict);
        let r = g
            .evaluate_claim(ctx().as_ref(), Default::default())
            .unwrap();
        assert!((r.verdict - 0.8).abs() < 1e-12);
        assert!((r.applicability - 1.0).abs() < 1e-12);
    }

    // TS: role이 except로 등록된 노드는 강도를 바꿔도 게이트로 작동한다.
    #[test]
    fn except_role_gates_even_if_strength_changed() {
        let g = Graph::new("t");
        let w = g
            .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
            .unwrap();
        let x = g
            .except(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
            .unwrap();
        x.attacks(&w).unwrap();
        set_strength(&x, Strength::Defeasible);
        let r = g
            .evaluate_claim(ctx().as_ref(), Default::default())
            .unwrap();
        assert!((r.verdict + 1.0).abs() < 1e-12);
        assert!(r.applicability.abs() < 1e-12);
    }

    // TS: 함수가 없는 노드는 -1, rule_verdict -1.
    #[test]
    fn missing_func_is_not_applicable() {
        let g = Graph::new("t");
        let w = g
            .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
            .unwrap();
        let c = g
            .counter(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
            .unwrap();
        c.attacks(&w).unwrap();
        g.inner.borrow_mut().rules[c.idx].func = None;
        let r = g
            .evaluate_claim(ctx().as_ref(), Default::default())
            .unwrap();
        assert!((r.verdict - 1.0).abs() < 1e-12);
        let rr = g.run(&ctx(), None).unwrap();
        let e = &rr.trace.all()[1];
        assert!(!e.activated);
        assert_eq!(e.rule_verdict, -1.0);
    }

    // Python test_supersedes.py: strict 배제자는 예외 게이트를 무시하고 배제한다.
    #[test]
    fn strict_superseder_ignores_exception_gate() {
        let g = Graph::new("vip");
        let general = g
            .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((1.0, None)))
            .unwrap();
        let vip = g
            .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((1.0, None)))
            .unwrap();
        vip.supersedes(&general).unwrap();
        vip.attacks(&general).unwrap();
        g.except(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
            .unwrap()
            .attacks(&vip)
            .unwrap();
        set_strength(&vip, Strength::Strict);
        let rr = g.run(&ctx(), None).unwrap();
        assert!(rr.trace.all()[general.idx].excluded);
    }
}
