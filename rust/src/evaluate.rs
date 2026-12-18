use std::any::Any;
use std::rc::Rc;
use std::time::Instant;

use crate::detect_cycle::detect_cycle;
use crate::error::{Error, ErrorKind};
use crate::format_float::format_float;
use crate::graph::{Edge, RuleFn};
use crate::rule_id::short_name;
use crate::types::{Context, EvalMethod, EvalOption, EvalResult, Spec, Strength, TraceEntry};

/// 평가에 필요한 그래프 상태의 사본. 규칙 함수를 부르는 동안 그래프를 빌려 두지 않으려고 만든다.
pub(crate) struct Snapshot {
    pub names: Vec<String>,
    pub funcs: Vec<Option<RuleFn>>,
    pub quals: Vec<f64>,
    pub strengths: Vec<Strength>,
    pub roles: Vec<String>,
    pub specs: Vec<Vec<Rc<dyn Spec>>>,
    pub defeats: Vec<Edge>,
    pub supersedes: Vec<Edge>,
}

/// 평가 결과와 Run이 trace를 조립할 때 쓰는 노드별 상태.
pub(crate) struct Outcome {
    pub results: Vec<EvalResult>,
    pub active: Vec<bool>,
    pub verdict: Vec<Option<f64>>,
    pub evidence: Vec<Option<Rc<dyn Any>>>,
    pub rule_verdict: Vec<Option<f64>>,
    pub excluded: Vec<bool>,
}

struct Engine<'a> {
    s: &'a Snapshot,
    ctx: &'a dyn Context,
    /// edges[to] = 지지·공격 목록, 간선 선언 순서
    edges: Vec<Vec<Edge>>,
    attacker: Vec<bool>,
    cycles: Vec<Option<Rc<[usize]>>>,
    alpha: f64,
    exponent: f64,
    /// target → 배제자 목록, target이 처음 나온 순서
    supersede_by: Vec<(usize, Vec<usize>)>,

    ran: Vec<bool>,
    active: Vec<bool>,
    rule_verdict: Vec<Option<f64>>,
    applicability: Vec<Option<f64>>,
    evidence: Vec<Option<Rc<dyn Any>>>,
    verdict_cache: Vec<Option<f64>>,
    trace_entries: Vec<(usize, TraceEntry)>,
    err: Option<Error>,
}

/// 첫 등장 순서를 지키며 `key → 값 목록`을 모은다(Python dict 삽입 순서 대응).
fn group(pairs: impl Iterator<Item = (usize, usize)>, n: usize) -> (Vec<usize>, Vec<Vec<usize>>) {
    let mut order = Vec::new();
    let mut adj = vec![Vec::new(); n];
    let mut seen = vec![false; n];
    for (k, v) in pairs {
        if !seen[k] {
            seen[k] = true;
            order.push(k);
        }
        adj[k].push(v);
    }
    (order, adj)
}

pub(crate) fn evaluate(
    s: &Snapshot,
    ctx: &dyn Context,
    opt: EvalOption,
    full: bool,
) -> Result<Outcome, Error> {
    prepare(s, ctx, opt)?.run(opt, full)
}

pub(crate) fn validate(s: &Snapshot, ctx: &dyn Context, opt: EvalOption) -> Result<(), Error> {
    prepare(s, ctx, opt).map(drop)
}

