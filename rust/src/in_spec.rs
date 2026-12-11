use std::any::Any;
use std::collections::HashSet;
use std::error::Error;
use std::fmt;
use std::rc::Rc;
use std::sync::Mutex;

use crate::ctx_ref::CtxRef;
use crate::path::{read_path, resolve_refs, validate_path};
use crate::types::{Context, Spec};
use crate::value_fmt::fmt_value;

/// do/rule 입력 하나(Go `InSpec`). `path`가 있으면(1–2단계) 호출 시점에 ctx에서 읽고,
/// 없으면 `value`가 리터럴이다(문자열은 `String`, 수는 `i64`).
///
/// 값의 관례(Go `any` 대응): nil은 `()`, `map[string]any`는
/// `HashMap<String, Rc<dyn Any>>`, `[]any`는 `Vec<Rc<dyn Any>>`다.
/// `Default`의 `value`는 nil(`Rc::new(())`)이다.
///
/// ```
/// use std::rc::Rc;
/// use toulmin::InSpec;
///
/// let list = InSpec { name: "list".into(), path: vec!["exam-list".into()], ..Default::default() };
/// let key = InSpec { name: "key".into(), value: Rc::new("money".to_string()), ..Default::default() };
/// assert_eq!(list.path.len(), 1);
/// assert_eq!(key.name, "key");
/// ```
#[derive(Clone)]
pub struct InSpec {
    pub name: String,
    pub path: Vec<String>,
    pub value: Rc<dyn Any>,
}

impl Default for InSpec {
    fn default() -> Self {
        InSpec {
            name: String::new(),
            path: Vec::new(),
            value: Rc::new(()),
        }
    }
}

impl fmt::Debug for InSpec {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.debug_struct("InSpec")
            .field("name", &self.name)
            .field("path", &self.path)
            .field("value", &format_args!("{}", fmt_value(self.value.as_ref())))
            .finish()
    }
}

impl Spec for InSpec {
    /// `"in:" + name` — 같은 이름의 `OutSpec`과 겹치지 않는다.
    fn spec_name(&self) -> &str {
        intern(format!("in:{}", self.name))
    }

    /// 이름이 있어야 하고, `path`가 있으면 비지 않은 1–2단계여야 한다.
    fn validate(&self) -> Result<(), Box<dyn Error>> {
        if self.name.is_empty() {
            return Err("in spec: name is empty".into());
        }
        if self.path.is_empty() {
            return Ok(());
        }
        validate_path("in", &self.name, &self.path)
    }
}

impl InSpec {
    /// 이 입력이 지금 ctx에서 갖는 값(Go `InSpec.resolve`). `ok`는 `path`가 없거나
    /// `value` 자체가 풀리지 않는 `CtxRef`일 때 거짓이다. `missing`은 `value` 안에서
    /// 풀리지 않은 `CtxRef` 경로("a.b") 목록이다(안쪽 것은 결과에서 nil).
    pub(crate) fn resolve(&self, ctx: &dyn Context) -> (Rc<dyn Any>, bool, Vec<String>) {
        if !self.path.is_empty() {
            return match read_path(ctx, &self.path) {
                Some(v) => (v, true, Vec::new()),
                None => (Rc::new(()), false, Vec::new()),
            };
        }
        let mut missing = Vec::new();
        let (v, _) = resolve_refs(ctx, &self.value, &mut missing);
        let is_ref = self.value.is::<CtxRef>();
        let ok = !is_ref || missing.is_empty();
        (v, ok, missing)
    }
}

static SPEC_NAMES: Mutex<Option<HashSet<&'static str>>> = Mutex::new(None);

/// spec 이름 문자열("in:x", "out:x")을 한 번만 만들어 재사용한다. `Spec::spec_name`이
/// `&str`을 돌려주는데 이름 앞에 접두사를 붙여야 해서다. 만들어지는 문자열 수는
/// 쓰는 입출력 이름 수만큼으로 한정된다.
pub(crate) fn intern(s: String) -> &'static str {
    let mut guard = SPEC_NAMES.lock().unwrap_or_else(|e| e.into_inner());
    let set = guard.get_or_insert_with(HashSet::new);
    if let Some(found) = set.get(s.as_str()) {
        return found;
    }
    let leaked: &'static str = Box::leak(s.into_boxed_str());
    set.insert(leaked);
    leaked
}
