use crate::{Error, ErrorKind, EvalOption, Graph, MapContext, TickEdgeTrace, TickTrace};
use std::{
    any::Any,
    collections::{HashMap, HashSet},
    rc::Rc,
};

use crate::{path::AnyMap, Context, EvalResult};

/// Publish a detached snapshot after successful evaluation. Evidence keeps its
/// original type and identity. No graph is re-evaluated to obtain this record.
pub(crate) fn publish(ctx: &dyn Context, name: &str, result: &EvalResult) {
    let record = record(result.verdict, vec![result.clone()]);
    if let Some(local) = ctx.judgment_context() {
        local.store_judgment(ctx, name, record);
        return;
    }
    // Foreign contexts own their own storage. Copy before inserting so a
    // scope with a parent cannot publish into its parent's map by accident.
    let mut index = ctx
        .get("judgments")
        .and_then(|v| v.downcast_ref::<AnyMap>().cloned())
        .unwrap_or_default();
    index.insert(name.to_owned(), record);
    ctx.set("judgments", Rc::new(index));
}

fn record(verdict: f64, rows: Vec<EvalResult>) -> Rc<dyn Any> {
    Rc::new(AnyMap::from([
        ("verdict".into(), Rc::new(verdict) as Rc<dyn Any>),
        ("results".into(), Rc::new(rows)),
    ]))
}

struct TickContext<'a> {
    parent: &'a dyn Context,
    local: MapContext,
    snapshot: Rc<AnyMap>,
}

impl Context for TickContext<'_> {
    fn get(&self, key: &str) -> Option<Rc<dyn Any>> {
        self.local.get(key).or_else(|| {
            if key == "judgments" {
                Some(self.snapshot.clone() as Rc<dyn Any>)
            } else {
                self.parent.get(key)
            }
        })
    }
    fn set(&self, key: &str, value: Rc<dyn Any>) {
        self.local.set(key, value)
    }
    fn judgment_context(&self) -> Option<&MapContext> {
        Some(&self.local)
    }
}

fn invalid(msg: &str) -> Error {
    Error::new(ErrorKind::InvalidArg, msg.to_owned())
}

/// 한 틱의 일반 판정과 종료 판정을 순서대로 계산한다. 각 단계는 같은
/// 스냅샷을 읽으며 모든 판정이 성공한 뒤에만 결과를 공개한다.
pub fn tick(
    ctx: &dyn Context,
    graphs: &[Graph],
    stops: &[Graph],
    options: &HashMap<String, EvalOption>,
) -> Result<HashMap<String, EvalResult>, Error> {
    if graphs.is_empty() || stops.is_empty() {
        return Err(invalid("tick requires claims and stops"));
    }
    let mut snapshot = match ctx.get("judgments") {
        Some(v) => v
            .downcast::<AnyMap>()
            .map_err(|_| invalid("invalid tick judgments"))?,
        None => Rc::new(AnyMap::new()),
    };
    let mut names = HashSet::new();
    for graph in graphs.iter().chain(stops) {
        let name = graph.inner.borrow().name.clone();
        if name.is_empty() || !names.insert(name.clone()) {
            return Err(invalid("tick requires distinct named graphs"));
        }
        Rc::make_mut(&mut snapshot)
            .entry(name)
            .or_insert_with(|| record(0., vec![]));
    }
    if options.keys().any(|k| !names.contains(k)) {
        return Err(invalid("unknown tick graph"));
    }
    let mut results = HashMap::new();
    for phase in [graphs, stops] {
        results.clear();
        for graph in phase {
            let name = graph.inner.borrow().name.clone();
            let mut opt = options.get(&name).copied().unwrap_or_default();
            opt.trace |= opt.duration;
            let local = TickContext {
                parent: ctx,
                local: MapContext::new(),
                snapshot: snapshot.clone(),
            };
            let prior = snapshot[&name]
                .downcast_ref::<AnyMap>()
                .ok_or_else(|| invalid("invalid prior judgment"))?;
            results.insert(name, tick_claim(graph, &local, opt, prior)?);
        }
        for (name, row) in &results {
            Rc::make_mut(&mut snapshot)
                .insert(name.clone(), record(row.verdict, vec![row.clone()]));
        }
    }
    if let Some(local) = ctx.judgment_context() {
        for name in names {
            local.store_judgment(ctx, &name, snapshot[&name].clone());
        }
    } else {
        ctx.set("judgments", snapshot);
    }
    Ok(results)
}

