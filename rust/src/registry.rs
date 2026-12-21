use std::any::Any;
use std::collections::BTreeMap;
use std::error::Error;
use std::fs;
use std::path::Path;
use std::rc::Rc;

use crate::types::{Context, Spec};
use crate::usage::parse_usage;

/// 등록한 함수(Go `FuncEntry.Fn`). Go는 `any`에 함수를 담고 `KindOf`로 모양을 가리지만,
/// Rust는 모양을 형으로 나눈다.
/// rule 함수 포인터 형.
pub type RuleFn =
    fn(&dyn Context, &[Rc<dyn Spec>]) -> Result<(f64, Option<Rc<dyn Any>>), Box<dyn Error>>;
/// do 함수 포인터 형.
pub type DoFn = fn(&dyn Context, &[Rc<dyn Spec>]) -> Result<(), Box<dyn Error>>;

#[derive(Clone, Copy)]
pub enum Func {
    /// rule: 판정만 한다. verdict ∈ [-1, 1]와 증거.
    Rule(RuleFn),
    /// do: 실행하고 선언한 출력만 ctx에 쓴다.
    Do(DoFn),
}

/// Registry 항목 하나: 함수와 YAML usage(in/out 이름과 Go 형)(Go `FuncEntry`).
/// rule에는 `out:`이 없다. `in:`은 와일드카드 `"*": T` 하나만 둘 수도 있다.
#[derive(Clone, Copy)]
pub struct FuncEntry {
    pub func: Func,
    pub usage: &'static str,
}

