use std::rc::Rc;

use crate::error::{Error, ErrorKind};
use crate::graph::{Edge, Graph};
use crate::rule_id::rule_id;
use crate::types::{NodeHandler, Spec};

/// 등록된 규칙의 핸들. 빌더 메서드로 간선·spec·qualifier·Run 동작을 붙인다.
#[derive(Clone)]
pub struct Rule {
    pub(crate) graph: Graph,
    pub(crate) idx: usize,
}

impl Rule {
    /// 현재 규칙 ID(`with_spec` 후에는 spec이 붙은 ID).
    pub fn id(&self) -> String {
        self.graph.inner.borrow().rules[self.idx].name.clone()
    }

    fn same_graph(&self, target: &Rule, what: &str) -> Result<(), Error> {
        if Rc::ptr_eq(&self.graph.inner, &target.graph.inner) {
            return Ok(());
        }
        Err(Error::new(
            ErrorKind::InvalidArg,
            format!("tangine: {what} target belongs to a different graph"),
        ))
    }

    /// 이 규칙이 target을 force 1로 공격한다.
    pub fn attacks(&self, target: &Rule) -> Result<(), Error> {
        self.attacks_with_force(target, 1.0)
    }

    /// force는 [0, 1] 범위이며 예외 공격은 게이트로 작동한다.
    pub fn attacks_with_force(&self, target: &Rule, force: f64) -> Result<(), Error> {
        self.connect(target, force, false)
    }

    /// 이 규칙이 target을 force 1로 지지한다.
    pub fn supports(&self, target: &Rule) -> Result<(), Error> {
        self.supports_with_force(target, 1.0)
    }

    /// 양의 판정값에 force를 적용하여 target을 지지한다.
    pub fn supports_with_force(&self, target: &Rule, force: f64) -> Result<(), Error> {
        self.connect(target, force, true)
    }

    fn connect(&self, target: &Rule, force: f64, support: bool) -> Result<(), Error> {
        self.same_graph(target, if support { "supports" } else { "attacks" })?;
        if force.is_nan() || !(0.0..=1.0).contains(&force) {
            return Err(Error::new(
                ErrorKind::InvalidArg,
                "tangine: force must be between 0.0 and 1.0",
            ));
        }
        self.graph.inner.borrow_mut().defeats.push(Edge {
            from: self.idx,
            to: target.idx,
            force,
            support,
        });
        Ok(())
    }

    /// 이 규칙이 target을 크리스프하게 배제(supersede)한다. 이 규칙의 적용도
    /// a_eff > 0일 때만 배제한다(예외 게이트는 반영, 반박은 미반영, strict는 (v+1)/2).
    /// 간선은 shunting 순회에 들어가지 않고 `TraceEntry::excluded`만 정한다.
    pub fn supersedes(&self, target: &Rule) -> Result<(), Error> {
        self.same_graph(target, "supersedes")?;
        self.graph.inner.borrow_mut().supersedes.push(Edge {
            from: self.idx,
            to: target.idx,
            force: 1.0,
            support: false,
        });
        Ok(())
    }

    /// spec을 검증해 붙이고 규칙 ID를 다시 계산한다.
    pub fn with_spec<S: Spec>(self, spec: S) -> Result<Rule, Error> {
        if let Err(cause) = spec.validate() {
            return Err(Error::with_source(
                ErrorKind::InvalidArg,
                cause.to_string(),
                cause,
            ));
        }
        {
            let mut g = self.graph.inner.borrow_mut();
            let m = &mut g.rules[self.idx];
            m.specs.push(Rc::new(spec));
            m.name = rule_id(&m.fid, &m.specs) + &m.quantifier;
        }
        Ok(self)
    }

    /// qualifier q ∈ [0, 1]를 정한다. NaN·범위 밖이면 오류.
    pub fn qualifier(self, q: f64) -> Result<Rule, Error> {
        if q.is_nan() || !(0.0..=1.0).contains(&q) {
            return Err(Error::new(
                ErrorKind::InvalidArg,
                "tangine: qualifier must be between 0.0 and 1.0",
            ));
        }
        self.graph.inner.borrow_mut().rules[self.idx].qualifier = q;
        Ok(self)
    }

    /// Run에서 이 노드가 Active일 때 부를 핸들러를 정한다.
    pub fn run_on<H: NodeHandler>(self, h: H) -> Rule {
        self.graph.set_run_on(self.idx, h);
        self
    }

    /// Run에서 이 노드가 Active일 때 같은 ctx로 Run할 하위 그래프를 정한다.
    pub fn run(self, sub: &Graph) -> Rule {
        self.graph.inner.borrow_mut().rules[self.idx].run_graph = Some(sub.clone());
        self
    }
}
