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
            format!("toulmin: {what} target belongs to a different graph"),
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
                "toulmin: force must be between 0.0 and 1.0",
            ));
        }
        self.graph.inner.borrow_mut().defeats.push(Edge {
            rates: None,
            from: self.idx,
            to: target.idx,
            force,
            support,
        });
        Ok(())
    }

    /// 틱마다 활성도에 비례해 현재 강도를 약화한다. 절대 하한은 0부터 초기 세기까지이며 기본값은 0이다.
    pub fn weaken(
        &self,
        target: &Rule,
        decay: f64,
        recovery: f64,
        floor: Option<f64>,
    ) -> Result<(), Error> {
        self.tick_rates(target, decay, recovery, false, floor)
    }

    /// 틱마다 활성도에 비례해 현재 강도를 강화한다. 절대 상한은 초기 세기 이상 2.0 이하이며 기본값은 2.0이다.
    pub fn strengthen(
        &self,
        target: &Rule,
        growth: f64,
        recovery: f64,
        ceiling: Option<f64>,
    ) -> Result<(), Error> {
        self.tick_rates(target, growth, recovery, true, ceiling)
    }

    fn tick_rates(
        &self,
        target: &Rule,
        rate: f64,
        recovery: f64,
        grow: bool,
        limit: Option<f64>,
    ) -> Result<(), Error> {
        self.same_graph(target, "tick")?;
        let mut graph = self.graph.inner.borrow_mut();
        let edge = graph
            .defeats
            .iter_mut()
            .rev()
            .find(|e| e.from == self.idx && e.to == target.idx)
            .ok_or_else(|| {
                Error::new(ErrorKind::InvalidArg, "wire edge before setting tick rates")
            })?;
        if edge.rates.is_some() {
            return Err(Error::new(ErrorKind::Duplicate, "duplicate tick rates"));
        }
        let (floor, ceiling) = if grow {
            (0., limit.unwrap_or(2.))
        } else {
            (limit.unwrap_or(0.), 1.)
        };
        if ![rate, recovery].iter().all(|x| (0.0..=1.0).contains(x))
            || !(0.0..=edge.force).contains(&floor)
            || !(edge.force..=2.0).contains(&ceiling)
        {
            return Err(Error::new(
                ErrorKind::InvalidArg,
                "invalid tick rate or bound",
            ));
        }
        edge.rates = Some(crate::graph::TickRates {
            base: edge.force,
            growth: if grow { rate } else { -rate },
            recovery,
            floor,
            ceiling,
        });
        Ok(())
    }

    /// 이 규칙이 target을 크리스프하게 배제(supersede)한다. 이 규칙의 적용도
    /// a_eff > 0일 때만 배제한다(예외 게이트는 반영, 반박은 미반영, strict는 (v+1)/2).
    /// 간선은 shunting 순회에 들어가지 않고 `TraceEntry::excluded`만 정한다.
    pub fn supersedes(&self, target: &Rule) -> Result<(), Error> {
        self.same_graph(target, "supersedes")?;
        self.graph.inner.borrow_mut().supersedes.push(Edge {
            rates: None,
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
                "toulmin: qualifier must be between 0.0 and 1.0",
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
