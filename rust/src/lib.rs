//! toulmin — Toulmin 논증 모델 기반 규칙 엔진의 Rust 포트.
//!
//! 규칙은 함수, 예외는 그래프 간선이다. Go 코어(`go/pkg/toulmin`)와
//! Python·TypeScript·C 포트와 동작을 일치시킨다.
//!
//! verdict는 h-Categoriser로 계산하는 연속값 `[-1, +1]`이다:
//!
//! ```text
//! a       = (v + 1) / 2                              자기 적용도 (v = 규칙 함수의 verdict)
//! S       = Σ_반박  F · (v_j + 1) / 2                 반박(Counter): 분모
//! a_eff   = a · Π_예외 (1 − F · (v_j + 1) / 2)        예외(Except): 곱셈 게이트
//! raw     = q · a_eff / (1 + S)
//! verdict = 2 × raw − 1
//! ```
//!
//! ```
//! use std::rc::Rc;
//! use toulmin::{Context, Graph, MapContext};
//!
//! let g = Graph::new("api:access");
//! let auth = g.rule(|ctx: &dyn Context, _: &[Rc<dyn toulmin::Spec>]| {
//!     Ok((ctx.get("user").is_some(), None))
//! }).unwrap();
//! let blocked = g.counter(|ctx: &dyn Context, _: &[Rc<dyn toulmin::Spec>]| {
//!     Ok((ctx.get("blocked").is_some(), None))
//! }).unwrap();
//! blocked.attacks(&auth).unwrap();
//!
//! let ctx: Rc<dyn Context> = Rc::new(MapContext::new());
//! ctx.set("user", Rc::new("alice"));
//! let results = g.evaluate(&ctx, None).unwrap();
//! assert_eq!(results[0].verdict, 1.0);
//! ```

mod arg;
mod context;
mod ctx_ref;
mod detect_cycle;
mod detect_run_cycle;
mod error;
mod evaluate;
mod expectations;
mod fact;
mod format_float;
mod go_type_expr;
mod graph;
mod in_spec;
mod judgment;
mod out_spec;
mod path;
mod quantify;
mod registry;
mod rule;
mod rule_id;
mod string_list_spec;
mod trace;
mod types;
mod usage;
mod value_fmt;

pub use arg::{arg, opt_arg, specs_get, specs_set};
pub use context::MapContext;
pub use ctx_ref::CtxRef;
pub use error::{Error, ErrorKind};
pub use expectations::{no_result, verdict_above, verdict_at_most, verdict_between};
pub use fact::Fact;
pub use graph::Graph;
pub use in_spec::InSpec;
pub use out_spec::OutSpec;
pub use registry::{DoFn, Func, FuncEntry, Registry, RuleFn};
pub use rule::Rule;
pub use string_list_spec::{StringListSpec, StringLister};
pub use trace::Trace;
pub use types::{
    find_spec, Context, EvalMethod, EvalOption, EvalResult, Expectation, IntoVerdict, NodeHandler,
    RuleFunc, RunResult, Spec, Strength, TestCase, TraceEntry,
};
pub use usage::{parse_usage, Param, Usage, WILDCARD_NAME};
