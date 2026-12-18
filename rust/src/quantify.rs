use crate::{
    path::{AnyList, AnyMap},
    Context, Error, ErrorKind, EvalResult, MapContext, Rule,
};
use std::{any::Any, rc::Rc};

struct Child<'a> {
    local: MapContext,
    parent: &'a dyn Context,
}
impl Context for Child<'_> {
    fn judgment_context(&self) -> Option<&MapContext> {
        Some(&self.local)
    }
    fn get(&self, k: &str) -> Option<Rc<dyn Any>> {
        self.local.get(k).or_else(|| self.parent.get(k))
    }
    fn set(&self, k: &str, v: Rc<dyn Any>) {
        self.local.set(k, v)
    }
}

fn items(raw: &dyn Any) -> Option<AnyList> {
    if let Some(xs) = raw.downcast_ref::<AnyList>() {
        return Some(xs.clone());
    }
    macro_rules! vectors {
        ($($t:ty),*) => {$(
            if let Some(xs) = raw.downcast_ref::<Vec<$t>>() {
                return Some(xs.iter().cloned().map(|x| Rc::new(x) as Rc<dyn Any>).collect());
            }
        )*}
    }
    vectors!(
        bool,
        i8,
        i16,
        i32,
        i64,
        isize,
        u8,
        u16,
        u32,
        u64,
        usize,
        f32,
        f64,
        String,
        &'static str,
        AnyMap,
        AnyList
    );
    None
}

impl Rule {
    /// Minimum over item verdicts. An empty list yields +1.
    pub fn all(self, list: &str, item: &str) -> Result<Self, Error> {
        self.quantify("All", list, item)
    }
    /// Maximum over item verdicts. An empty list yields -1.
    pub fn any(self, list: &str, item: &str) -> Result<Self, Error> {
        self.quantify("Any", list, item)
    }
    fn quantify(self, mode: &'static str, list: &str, item: &str) -> Result<Self, Error> {
        let mut g = self.graph.inner.borrow_mut();
        let m = &mut g.rules[self.idx];
        if list.is_empty() || item.is_empty() || item == "judgments" || !m.quantifier.is_empty() {
            return Err(Error::new(
                ErrorKind::InvalidArg,
                "expected one quantifier with nonempty list and item names",
            ));
        }
        m.quantifier = format!("#{mode}({list:?},{item:?})");
        m.name.push_str(&m.quantifier);
        let f = m.func.clone().expect("registered rule");
        let (list, item) = (list.to_owned(), item.to_owned());
        m.func = Some(Rc::new(move |ctx, b| {
            let xs = ctx
                .get(&list)
                .and_then(|raw| items(raw.as_ref()))
                .ok_or_else(|| format!("{mode}: {list:?} must be a list"))?;
            let mut v: f64 = if mode == "All" { 1.0 } else { -1.0 };
            let mut evidence = Vec::with_capacity(xs.len());
            for (i, x) in xs.into_iter().enumerate() {
                let child = Child {
                    parent: ctx,
                    local: MapContext::new(),
                };
                child.set(&item, x);
                let name = format!("{list}[{i}]");
                let (score, ev) = f(&child, b).map_err(|e| format!("{name}: {e}"))?;
                if !(-1.0..=1.0).contains(&score) {
                    return Err(format!("{name}: invalid verdict {score}").into());
                }
                v = if mode == "All" {
                    v.min(score)
                } else {
                    v.max(score)
                };
                evidence.push(EvalResult {
                    name,
                    verdict: score,
                    evidence: ev,
                    applicability: (score + 1.0) / 2.0,
                    ..Default::default()
                });
            }
            Ok((v, Some(Rc::new(evidence))))
        }));
        drop(g);
        Ok(self)
    }
}

#[test]
fn quantifiers() {
    use crate::{Graph, Spec};
    let g = Graph::new("q");
    let ctx: Rc<dyn Context> = Rc::new(MapContext::new());
    ctx.set("factor", Rc::new(1.0));
    ctx.set("x", Rc::new(99));
    let score = |c: &dyn Context, _: &[Rc<dyn Spec>]| {
        let x = c.get("x").unwrap();
        let factor = c.get("factor").unwrap();
        c.set("factor", Rc::new(0.0));
        Ok((
            x.downcast_ref::<f64>().unwrap() * factor.downcast_ref::<f64>().unwrap(),
            Some(x),
        ))
    };
    let all = g.rule(score).unwrap().all("xs", "x").unwrap();
    assert!(all.any("xs", "x").is_err());
    let any = Graph::new("any");
    any.rule(score).unwrap().any("xs", "x").unwrap();
    ctx.set("xs", Rc::new(vec![0.25, 0.75]));
    let got = g.evaluate(&ctx, None).unwrap();
    assert_eq!((got.0, any.evaluate(&ctx, None).unwrap().0), (0.25, 0.75));
    let ev = got
        .1
        .as_ref()
        .unwrap()
        .downcast_ref::<Vec<EvalResult>>()
        .unwrap();
    assert_eq!(
        ev[1].evidence.as_ref().unwrap().downcast_ref::<f64>(),
        Some(&0.75)
    );
    assert_eq!(ctx.get("x").unwrap().downcast_ref::<i32>(), Some(&99));
    ctx.set("xs", Rc::new(Vec::<f64>::new()));
    let got = g.evaluate(&ctx, None).unwrap();
    assert_eq!(any.evaluate(&ctx, None).unwrap().0, -1.0);
    assert_eq!(got.0, 1.0);
    ctx.set("xs", Rc::new(vec![1.0, 2.0]));
    assert!(g
        .evaluate(&ctx, None)
        .unwrap_err()
        .to_string()
        .contains("xs[1]"));
    ctx.set("xs", Rc::new(false));
    assert!(g.evaluate(&ctx, None).is_err());
}
