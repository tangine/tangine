use std::error::Error;

use crate::in_spec::intern;
use crate::path::validate_path;
use crate::types::Spec;

/// do 출력 하나가 쓰일 ctx 경로(1–2단계)(Go `OutSpec`).
///
/// ```
/// use toulmin::OutSpec;
///
/// let total = OutSpec { name: "total".into(), path: vec!["total".into()] };
/// assert_eq!(total.path, vec!["total".to_string()]);
/// ```
#[derive(Debug, Clone, Default, PartialEq, Eq)]
pub struct OutSpec {
    pub name: String,
    pub path: Vec<String>,
}

impl Spec for OutSpec {
    /// `"out:" + name` — 같은 이름의 `InSpec`과 겹치지 않는다.
    fn spec_name(&self) -> &str {
        intern(format!("out:{}", self.name))
    }

    /// 이름이 있어야 하고 경로는 비지 않은 1–2단계여야 한다.
    fn validate(&self) -> Result<(), Box<dyn Error>> {
        if self.name.is_empty() {
            return Err("out spec: name is empty".into());
        }
        validate_path("out", &self.name, &self.path)
    }
}
