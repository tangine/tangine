use std::{any::Any, rc::Rc};

use crate::{path::AnyMap, Context, EvalResult};

/// Publish a detached snapshot after successful evaluation. Evidence keeps its
/// original type and identity. No graph is re-evaluated to obtain this record.
pub(crate) fn publish(ctx: &dyn Context, name: &str, results: &[EvalResult]) {
    let verdict = results.iter().map(|r| r.verdict).fold(-1.0, f64::max);
    let record = Rc::new(AnyMap::from([
        ("verdict".into(), Rc::new(verdict) as Rc<dyn Any>),
        ("results".into(), Rc::new(results.to_vec())),
    ]));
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

#[cfg(test)]
mod tests {
    use super::*;
    use crate::{path::read_ref, EvalOption, Graph, MapContext, Spec};
    fn field(ctx: &dyn Context, name: &str, key: &str) -> Rc<dyn Any> {
        read_ref(ctx, &["judgments".into(), name.into(), key.into()]).unwrap()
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
        graph
            .rule(|_: &dyn Context, _: &[Rc<dyn Spec>]| Ok((1.0, None)))
            .unwrap();
        let mut expected = graph
            .evaluate(
                &ctx,
                Some(&EvalOption {
                    trace: true,
                    ..Default::default()
                }),
            )
            .unwrap();
        Graph::new("empty")
            .evaluate_ref(ctx.as_ref(), None)
            .unwrap();
        assert_eq!(
            field(ctx.as_ref(), "empty", "verdict").downcast_ref::<f64>(),
            Some(&-1.0)
        );
        assert!(field(ctx.as_ref(), "empty", "results")
            .downcast_ref::<Vec<EvalResult>>()
            .unwrap()
            .is_empty());
        assert_eq!(
            field(ctx.as_ref(), "score", "verdict").downcast_ref::<f64>(),
            Some(&1.0)
        );
        let rows = field(ctx.as_ref(), "score", "results")
            .downcast::<Vec<EvalResult>>()
            .unwrap();
        assert_eq!(rows.len(), 2);
        for (row, r) in rows.iter().zip(&expected) {
            assert_eq!(row.name, r.name);
            assert_eq!(row.verdict, r.verdict);
            assert!(!row.trace.is_empty());
            assert_eq!(row.trace.len(), r.trace.len());
        }
        expected[0].evidence = None;
        expected[0].trace.clear();
        ctx.set("judgments", Rc::new(()));
        assert_eq!(
            field(ctx.as_ref(), "score", "verdict").downcast_ref::<f64>(),
            Some(&1.0)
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
        Graph::new("child").evaluate_ref(&ctx, None).unwrap();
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
            let v = child.evaluate_ref(c, None)?[0].verdict;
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