fn prepare<'a>(
    s: &'a Snapshot,
    ctx: &'a dyn Context,
    opt: EvalOption,
) -> Result<Engine<'a>, Error> {
    let n = s.names.len();

    if !(0.0..=1.0).contains(&opt.retention) {
        return Err(Error::new(ErrorKind::InvalidArg, "retention outside [0,1]"));
    }
    if [opt.alpha, opt.n]
        .iter()
        .any(|x| *x < 0.0 || !x.is_finite())
    {
        return Err(Error::new(
            ErrorKind::InvalidArg,
            "toulmin: Alpha and N must be finite and positive or zero for defaults",
        ));
    }
    let mut ids = std::collections::HashSet::new();
    if s.names.iter().any(|id| !ids.insert(id)) {
        return Err(Error::new(
            ErrorKind::Duplicate,
            "duplicate final rule identity",
        ));
    }
    for group in [&s.defeats, &s.supersedes] {
        let mut seen = std::collections::HashSet::new();
        for e in group {
            if e.from >= n || e.to >= n {
                return Err(Error::new(ErrorKind::InvalidArg, "unknown endpoint"));
            }
            if !seen.insert((e.from, e.to)) {
                return Err(Error::new(ErrorKind::Duplicate, "duplicate directed edge"));
            }
        }
    }
    let mut cycles = Vec::new();
    // 순환 검출: to → 공격자
    let (order, adj) = group(s.defeats.iter().map(|d| (d.to, d.from)), n);
    if let Some(e) = detect_cycle(&order, &adj, &s.names) {
        if opt.method == EvalMethod::Matrix {
            return Err(Error::new(ErrorKind::Cycle, e));
        }
        cycles = cyclic_components(&adj);
        for (v, c) in cycles.iter().enumerate() {
            if c.is_some() && (s.strengths[v] == Strength::Defeater || s.roles[v] == "except") {
                return Err(Error::new(
                    ErrorKind::Cycle,
                    format!("toulmin: exception in defeat cycle at {:?}", s.names[v]),
                ));
            }
        }
    }

    // 배제 간선: 순회에 들어가지 않으며 순환은 작성 오류
    let (sup_order, sup_adj) = group(s.supersedes.iter().map(|d| (d.from, d.to)), n);
    if let Some(e) = detect_cycle(&sup_order, &sup_adj, &s.names) {
        return Err(Error::new(
            ErrorKind::Cycle,
            format!("toulmin: supersede {e}"),
        ));
    }
    let (by_order, by_adj) = group(s.supersedes.iter().map(|d| (d.to, d.from)), n);
    let supersede_by = by_order
        .into_iter()
        .map(|t| (t, by_adj[t].clone()))
        .collect();

    let mut edges = vec![Vec::new(); n];
    let mut attacker = vec![false; n];
    for d in &s.defeats {
        edges[d.to].push(*d);
        attacker[d.from] = true;
    }

    let mut terminals = (0..n).filter(|&i| !attacker[i]);
    let claim = terminals
        .next()
        .ok_or_else(|| Error::new(ErrorKind::InvalidArg, "missing terminal claim"))?;
    if terminals.next().is_some()
        || s.roles[claim] != "rule"
        || s.strengths[claim] == Strength::Defeater
    {
        return Err(Error::new(
            ErrorKind::InvalidArg,
            "expected one terminal general rule",
        ));
    }
    if !cycles.is_empty() {
        let mut seen = vec![false; n];
        let mut stack = vec![claim];
        while let Some(i) = stack.pop() {
            if !seen[i] {
                seen[i] = true;
                stack.extend(adj[i].iter().copied());
            }
        }
        if seen.contains(&false) {
            return Err(Error::new(ErrorKind::Cycle, "cycle has no path to claim"));
        }
    }
    let e = Engine {
        cycles,
        alpha: if opt.alpha == 0.0 { 1.0 } else { opt.alpha },
        exponent: if opt.n == 0.0 { 1.0 } else { opt.n },
        s,
        ctx,
        edges,
        attacker,
        supersede_by,
        ran: vec![false; n],
        active: vec![false; n],
        rule_verdict: vec![None; n],
        applicability: vec![None; n],
        evidence: vec![None; n],
        verdict_cache: vec![None; n],
        trace_entries: Vec::new(),
        err: None,
    };
    Ok(e)
}

