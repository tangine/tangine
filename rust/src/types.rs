use std::any::Any;
use std::error::Error;
use std::fmt;
use std::rc::Rc;
use std::time::Duration;

use crate::trace::Trace;

/// 요청마다 바뀌는 사실을 담는 저장소(Go `Context`, Python·TS `Context`, C `toulmin_context`).
///
/// `set`이 `&self`를 받는 것은 Run 핸들러가 `Trace::ctx()`로 받은 공유 참조에 값을
/// 쓸 수 있게 하기 위해서다(다른 포트의 ctx는 공유·가변 객체다). 구현체는 내부
/// 가변성(`RefCell` 등)을 쓴다.
pub trait Context {
    /// 값을 읽는다. 없으면 `None`.
    fn get(&self, key: &str) -> Option<Rc<dyn Any>>;
    /// 값을 쓴다.
    fn set(&self, key: &str, value: Rc<dyn Any>);
    /// Context adapters can expose their local map to the engine for read-only judgment storage.
    #[doc(hidden)]
    fn judgment_context(&self) -> Option<&crate::MapContext> {
        None
    }
}

/// 선언 시점에 규칙에 붙이는 고정 기준(= Backing).
///
/// 규칙 ID에는 `Debug` 출력이 정체성 문자열로 들어간다(Python `json.dumps(__dict__)`,
/// TS `JSON.stringify`, C `id()` 대응). 구체 타입으로 되돌릴 때는
/// `(spec.as_ref() as &dyn Any).downcast_ref::<T>()`를 쓴다.
pub trait Spec: Any + fmt::Debug {
    /// spec 이름. `find_spec`이 이 이름으로 찾는다.
    fn spec_name(&self) -> &str;
    /// `Rule::with_spec`이 붙이기 전에 부른다. 오류면 spec을 붙이지 않는다.
    fn validate(&self) -> Result<(), Box<dyn std::error::Error>>;
}

/// 이름이 `name`인 첫 spec을 찾는다.
pub fn find_spec<'a>(specs: &'a [Rc<dyn Spec>], name: &str) -> Option<&'a Rc<dyn Spec>> {
    specs.iter().find(|s| s.spec_name() == name)
}

/// 규칙 함수의 반환 verdict. `f64`는 그대로, `bool`은 옛 시그니처 호환으로
/// `true` → +1(완전히 해당), `false` → -1(해당 없음)이 된다.
///
/// **해당 없음은 0이 아니라 -1이다. 0은 "반쯤 해당"이다.** 엔진은 이 실수를 검출하지 못한다.
/// NaN·범위 밖 값은 평가 오류(`ErrorKind::Rule`)다.
pub trait IntoVerdict {
    /// verdict 실수로 바꾼다.
    fn into_verdict(self) -> f64;
}

impl IntoVerdict for f64 {
    fn into_verdict(self) -> f64 {
        self
    }
}

impl IntoVerdict for bool {
    fn into_verdict(self) -> f64 {
        if self {
            1.0
        } else {
            -1.0
        }
    }
}

/// 규칙 함수: `(ctx, specs) -> (verdict, evidence)`, verdict ∈ [-1, 1].
/// +1 = 완전히 해당, 0 = 반쯤 해당, -1 = 해당 없음. `V`는 `f64` 또는 `bool`.
///
/// 같은 타입의 함수는 같은 규칙 ID를 받는다. 함수 항목과 클로저 리터럴은 저마다
/// 타입이 다르지만, 한 팩토리가 만든 클로저들은 타입이 같으므로 `Rule::with_spec`으로
/// 구별한다.
pub trait RuleFunc<V: IntoVerdict>:
    Fn(&dyn Context, &[Rc<dyn Spec>]) -> Result<(V, Option<Rc<dyn Any>>), Box<dyn Error>> + 'static
{
}

impl<V, F> RuleFunc<V> for F
where
    V: IntoVerdict,
    F: Fn(&dyn Context, &[Rc<dyn Spec>]) -> Result<(V, Option<Rc<dyn Any>>), Box<dyn Error>>
        + 'static,
{
}

/// Run 핸들러: `(발화 노드의 TraceEntry, 전체 Trace)`. 오류면 Run이 중단된다.
pub trait NodeHandler: Fn(&TraceEntry, &Trace) -> Result<(), Box<dyn Error>> + 'static {}

impl<F> NodeHandler for F where F: Fn(&TraceEntry, &Trace) -> Result<(), Box<dyn Error>> + 'static {}

/// 규칙 강도. 공개 등록 함수는 `Defeasible`(rule·counter)과 `Defeater`(except)만 쓴다.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Default)]
pub enum Strength {
    #[default]
    Defeasible = 0,
    /// 지지와 반박, 예외를 모두 무시한다.
    Strict = 1,
    Defeater = 2,
}