/// 패키지가 TANGDOWN에 내놓는 rule·do 함수 목록(Go `Registry`). 키는 TANGDOWN가 부르는 이름
/// (Go 함수 이름과 같은 PascalCase)이다. 패키지마다 `FUNCS` 하나를 둔다.
///
/// ```
/// use std::any::Any;
/// use std::collections::BTreeMap;
/// use std::error::Error;
/// use std::rc::Rc;
/// use tangine::{Context, Func, FuncEntry, Registry, Spec};
///
/// fn sum(_: &dyn Context, _: &[Rc<dyn Spec>]) -> Result<(), Box<dyn Error>> { Ok(()) }
///
/// let funcs = Registry(BTreeMap::from([(
///     "Sum",
///     FuncEntry { func: Func::Do(sum), usage: "in:\n  list: \"[]map[string]any\"\nout:\n  total: int64\n" },
/// )]));
/// assert!(funcs.validate().is_ok());
/// ```
#[derive(Clone, Default)]
pub struct Registry(pub BTreeMap<&'static str, FuncEntry>);

fn join(errs: Vec<String>) -> Result<(), Box<dyn Error>> {
    if errs.is_empty() {
        Ok(())
    } else {
        Err(errs.join("\n").into())
    }
}

/// 항목 하나를 본다(Go `validateEntry`). Go는 키가 `Fn`의 함수 이름과 같은지도 보지만,
/// Rust 함수 포인터에는 이름이 없어 그 대조는 `Registry::check`의 소스 대조로 한다.
fn validate_entry(name: &str, e: &FuncEntry) -> Result<(), String> {
    let u = parse_usage(e.usage).map_err(|err| format!("{name}: {err}"))?;
    if matches!(e.func, Func::Rule(_)) && u.out.as_ref().is_some_and(|o| !o.is_empty()) {
        return Err(format!("{name}: a rule has no out"));
    }
    Ok(())
}

impl Registry {
    /// 모든 항목을 키 순서로 보고 오류를 모은다(Go `Registry.Validate`): usage가 kebab-case
    /// 이름(또는 `in:` 와일드카드 `"*"`)과 Go 형으로 읽히고, rule에는 `out:`이 없다.
    pub fn validate(&self) -> Result<(), Box<dyn Error>> {
        join(
            self.0
                .iter()
                .filter_map(|(name, e)| validate_entry(name, e).err())
                .collect(),
        )
    }

    /// `validate`를 하고 R2를 `dir`의 Rust 소스(시험 파일 제외)와 대조한다(Go `Registry.Check`):
    /// rule·do 시그니처를 가진 맨 위 `pub fn`은 모두 Registry에 있어야 하고(키의 snake_case가
    /// 함수 이름), Registry 키는 모두 거기 선언된 그런 함수여야 한다. 각 모듈 시험에서 부른다.
    pub fn check(&self, dir: impl AsRef<Path>) -> Result<(), Box<dyn Error>> {
        let dir = dir.as_ref();
        let declared = scan_rule_do_funcs(dir)?;
        let mut errs = Vec::new();
        if let Err(e) = self.validate() {
            errs.push(e.to_string());
        }
        let keys: Vec<String> = self.0.keys().map(|k| snake_case(k)).collect();
        for name in &declared {
            if !keys.contains(name) {
                errs.push(format!(
                    "{name}: exported rule/do func is missing from Funcs"
                ));
            }
        }
        for key in self.0.keys() {
            if !declared.contains(&snake_case(key)) {
                errs.push(format!(
                    "{key}: in Funcs but not an exported rule/do func of {}",
                    dir.display()
                ));
            }
        }
        join(errs)
    }
}

/// TANGDOWN 이름(PascalCase, 약어 포함)을 Rust 함수 이름으로 바꾼다: `IsCEOOverride` →
/// `is_ceo_override`, `JSONStatus` → `json_status`.
pub(crate) fn snake_case(s: &str) -> String {
    let cs: Vec<char> = s.chars().collect();
    let mut out = String::new();
    for (i, &c) in cs.iter().enumerate() {
        if c.is_uppercase() && i > 0 {
            let prev = cs[i - 1];
            let next_lower = cs.get(i + 1).is_some_and(|n| n.is_lowercase());
            if prev.is_lowercase() || prev.is_ascii_digit() || (prev.is_uppercase() && next_lower) {
                out.push('_');
            }
        }
        out.extend(c.to_lowercase());
    }
    out
}

/// `dir`의 시험 아닌 `.rs` 파일에서 rule·do 시그니처를 가진 맨 위 `pub fn` 이름을 정렬해
/// 돌려준다(Go `scanRuleDoFuncs`). `*_test.rs`와 `tests.rs`는 시험 파일로 본다.
pub(crate) fn scan_rule_do_funcs(dir: &Path) -> Result<Vec<String>, Box<dyn Error>> {
    let mut names = Vec::new();
    for entry in fs::read_dir(dir)? {
        let entry = entry?;
        let n = entry.file_name().to_string_lossy().to_string();
        if entry.file_type()?.is_dir()
            || !n.ends_with(".rs")
            || n.ends_with("_test.rs")
            || n == "tests.rs"
        {
            continue;
        }
        let src = fs::read_to_string(entry.path())?;
        names.extend(
            rule_do_funcs_in_file(&src).map_err(|e| format!("{}: {e}", entry.path().display()))?,
        );
    }
    names.sort();
    Ok(names)
}

/// 소스 한 파일에서 들여쓰지 않은(맨 위, impl·mod 밖) `pub fn` 중 rule·do 시그니처인 것의
/// 이름(Go `ruleDoFuncsInFile`). 시그니처가 닫히지 않으면 오류다.
pub(crate) fn rule_do_funcs_in_file(src: &str) -> Result<Vec<String>, String> {
    let mut names = Vec::new();
    let mut offset = 0;
    for line in src.split_inclusive('\n') {
        let start = offset;
        offset += line.len();
        let Some(rest) = line.strip_prefix("pub fn ") else {
            continue;
        };
        let name: String = rest
            .chars()
            .take_while(|c| c.is_alphanumeric() || *c == '_')
            .collect();
        let after = &rest[name.len()..];
        if name.is_empty() || !after.trim_start().starts_with('(') {
            continue; // 제네릭 함수 등
        }
        let sig =
            signature_text(&src[start..]).ok_or_else(|| format!("unclosed signature of {name}"))?;
        if is_rule_do_signature(&sig) {
            names.push(name);
        }
    }
    Ok(names)
}

/// `pub fn` 줄부터 본문 `{`(또는 `;`) 앞까지의 시그니처 글자.
fn signature_text(s: &str) -> Option<String> {
    let open = s.find('(')?;
    let mut depth = 0i32;
    let mut close = None;
    for (i, c) in s[open..].char_indices() {
        match c {
            '(' => depth += 1,
            ')' => {
                depth -= 1;
                if depth == 0 {
                    close = Some(open + i);
                    break;
                }
            }
            _ => {}
        }
    }
    let close = close?;
    let end = s[close..].find(['{', ';'])? + close;
    Some(s[..end].to_string())
}

/// 정규화한 시그니처가 `(&dyn Context, &[Rc<dyn Spec>])`를 받고 `Result<(), Box<dyn Error>>`
/// (do) 또는 `Result<(f64|bool, Option<Rc<dyn Any>>), Box<dyn Error>>`(rule)를 돌려주는지
/// (Go `isRuleDoSignature`). `std::…::`·`tangine::` 한정은 떼고 본다.
pub(crate) fn is_rule_do_signature(sig: &str) -> bool {
    let mut n: String = sig.chars().filter(|c| !c.is_whitespace()).collect();
    for q in ["std::rc::", "std::any::", "std::error::", "tangine::"] {
        n = n.replace(q, "");
    }
    let Some(open) = n.find('(') else {
        return false;
    };
    let mut depth = 0i32;
    let mut close = None;
    for (i, c) in n[open..].char_indices() {
        match c {
            '(' => depth += 1,
            ')' => {
                depth -= 1;
                if depth == 0 {
                    close = Some(open + i);
                    break;
                }
            }
            _ => {}
        }
    }
    let Some(close) = close else {
        return false;
    };
    let params = split_top(&n[open + 1..close]);
    if params.len() != 2 {
        return false;
    }
    let ty = |p: &str| {
        p.split_once(':')
            .map(|(_, t)| t.to_string())
            .unwrap_or_default()
    };
    if ty(&params[0]) != "&dynContext" || ty(&params[1]) != "&[Rc<dynSpec>]" {
        return false;
    }
    let Some(ret) = n[close + 1..].strip_prefix("->") else {
        return false;
    };
    matches!(
        ret,
        "Result<(),Box<dynError>>"
            | "Result<(f64,Option<Rc<dynAny>>),Box<dynError>>"
            | "Result<(bool,Option<Rc<dynAny>>),Box<dynError>>"
    )
}

/// 맨 위 쉼표로 나눈다(꺾쇠·괄호·대괄호 안 쉼표는 무시, 끝 쉼표 허용).
fn split_top(s: &str) -> Vec<String> {
    let mut out = Vec::new();
    let mut depth = 0i32;
    let mut cur = String::new();
    for c in s.chars() {
        match c {
            '<' | '(' | '[' => depth += 1,
            '>' | ')' | ']' => depth -= 1,
            ',' if depth == 0 => {
                out.push(std::mem::take(&mut cur));
                continue;
            }
            _ => {}
        }
        cur.push(c);
    }
    if !cur.is_empty() {
        out.push(cur);
    }
    out
}

#[cfg(test)]
mod tests {
    use super::*;

    type Verdict = Result<(f64, Option<Rc<dyn Any>>), Box<dyn Error>>;
    fn reg_rule(_: &dyn Context, _: &[Rc<dyn Spec>]) -> Verdict {
        Ok((1.0, None))
    }
    fn reg_do(_: &dyn Context, _: &[Rc<dyn Spec>]) -> Result<(), Box<dyn Error>> {
        Ok(())
    }

    fn entry(func: Func, usage: &'static str) -> FuncEntry {
        FuncEntry { func, usage }
    }

    fn tempdir(tag: &str) -> std::path::PathBuf {
        let d = std::env::temp_dir().join(format!(
            "tangine-registry-{tag}-{}-{:?}",
            std::process::id(),
            std::thread::current().id()
        ));
        fs::create_dir_all(&d).unwrap();
        d
    }

    const RULE_SRC: &str = "pub fn reg_rule(ctx: &dyn Context, specs: &[Rc<dyn Spec>]) -> Result<(f64, Option<Rc<dyn Any>>), Box<dyn Error>> { Ok((1.0, None)) }\n";
    const DO_SRC: &str = "pub fn reg_do(\n    ctx: &dyn tangine::Context,\n    specs: &[std::rc::Rc<dyn tangine::Spec>],\n) -> Result<(), Box<dyn std::error::Error>> {\n    Ok(())\n}\n";

    // registry_check_test.go
    #[test]
    fn test_registry_check() {
        let dir = tempdir("check");
        fs::write(dir.join("a.rs"), format!("{RULE_SRC}{DO_SRC}")).unwrap();
        let full = Registry(BTreeMap::from([
            ("RegRule", entry(Func::Rule(reg_rule), "")),
            ("RegDo", entry(Func::Do(reg_do), "")),
        ]));
        full.check(&dir).expect("matching registry");
        let err = Registry(BTreeMap::from([
            ("RegRule", entry(Func::Rule(reg_rule), "")),
            ("RegBool", entry(Func::Rule(reg_rule), "x: 1")),
        ]))
        .check(&dir)
        .unwrap_err()
        .to_string();
        for msg in [
            "reg_do: exported rule/do func is missing",
            "RegBool: in Funcs but not",
            "RegBool: usage",
        ] {
            assert!(err.contains(msg), "want {msg:?} in {err}");
        }
        assert!(full.check(dir.join("missing")).is_err());
    }

    // registry_validate_test.go
    #[test]
    fn test_registry_validate() {
        let ok = Registry(BTreeMap::from([
            ("RegRule", entry(Func::Rule(reg_rule), "in:\n  a: string\n")),
            (
                "RegBool",
                entry(Func::Rule(reg_rule), "in:\n  \"*\": any\n"),
            ),
            (
                "RegDo",
                entry(Func::Do(reg_do), "in:\n  a: string\nout:\n  a: int64\n"),
            ),
        ]));
        ok.validate().expect("valid registry");
        let bad = Registry(BTreeMap::from([
            ("B", entry(Func::Do(reg_do), "x: 1")),
            ("A", entry(Func::Rule(reg_rule), "out:\n  x: int64\n")),
        ]));
        let err = bad.validate().unwrap_err().to_string();
        assert!(err.find("A:").unwrap() < err.find("B:").unwrap(), "{err}");
    }

    // validate_entry_test.go (함수 모양·이름 대조 경우는 Rust 형이 막으므로 뺐다)
    #[test]
    fn test_validate_entry() {
        assert!(validate_entry("RegDo", &entry(Func::Do(reg_do), "out:\n  x: int64\n")).is_ok());
        let e =
            validate_entry("RegDo", &entry(Func::Do(reg_do), "in:\n  Bad: string\n")).unwrap_err();
        assert!(e.contains("kebab"), "{e}");
        let e = validate_entry(
            "RegRule",
            &entry(Func::Rule(reg_rule), "out:\n  x: int64\n"),
        )
        .unwrap_err();
        assert!(e.contains("rule has no out"), "{e}");
    }

    // scan_rule_do_funcs_test.go
    #[test]
    fn test_scan_rule_do_funcs() {
        let dir = tempdir("scan");
        fs::write(dir.join("b.rs"), DO_SRC.replace("reg_do", "b")).unwrap();
        fs::write(
            dir.join("a.rs"),
            "pub fn a(c: &dyn Context, s: &[Rc<dyn Spec>]) -> Result<(bool, Option<Rc<dyn Any>>), Box<dyn Error>> { Ok((true, None)) }\n",
        )
        .unwrap();
        fs::write(dir.join("a_test.rs"), DO_SRC.replace("reg_do", "t")).unwrap();
        fs::write(dir.join("notes.txt"), "pub fn n() {}").unwrap();
        fs::create_dir_all(dir.join("sub.rs")).unwrap();
        assert_eq!(scan_rule_do_funcs(&dir).unwrap(), vec!["a", "b"]);
        fs::write(dir.join("z.rs"), "pub fn z(").unwrap();
        assert!(scan_rule_do_funcs(&dir).is_err(), "want parse error");
        assert!(
            scan_rule_do_funcs(&dir.join("none")).is_err(),
            "want read error"
        );
    }

    // rule_do_funcs_in_file_test.go
    #[test]
    fn test_rule_do_funcs_in_file() {
        let src = "pub static V: i32 = 1;\n\
            pub fn do_it(c: &dyn Context, s: &[Rc<dyn Spec>]) -> Result<(), Box<dyn Error>> { Ok(()) }\n\
            fn lower(c: &dyn Context, s: &[Rc<dyn Spec>]) -> Result<(), Box<dyn Error>> { Ok(()) }\n\
            pub struct R;\n\
            impl R {\n    pub fn m(c: &dyn Context, s: &[Rc<dyn Spec>]) -> Result<(), Box<dyn Error>> { Ok(()) }\n}\n\
            pub fn other(x: i32) -> Result<(), Box<dyn Error>> { Ok(()) }\n";
        assert_eq!(rule_do_funcs_in_file(src).unwrap(), vec!["do_it"]);
    }

    // is_rule_do_signature_test.go
    #[test]
    fn test_is_rule_do_signature() {
        let c = "c: &dyn Context, s: &[Rc<dyn Spec>]";
        for (sig, want) in [
            (format!("pub fn f({c}) -> Result<(), Box<dyn Error>>"), true),
            (format!("pub fn f({c}) -> Result<(f64, Option<Rc<dyn Any>>), Box<dyn Error>>"), true),
            (format!("pub fn f({c},) -> Result<(bool, Option<Rc<dyn std::any::Any>>), Box<dyn Error>>"), true),
            (format!("pub fn f({c}) -> Result<(Option<Rc<dyn Any>>, f64), Box<dyn Error>>"), false),
            (format!("pub fn f({c}) -> Result<(f64, String), Box<dyn Error>>"), false),
            (format!("pub fn f({c})"), false),
            (format!("pub fn f({c}) -> i32"), false),
            ("pub fn f(c: &dyn Context) -> Result<(), Box<dyn Error>>".to_string(), false),
            ("pub fn f(c: &[Rc<dyn Spec>], s: &dyn Context) -> Result<(), Box<dyn Error>>".to_string(), false),
            ("pub fn f(c: &dyn Context, s: &[Rc<dyn other::Spec>]) -> Result<(), Box<dyn Error>>".to_string(), false),
        ] {
            assert_eq!(is_rule_do_signature(&sig), want, "{sig}");
        }
    }

    #[test]
    fn test_snake_case() {
        for (k, want) in [
            ("IsEmpty", "is_empty"),
            ("IsCEOOverride", "is_ceo_override"),
            ("JSONStatus", "json_status"),
            ("IsIPInList", "is_ip_in_list"),
            ("SanitizeHTML", "sanitize_html"),
            ("PresignURL", "presign_url"),
            ("NewTotpSecret", "new_totp_secret"),
            ("JSON", "json"),
            ("IsNSFW", "is_nsfw"),
        ] {
            assert_eq!(snake_case(k), want);
        }
    }
}