impl Engine<'_> {
    fn is_warrant(&self, id: usize) -> bool {
        if self.s.strengths[id] == Strength::Defeater {
            return false;
        }
        !self.attacker[id]
    }

    fn infer_role(&self, id: usize) -> &'static str {
        if self.s.strengths[id] == Strength::Defeater {
            return "except";
        }
        if self.attacker[id] {
            return "counter";
        }
        "rule"
    }

    /// 예외(Except/Defeater)는 곱셈 게이트, 그 밖의 공격자는 반박(분모).
    fn is_except_attacker(&self, id: usize) -> bool {
        self.s.strengths[id] == Strength::Defeater || self.s.roles[id] == "except"
    }

    /// 규칙 함수를 실행해 결과를 기록한다. 오류면 err를 세우고 false.
    fn call_rule(&mut self, id: usize, f: &RuleFn) -> bool {
        let name = &self.s.names[id];
        let (v, ev) = match f(self.ctx, &self.s.specs[id]) {
            Ok(out) => out,
            Err(cause) => {
                self.err = Some(Error::with_source(
                    ErrorKind::Rule,
                    format!("rule \"{name}\": {cause}"),
                    cause,
                ));
                return false;
            }
        };
        if v.is_nan() || !(-1.0..=1.0).contains(&v) {
            self.err = Some(Error::new(
                ErrorKind::Rule,
                format!(
                    "rule \"{name}\": rule verdict {} out of range [-1, 1]",
                    format_float(v)
                ),
            ));
            return false;
        }
        self.rule_verdict[id] = Some(v);
        self.active[id] = v > -1.0;
        self.evidence[id] = ev;
        true
    }

    /// `trace`가 `Some(duration)`이면 처음 실행하는 노드마다 trace를 남긴다.
    fn calc(&mut self, id: usize, trace: Option<bool>) -> f64 {
        if self.err.is_some() {
            return -1.0;
        }
        if let Some(v) = self.verdict_cache[id] {
            return v;
        }
        if let Some(Some(ids)) = self.cycles.get(id) {
            return self.solve_cycle(id, ids.clone(), trace);
        }
        self.bind(id, trace);
        if !self.can_combine(id) {
            return -1.0;
        }
        let (v, _) = self.equilibrium(id, trace);
        self.verdict_cache[id] = Some(v);
        v
    }

    fn bind(&mut self, id: usize, trace: Option<bool>) {
        let Some(f) = self.s.funcs[id].clone() else {
            return;
        };
        if !self.ran[id] {
            self.ran[id] = true;
            let start = match trace {
                Some(true) => Some(Instant::now()),
                _ => None,
            };
            if !self.call_rule(id, &f) {
                return;
            }
            if trace.is_some() {
                let entry = TraceEntry {
                    name: self.s.names[id].clone(),
                    role: if self.cycles.is_empty() {
                        self.infer_role(id).to_string()
                    } else {
                        self.s.roles[id].clone()
                    },
                    activated: self.active[id],
                    rule_verdict: self.rule_verdict[id].unwrap_or(-1.0),
                    qualifier: self.s.quals[id],
                    evidence: self.evidence[id].clone(),
                    specs: self.s.specs[id].clone(),
                    duration: start.map(|t| t.elapsed()),
                    ..TraceEntry::default()
                };
                self.trace_entries.push((id, entry));
            }
        }
    }

    // 한 회차의 모든 내부 간선은 같은 이전 값을 읽는다. 외부 근거는
    // 기존 지연 평가와 캐시를 공유하고 함수 호출은 반복하지 않는다.
    fn solve_cycle(&mut self, id: usize, ids: Rc<[usize]>, trace: Option<bool>) -> f64 {
        for &v in ids.iter() {
            self.bind(v, trace);
            if self.err.is_some() {
                return -1.0;
            }
            self.verdict_cache[v] = self.rule_verdict[v];
        }
        let mut next = vec![-1.0; ids.len()];
        for _ in 0..4096 {
            let mut delta = 0.0_f64;
            for (&v, value) in ids.iter().zip(&mut next) {
                if self.can_combine(v) {
                    let (target, rate) = self.equilibrium(v, trace);
                    let prev = self.verdict_cache[v].unwrap();
                    delta = delta.max((target - prev).abs());
                    *value = prev + (-(-rate).exp_m1()) * (target - prev);
                    if self.err.is_some() {
                        return -1.0;
                    }
                }
            }
            for (&v, &value) in ids.iter().zip(&next) {
                self.verdict_cache[v] = Some(value);
            }
            if delta <= 1e-12 {
                return self.verdict_cache[id].unwrap();
            }
        }
        self.err = Some(Error::new(
            ErrorKind::Cycle,
            format!(
                "toulmin: rebuttal cycle at {:?} did not converge in 4096 rounds",
                self.s.names[id]
            ),
        ));
        -1.0
    }

    fn can_combine(&self, id: usize) -> bool {
        self.active[id]
            || (self.s.strengths[id] != Strength::Strict
                && self.edges[id].iter().any(|e| e.support && e.force > 0.0))
    }

    fn equilibrium(&mut self, id: usize, trace: Option<bool>) -> (f64, f64) {
        let base = self.rule_verdict[id].unwrap_or(-1.0);
        let (mut support, mut attack, mut gate) = (0.0, 0.0, 1.0);
        if self.s.strengths[id] != Strength::Strict {
            for k in 0..self.edges[id].len() {
                let e = self.edges[id][k];
                let score = self.calc(e.from, trace).max(0.0);
                if !e.support && self.is_except_attacker(e.from) {
                    gate *= (1.0 - e.force * score).max(0.0);
                    continue;
                }
                let signal = e.force * score.powf(self.exponent);
                if e.support {
                    support += signal;
                } else {
                    attack += signal;
                }
            }
        }
        self.active[id] = base > -1.0 || support > 0.0;
        let positive = self.alpha + support;
        self.applicability[id] =
            Some(((self.alpha / positive) * ((1.0 + base) / 2.0) + support / positive) * gate);
        let rate = positive + attack;
        let mut v = (self.alpha / rate) * base + (support - attack) / rate;
        let q = self.s.quals[id] * gate;
        if q != 1.0 {
            v = q * (1.0 + v) - 1.0;
        }
        (v.clamp(-1.0, 1.0), rate)
    }

    /// 보고 전용: 배제자 중 하나라도 a_eff > 0이면 target을 배제한다.
    /// 배제자는 모두 calc(멱등)하고 단락하지 않는다. 배제된 배제자도 배제권을 유지한다.
    fn resolve_supersedes(&mut self) -> Vec<bool> {
        let mut excluded = vec![false; self.s.names.len()];
        for k in 0..self.supersede_by.len() {
            let target = self.supersede_by[k].0;
            let mut applicable = false;
            for j in 0..self.supersede_by[k].1.len() {
                let from = self.supersede_by[k].1[j];
                self.calc(from, None);
                if self.applicability[from].unwrap_or(0.0) > 0.0 {
                    applicable = true;
                }
            }
            if applicable {
                excluded[target] = true;
            }
        }
        excluded
    }

    fn reset(&mut self) {
        let n = self.s.names.len();
        self.ran = vec![false; n];
        self.active = vec![false; n];
        self.rule_verdict = vec![None; n];
        self.applicability = vec![None; n];
        self.evidence = vec![None; n];
        self.verdict_cache = vec![None; n];
        self.trace_entries.clear();
        self.err = None;
    }

    fn check(&mut self) -> Result<(), Error> {
        match self.err.take() {
            Some(e) => Err(e),
            None => Ok(()),
        }
    }

    fn run(mut self, opt: EvalOption, full: bool) -> Result<Outcome, Error> {
        let n = self.s.names.len();
        let mut results = Vec::new();
        for r in 0..n {
            if !self.is_warrant(r) {
                continue;
            }
            if opt.trace {
                self.reset();
            }
            let verdict = self.calc(r, opt.trace.then_some(opt.duration));
            self.check()?;
            if full && !self.active[r] {
                continue;
            }
            let mut result = EvalResult {
                name: short_name(&self.s.names[r]),
                verdict,
                evidence: self.evidence[r].clone(),
                applicability: self.applicability[r].unwrap_or(0.0),
                trace: Vec::new(),
                ..Default::default()
            };
            if opt.trace {
                let excluded = self.resolve_supersedes();
                self.check()?;
                result.trace = self
                    .trace_entries
                    .iter()
                    .map(|(id, t)| TraceEntry {
                        name: short_name(&t.name),
                        activated: self.active[*id],
                        excluded: excluded[*id],
                        verdict: self.verdict_cache[*id].unwrap_or(t.rule_verdict),
                        ..t.clone()
                    })
                    .collect();
            }
            results.push(result);
        }

        if full {
            // run이 trace를 강제 off하므로 calc(non-trace)만 탄다
            for r in 0..n {
                if !self.ran[r] {
                    self.calc(r, None); // 미도달 노드까지 평가
                }
            }
            self.check()?;
        }

        let excluded = if full {
            self.resolve_supersedes()
        } else {
            vec![false; n]
        };
        self.check()?;
        Ok(Outcome {
            results,
            active: self.active,
            verdict: self.verdict_cache,
            evidence: self.evidence,
            rule_verdict: self.rule_verdict,
            excluded,
        })
    }
}