/// 평가 방식. 기본 Matrix는 순환을 거부한다.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Default)]
pub enum EvalMethod {
    #[default]
    Matrix = 0,
    /// 지지·반박 순환에 고정점 반복을 허용한다.
    Recursive = 1,
}

/// 평가 옵션. `duration`이 켜지면 `trace`도 켜진다.
#[derive(Debug, Clone, Copy, PartialEq, Default)]
pub struct EvalOption {
    pub method: EvalMethod,
    /// 규칙 자체의 판정 가중치. 0은 기본값 1을 의미한다.
    pub alpha: f64,
    /// 지지와 반박 강도의 양수 지수. 0은 기본값 1을 의미한다.
    pub n: f64,
    /// Tick에서 이전 판정을 유지하는 비율.
    pub retention: f64,
    pub trace: bool,
    pub duration: bool,
}

/// 노드 하나의 평가 기록.
#[derive(Clone)]
pub struct TraceEntry {
    /// = Claim (짧은 이름)
    pub name: String,
    /// `"rule"` | `"counter"` | `"except"`
    pub role: String,
    /// 규칙 자체의 판정이 -1보다 크거나 양의 지지가 들어오면 활성화된다.
    pub activated: bool,
    /// 규칙 함수 자신의 v ∈ [-1, 1](공격 반영 전). 실행되지 않은 노드는 -1.
    pub rule_verdict: f64,
    pub qualifier: f64,
    /// 지지와 공격을 반영한 노드 판정값.
    pub verdict: f64,
    pub evidence: Option<Rc<dyn Any>>,
    /// = Ground: Run trace에서는 ctx 그대로, Evaluate trace에서는 `None`.
    pub ground: Option<Rc<dyn Context>>,
    /// = Backing
    pub specs: Vec<Rc<dyn Spec>>,
    /// `EvalOption::duration`이 켜졌을 때만 `Some`.
    pub duration: Option<Duration>,
    /// 크리스프 배제: 이 노드를 배제하는 규칙 중 하나라도 a_eff > 0. 보고 전용(verdict 불변).
    pub excluded: bool,
}

impl Default for TraceEntry {
    fn default() -> Self {
        TraceEntry {
            name: String::new(),
            role: String::new(),
            activated: false,
            rule_verdict: -1.0,
            qualifier: 1.0,
            verdict: 0.0,
            evidence: None,
            ground: None,
            specs: Vec::new(),
            duration: None,
            excluded: false,
        }
    }
}

impl fmt::Debug for TraceEntry {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.debug_struct("TraceEntry")
            .field("name", &self.name)
            .field("role", &self.role)
            .field("activated", &self.activated)
            .field("rule_verdict", &self.rule_verdict)
            .field("qualifier", &self.qualifier)
            .field("verdict", &self.verdict)
            .field("evidence", &self.evidence.is_some())
            .field("ground", &self.ground.is_some())
            .field("specs", &self.specs)
            .field("duration", &self.duration)
            .field("excluded", &self.excluded)
            .finish()
    }
}

/// 적용된 warrant 하나의 평가 결과.
#[derive(Clone, Default)]
pub struct EvalResult {
    pub name: String,
    pub verdict: f64,
    pub evidence: Option<Rc<dyn Any>>,
    /// 지지와 예외 게이트가 반영된 적용도.
    pub applicability: f64,
    /// `EvalOption::trace`가 켜졌을 때만 채운다.
    pub trace: Vec<TraceEntry>,
    pub tick_trace: Option<TickTrace>,
    #[doc(hidden)]
    pub next_forces: Vec<f64>,
}

#[derive(Clone, Debug, Default)]
pub struct TickTrace {
    pub previous: f64,
    pub raw: f64,
    pub retained: f64,
    pub edges: Vec<TickEdgeTrace>,
}

#[derive(Clone, Debug)]
pub struct TickEdgeTrace {
    pub source: String,
    pub target: String,
    pub base: f64,
    pub current: f64,
    pub activation: f64,
    pub next: f64,
}

impl fmt::Debug for EvalResult {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.debug_struct("EvalResult")
            .field("name", &self.name)
            .field("verdict", &self.verdict)
            .field("evidence", &self.evidence.is_some())
            .field("applicability", &self.applicability)
            .field("trace", &self.trace)
            .finish()
    }
}

/// 한 Run의 결과: warrant 결과와 전 노드 trace.
#[derive(Debug, Clone)]
pub struct RunResult {
    pub results: Vec<EvalResult>,
    pub trace: Trace,
}

/// 평가 결과에 대한 기대값. 통과면 `Ok`, 실패면 사유.
pub type Expectation = Box<dyn Fn(&[EvalResult]) -> Result<(), String>>;

/// 테이블 주도 시험 케이스(러너는 없다. Python·TS와 같다).
pub struct TestCase {
    pub name: String,
    /// `None`이면 사용자가 빈 컨텍스트를 쓴다.
    pub context: Option<Rc<dyn Context>>,
    pub option: EvalOption,
    pub expect: Expectation,
}