fn tick_claim(
    graph: &Graph,
    ctx: &dyn Context,
    opt: EvalOption,
    prior: &AnyMap,
) -> Result<EvalResult, Error> {
    let mut snap = graph.snapshot();
    let adaptive = snap.defeats.iter().any(|e| e.rates.is_some());
    let prev = prior
        .get("results")
        .and_then(|v| v.downcast_ref::<Vec<EvalResult>>())
        .and_then(|rows| rows.first())
        .filter(|r| r.next_forces.len() == snap.defeats.len());
    if let Some(row) = prev {
        for (edge, force) in snap.defeats.iter_mut().zip(&row.next_forces) {
            if edge
                .rates
                .is_some_and(|r| r.growth != 0. || r.recovery != 0.)
            {
                edge.force = *force;
            }
        }
    }
    let mut out = crate::evaluate::evaluate(&snap, ctx, opt, false)?;
    let mut row = out
        .results
        .pop()
        .ok_or_else(|| invalid("missing tick claim"))?;
    if !adaptive && opt.retention == 0. {
        return Ok(row);
    }
    let previous = prior
        .get("verdict")
        .and_then(|v| v.downcast_ref::<f64>())
        .copied()
        .unwrap_or_default();
    let raw = row.verdict;
    row.verdict = opt.retention * previous + (1. - opt.retention) * raw;
    if opt.trace {
        row.tick_trace = Some(TickTrace {
            previous,
            raw,
            retained: row.verdict,
            edges: vec![],
        });
    }
    if !adaptive {
        return Ok(row);
    }
    for edge in &snap.defeats {
        let current = edge.force;
        let Some(rate) = edge.rates.filter(|r| r.growth != 0. || r.recovery != 0.) else {
            row.next_forces.push(current);
            continue;
        };
        let activation = out.verdict[edge.from].unwrap_or_default().max(0.);
        let next = (current * (1. + rate.growth * activation)
            + rate.recovery * (rate.base - current))
            .clamp(rate.floor, rate.ceiling);
        row.next_forces.push(next);
        if let Some(trace) = &mut row.tick_trace {
            trace.edges.push(TickEdgeTrace {
                source: snap.names[edge.from].clone(),
                target: snap.names[edge.to].clone(),
                base: rate.base,
                current,
                activation,
                next,
            });
        }
    }
    Ok(row)
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::{path::read_ref, Graph, MapContext, Spec};
    fn field(ctx: &dyn Context, name: &str, key: &str) -> Rc<dyn Any> {
        read_ref(ctx, &["judgments".into(), name.into(), key.into()]).unwrap()
    }

    fn read(ctx: &dyn Context, name: &str) -> f64 {
        *field(ctx, name, "verdict").downcast_ref::<f64>().unwrap()
    }
    fn claim(name: &str, source: &'static str, add: f64) -> Graph {
        let g = Graph::new(name);
        g.rule(move |ctx: &dyn Context, _: &[Rc<dyn Spec>]| {
            ctx.set("local", Rc::new(true));
            Ok((read(ctx, source) + add, None))
        })
        .unwrap();
        g
    }

    #[test]
    fn tick_is_synchronous_and_atomic() {
        let a = claim("a", "b", 0.25);
        let b = claim("b", "a", 0.5);
        let stops = [claim("stop", "a", 0.), claim("other", "stop", 0.)];
        for graphs in [[a.clone(), b.clone()], [b, a]] {
            let ctx = MapContext::new();
            let bad = HashMap::from([(
                "stop".into(),
                EvalOption {
                    retention: 1.1,
                    ..Default::default()
                },
            )]);
            assert!(tick(&ctx, &graphs, &stops, &bad).is_err());
            assert!(ctx.get("judgments").is_none() && ctx.get("local").is_none());
            for want in [[0.25, 0.5, 0.25, 0.], [0.75, 0.75, 0.75, 0.25]] {
                let out = tick(&ctx, &graphs, &stops, &HashMap::new()).unwrap();
                assert_eq!(
                    [
                        read(&ctx, "a"),
                        read(&ctx, "b"),
                        out["stop"].verdict,
                        out["other"].verdict
                    ],
                    want
                );
            }
        }
    }

    #[test]
    fn tick_compounds_and_retains() {
        for (grow, bound, recovery, want) in [
            (false, None, 0., vec![0.5, 0.4, 0.32, 0.256]),
            (false, None, 0.1, vec![0.5, 0.4, 0.33, 0.281]),
            (false, Some(0.35), 0., vec![0.5, 0.4, 0.35, 0.35]),
            (true, None, 0., vec![0.5, 0.6, 0.72, 0.864, 1.0368, 1.24416]),
            (true, None, 0., vec![1., 1.2, 1.44, 1.728, 2., 2.]),
            (true, Some(1.3), 0., vec![1., 1.2, 1.3, 1.3]),
            (true, Some(0.7), 0., vec![0.5, 0.6, 0.7, 0.7]),
        ] {
            let g = Graph::new("g");
            let target = g
                .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((0., None)))
                .unwrap();
            let source = g
                .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((1., None)))
                .unwrap();
            assert!(source.weaken(&target, 0., 0., None).is_err());
            let base = want[0];
            source.supports_with_force(&target, base).unwrap();
            assert!(source.strengthen(&target, 0.2, 0., Some(2.01)).is_err());
            assert!(source
                .strengthen(&target, 0.2, 0., Some(base - 0.01))
                .is_err());
            assert!(source.weaken(&target, 0.2, 0., Some(base + 0.01)).is_err());
            if grow {
                source.strengthen(&target, 0.2, recovery, bound).unwrap();
            } else {
                source.weaken(&target, 0.2, recovery, bound).unwrap();
            }
            assert!(source.weaken(&target, 0., 0., None).is_err());
            for trace in [true, false] {
                let ctx = MapContext::new();
                let mut prev = 0.;
                let opt = HashMap::from([(
                    "g".into(),
                    EvalOption {
                        retention: 0.6,
                        trace,
                        ..Default::default()
                    },
                )]);
                let stops = [claim("stop", "g", 0.)];
                for &w in &want {
                    tick(&ctx, std::slice::from_ref(&g), &stops, &opt).unwrap();
                    let rows = field(&ctx, "g", "results")
                        .downcast::<Vec<EvalResult>>()
                        .unwrap();
                    let row = &rows[0];
                    prev = 0.6 * prev + 0.4 * w / (1. + w);
                    assert!((row.verdict - prev).abs() < 1e-12);
                    assert_eq!(row.tick_trace.is_some(), trace);
                    if let Some(t) = &row.tick_trace {
                        assert!((t.edges[0].current - w).abs() < 1e-12);
                        assert_eq!(t.retained, row.verdict);
                    }
                }
                assert!((g.evaluate_ref(&ctx, None).unwrap().0 - base / (1. + base)).abs() < 1e-12);
            }
        }
    }

    #[test]
    fn strengthened_exception_gate_stays_nonnegative() {
        let g = Graph::new("g");
        let target = g
            .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((1., None)))
            .unwrap();
        let source = g
            .except(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((1., None)))
            .unwrap();
        source.attacks(&target).unwrap();
        source.strengthen(&target, 0.2, 0., None).unwrap();
        let ctx = MapContext::new();
        let stops = [claim("stop", "g", 0.)];
        let options = HashMap::from([(
            "g".into(),
            EvalOption {
                trace: true,
                ..Default::default()
            },
        )]);
        for current in [1., 1.2, 1.44] {
            tick(&ctx, std::slice::from_ref(&g), &stops, &options).unwrap();
            let rows = field(&ctx, "g", "results")
                .downcast::<Vec<EvalResult>>()
                .unwrap();
            assert_eq!(rows[0].applicability, 0.);
            assert_eq!(rows[0].verdict, -1.);
            assert!(
                (rows[0].tick_trace.as_ref().unwrap().edges[0].current - current).abs() < 1e-12
            );
        }
    }
    #[test]
    fn tick_attack_recovers_from_zero() {
        let g = Graph::new("g");
        let target = g
            .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((0., None)))
            .unwrap();
        let source = g
            .counter(|c: &dyn Context, _: &[Rc<dyn Spec>]| {
                Ok((*c.get("x").unwrap().downcast_ref::<f64>().unwrap(), None))
            })
            .unwrap();
        source.attacks_with_force(&target, 0.5).unwrap();
        source.weaken(&target, 1., 0.5, None).unwrap();
        let ctx = MapContext::new();
        let stops = [claim("stop", "g", 0.)];
        for (x, want) in [(1., -1. / 3.), (1., 0.), (0., 0.), (1., -0.375 / 1.375)] {
            ctx.set("x", Rc::new(x));
            tick(&ctx, std::slice::from_ref(&g), &stops, &HashMap::new()).unwrap();
            assert!((read(&ctx, "g") - want).abs() < 1e-12);
        }
    }
    #[test]
    fn records_order_evidence_trace_and_empty_results() {
        let ctx: Rc<dyn Context> = Rc::new(MapContext::new());
        let graph = Graph::new("score");
        graph
            .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| {
                Ok((0.5, Some(Rc::new("proof") as Rc<dyn Any>)))
            })
            .unwrap();
        let (v, evidence, mut trace) = graph.evaluate_trace(ctx.as_ref(), None).unwrap();
        assert_eq!(v, 0.5);
        assert_eq!(evidence.unwrap().downcast_ref::<&str>(), Some(&"proof"));
        assert!(Graph::new("empty")
            .evaluate_ref(ctx.as_ref(), None)
            .is_err());
        let rows = field(ctx.as_ref(), "score", "results")
            .downcast::<Vec<EvalResult>>()
            .unwrap();
        assert_eq!(rows.len(), 1);
        assert_eq!(rows[0].trace.len(), trace.len());
        trace.clear();
        ctx.set("judgments", Rc::new(()));
        assert_eq!(
            field(ctx.as_ref(), "score", "verdict").downcast_ref::<f64>(),
            Some(&0.5)
        );
        graph.evaluate(&ctx, None).unwrap();
        let now = field(ctx.as_ref(), "score", "results")
            .downcast::<Vec<EvalResult>>()
            .unwrap();
        assert!(now[0].trace.is_empty());
        assert!(!rows[0].trace.is_empty());
        assert_eq!(
            rows[0].evidence.as_ref().unwrap().downcast_ref::<&str>(),
            Some(&"proof")
        );
        assert!(crate::OutSpec {
            name: "fake".into(),
            path: vec!["judgments".into(), "score".into()]
        }
        .validate()
        .is_err());
    }
    #[test]
    fn failed_evaluation_and_run_do_not_publish() {
        let ctx: Rc<dyn Context> = Rc::new(MapContext::new());
        let graph = Graph::new("test");
        graph
            .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((true, None)))
            .unwrap();
        graph.run(&ctx, None).unwrap();
        assert!(ctx.get("judgments").is_none());
        graph.evaluate(&ctx, None).unwrap();
        let before = ctx.get("judgments").unwrap();
        graph
            .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((f64::NAN, None)))
            .unwrap();
        assert!(graph.evaluate(&ctx, None).is_err());
        assert!(Rc::ptr_eq(&before, &ctx.get("judgments").unwrap()));
    }
    #[test]
    fn nested_quantified_evaluations_are_local() {
        let ctx = MapContext::new();
        ctx.set("xs", Rc::new(vec![0.25, 0.75]));
        let initial = Graph::new("child");
        initial
            .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((false, None)))
            .unwrap();
        initial.evaluate_ref(&ctx, None).unwrap();
        let child = Graph::new("child");
        child
            .rule(|c: &dyn Context, _: &[Rc<dyn Spec>]| {
                Ok((*c.get("x").unwrap().downcast_ref::<f64>().unwrap(), None))
            })
            .unwrap();
        let g = Graph::new("parent");
        g.rule(move |c: &dyn Context, _: &[Rc<dyn Spec>]| {
            assert_eq!(
                field(c, "child", "verdict").downcast_ref::<f64>(),
                Some(&-1.0)
            );
            let v = child.evaluate_ref(c, None)?.0;
            assert_eq!(field(c, "child", "verdict").downcast_ref::<f64>(), Some(&v));
            Ok((v, None))
        })
        .unwrap()
        .all("xs", "x")
        .unwrap();
        g.evaluate_ref(&ctx, None).unwrap();
        assert_eq!(
            field(&ctx, "child", "verdict").downcast_ref::<f64>(),
            Some(&-1.0)
        );
        assert_eq!(
            field(&ctx, "parent", "verdict").downcast_ref::<f64>(),
            Some(&0.25)
        );
    }
}