// Tarjan DFS. 순환 SCC에만 공유 구성원 목록을 배정한다.
fn cyclic_components(adj: &[Vec<usize>]) -> Vec<Option<Rc<[usize]>>> {
    struct Search {
        index: Vec<usize>,
        low: Vec<usize>,
        pending: Vec<bool>,
        stack: Vec<usize>,
        clock: usize,
        cycles: Vec<Option<Rc<[usize]>>>,
    }
    impl Search {
        fn visit(&mut self, v: usize, adj: &[Vec<usize>]) {
            self.clock += 1;
            self.index[v] = self.clock;
            self.low[v] = self.clock;
            self.stack.push(v);
            self.pending[v] = true;
            for &w in &adj[v] {
                if self.index[w] == 0 {
                    self.visit(w, adj);
                    self.low[v] = self.low[v].min(self.low[w]);
                } else if self.pending[w] {
                    self.low[v] = self.low[v].min(self.index[w]);
                }
            }
            if self.low[v] != self.index[v] {
                return;
            }
            let mut ids = Vec::new();
            loop {
                let w = self.stack.pop().unwrap();
                self.pending[w] = false;
                ids.push(w);
                if w == v {
                    break;
                }
            }
            if ids.len() > 1 || adj[v].contains(&v) {
                let members: Rc<[usize]> = ids.into();
                for &w in members.iter() {
                    self.cycles[w] = Some(members.clone());
                }
            }
        }
    }
    let n = adj.len();
    let mut search = Search {
        index: vec![0; n],
        low: vec![0; n],
        pending: vec![false; n],
        stack: Vec::new(),
        clock: 0,
        cycles: vec![None; n],
    };
    for v in 0..n {
        if search.index[v] == 0 {
            search.visit(v, adj);
        }
    }
    search.cycles
}
