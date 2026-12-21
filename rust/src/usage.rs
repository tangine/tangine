use std::collections::HashSet;
use std::error::Error;

use yaml_rust2::parser::{Event, MarkedEventReceiver, Parser};
use yaml_rust2::scanner::Marker;

use crate::go_type_expr::is_go_type_expr;

/// usage `in:`에서 "아무 입력 이름"을 뜻하는 이름 `"*"`(Go `WildcardName`).
/// YAML에서 따옴표로 감싸야 하고 `in:`의 유일한 항목이어야 한다.
pub const WILDCARD_NAME: &str = "*";

/// usage 매개변수 하나: kebab-case 이름과 Go 형 이름(Go `Param`). 이름 `"*"`(`in:`에서만)는
/// 아무 입력 이름이다. TANGDOWN 문서가 언어를 바꿔도 그대로 돌도록 형 이름은 Go 것을 그대로 쓴다.
#[derive(Debug, Clone, PartialEq, Eq, Default)]
pub struct Param {
    pub name: String,
    pub r#type: String,
}

/// `FuncEntry::usage`를 읽은 꼴, 원문 순서(Go `Usage`). 구역이 없으면 `None`(Go nil).
#[derive(Debug, Clone, PartialEq, Eq, Default)]
pub struct Usage {
    pub r#in: Option<Vec<Param>>,
    pub out: Option<Vec<Param>>,
}

/// 읽은 YAML 노드(Go `yaml.Node`의 필요한 부분만).
#[derive(Debug)]
enum Node {
    Scalar(String),
    Map(Vec<(Node, Node)>),
    Seq,
    Alias,
}

#[derive(Default)]
struct Builder {
    stack: Vec<Frame>,
    docs: Vec<Option<Node>>,
}

enum Frame {
    Doc(Option<Node>),
    Map(Vec<Node>),
    Seq(usize),
}

impl Builder {
    fn push(&mut self, n: Node) {
        match self.stack.last_mut() {
            Some(Frame::Doc(slot)) => *slot = Some(n),
            Some(Frame::Map(items)) => items.push(n),
            Some(Frame::Seq(count)) => *count += 1,
            None => {}
        }
    }
}

impl MarkedEventReceiver for Builder {
    fn on_event(&mut self, ev: Event, _mark: Marker) {
        match ev {
            Event::DocumentStart => self.stack.push(Frame::Doc(None)),
            Event::DocumentEnd => {
                if let Some(Frame::Doc(n)) = self.stack.pop() {
                    self.docs.push(n);
                }
            }
            Event::Scalar(v, ..) => self.push(Node::Scalar(v)),
            Event::Alias(_) => self.push(Node::Alias),
            Event::MappingStart(..) => self.stack.push(Frame::Map(Vec::new())),
            Event::MappingEnd => {
                if let Some(Frame::Map(items)) = self.stack.pop() {
                    let mut pairs = Vec::new();
                    let mut it = items.into_iter();
                    while let (Some(k), Some(v)) = (it.next(), it.next()) {
                        pairs.push((k, v));
                    }
                    self.push(Node::Map(pairs));
                }
            }
            Event::SequenceStart(..) => self.stack.push(Frame::Seq(0)),
            Event::SequenceEnd => {
                self.stack.pop();
                self.push(Node::Seq);
            }
            _ => {}
        }
    }
}

fn kind_is_map(n: &Node) -> bool {
    matches!(n, Node::Map(_))
}

fn scalar_value(n: &Node) -> String {
    match n {
        Node::Scalar(s) => s.clone(),
        _ => String::new(),
    }
}

/// 소문자 kebab-case(`^[a-z][a-z0-9]*(-[a-z0-9]+)*$`)인가(Go `kebabPattern`).
fn is_kebab(s: &str) -> bool {
    let b = s.as_bytes();
    if b.is_empty() || !b[0].is_ascii_lowercase() {
        return false;
    }
    let mut prev_dash = false;
    for &c in &b[1..] {
        match c {
            b'-' if prev_dash => return false,
            b'-' => prev_dash = true,
            b'a'..=b'z' | b'0'..=b'9' => prev_dash = false,
            _ => return false,
        }
    }
    !prev_dash
}

/// 이름이 kebab-case(또는 `in:`의 `"*"`)이고 형이 Go 형 표현인지 본다(Go `validateParam`).
pub(crate) fn validate_param(section: &str, p: &Param) -> Result<(), String> {
    if p.name == WILDCARD_NAME && section != "in" {
        return Err(format!(
            "name {WILDCARD_NAME:?} (any input name) is allowed only in in:"
        ));
    }
    if p.name != WILDCARD_NAME && !is_kebab(&p.name) {
        return Err("name must be lowercase kebab-case".into());
    }
    if !is_go_type_expr(&p.r#type) {
        return Err(format!("type {:?} is not a Go type", p.r#type));
    }
    Ok(())
}

fn parse_usage_params(section: &str, node: &Node) -> Result<Vec<Param>, String> {
    let Node::Map(pairs) = node else {
        return Err(format!("usage: {section} must be a map of name: type"));
    };
    let mut params = Vec::new();
    let mut seen = HashSet::new();
    for (k, v) in pairs {
        let key = scalar_value(k);
        let Node::Scalar(ty) = v else {
            return Err(format!(
                "usage: {section}.{key}: type must be a string (quote types like \"[]T\" or \"*T\")"
            ));
        };
        if !seen.insert(key.clone()) {
            return Err(format!("usage: {section}.{key}: duplicate name"));
        }
        let p = Param {
            name: key.clone(),
            r#type: ty.clone(),
        };
        validate_param(section, &p).map_err(|e| format!("usage: {section}.{key}: {e}"))?;
        params.push(p);
    }
    if seen.contains(WILDCARD_NAME) && params.len() > 1 {
        return Err(format!(
            "usage: {section}: {WILDCARD_NAME:?} (any input name) must be the only name"
        ));
    }
    Ok(params)
}

fn parse_usage_section(u: &mut Usage, key: &str, node: &Node) -> Result<(), String> {
    match key {
        "in" | "out" => {
            let slot = if key == "in" { &mut u.r#in } else { &mut u.out };
            if slot.is_some() {
                return Err(format!("usage: duplicate {key:?}"));
            }
            *slot = Some(parse_usage_params(key, node)?);
            Ok(())
        }
        _ => Err(format!("usage: unknown key {key:?} (want in or out)")),
    }
}

/// `FuncEntry::usage` YAML을 읽는다(Go `ParseUsage`). 맨 위는 `in`과 `out`만 키로 갖는
/// 맵이고, 각각 kebab-case 이름 → Go 형 이름 맵이다. YAML이 잘못 읽을 형 이름(`[`나 `*`로
/// 시작)은 따옴표로 감싸야 한다. 빈 문자열은 빈 `Usage`다. `in:`의 따옴표 이름 `"*"`
/// (`"*": any`)는 와일드카드로, 유일한 `in:` 항목이어야 한다.
pub fn parse_usage(s: &str) -> Result<Usage, Box<dyn Error>> {
    let mut b = Builder::default();
    let mut parser = Parser::new_from_str(s);
    parser
        .load(&mut b, false)
        .map_err(|e| format!("usage: {e}"))?;
    let Some(Some(root)) = b.docs.into_iter().next() else {
        return Ok(Usage::default());
    };
    if !kind_is_map(&root) {
        return Err("usage: top level must be a map with in/out".into());
    }
    let mut u = Usage::default();
    if let Node::Map(pairs) = &root {
        for (k, v) in pairs {
            parse_usage_section(&mut u, &scalar_value(k), v)?;
        }
    }
    Ok(u)
}

#[cfg(test)]
mod tests {
    use super::*;

    fn param(n: &str, t: &str) -> Param {
        Param {
            name: n.into(),
            r#type: t.into(),
        }
    }

    // parse_usage_test.go
    #[test]
    fn test_parse_usage() {
        let u =
            parse_usage("in:\n  list: \"[]map[string]any\"\n  key: string\nout:\n  total: int64\n")
                .unwrap();
        let want = Usage {
            r#in: Some(vec![
                param("list", "[]map[string]any"),
                param("key", "string"),
            ]),
            out: Some(vec![param("total", "int64")]),
        };
        assert_eq!(u, want);
        let u = parse_usage("").unwrap();
        assert!(u.r#in.is_none() && u.out.is_none());
        for (src, msg) in [
            ("in: [", "usage:"),
            ("just text", "top level"),
            ("foo: {}", "unknown key"),
            ("in:\n  A: string", "kebab"),
        ] {
            let err = parse_usage(src).expect_err(src).to_string();
            assert!(err.contains(msg), "{src:?}: want {msg:?}, got {err}");
        }
    }

    // parse_usage_section_test.go
    #[test]
    fn test_parse_usage_section() {
        for (src, msg) in [
            ("in: {}\nin: {}", "duplicate \"in\""),
            ("out: {}\nout: {}", "duplicate \"out\""),
            ("in: {}\nout: {}\nx: 1", "unknown key \"x\""),
            ("out: 3", "must be a map"),
        ] {
            let err = parse_usage(src).expect_err(src).to_string();
            assert!(err.contains(msg), "{src:?}: want {msg:?}, got {err}");
        }
        let u = parse_usage("out:\n  a: int64\nin:\n  b: string\n").unwrap();
        assert_eq!(u.out.unwrap()[0].name, "a");
        assert_eq!(u.r#in.unwrap()[0].name, "b");
    }

    // parse_usage_params_test.go
    #[test]
    fn test_parse_usage_params() {
        for (src, msg) in [
            ("in: [a]", "must be a map"),
            ("in:\n  a: [x]", "type must be a string"),
            ("in:\n  a: string\n  a: int64", "duplicate name"),
            ("in:\n  user-id: \"1+2\"", "not a Go type"),
            ("in:\n  \"*\": any\n  a: int64", "must be the only name"),
            ("in:\n  a: int64\n  \"*\": any", "must be the only name"),
            ("out:\n  \"*\": any", "allowed only in in:"),
        ] {
            let err = parse_usage(src).expect_err(src).to_string();
            assert!(err.contains(msg), "{src:?}: want {msg:?}, got {err}");
        }
        let u = parse_usage("in:\n  token-hash: string\n  user-id: int64\n").unwrap();
        let i = u.r#in.unwrap();
        assert!(i.len() == 2 && i[1].name == "user-id");
        let u = parse_usage("in:\n  \"*\": any\n").unwrap();
        assert_eq!(u.r#in.unwrap(), vec![param("*", "any")]);
    }

    // validate_param_test.go
    #[test]
    fn test_validate_param() {
        for p in [
            param("a", "string"),
            param("user-id", "int64"),
            param("x2-y", "[]map[string]any"),
            param("t", "*time.Time"),
            param("*", "any"),
        ] {
            assert!(validate_param("in", &p).is_ok(), "{p:?}");
        }
        for p in [
            param("userId", "string"),
            param("a_b", "string"),
            param("-a", "string"),
            param("a-", "string"),
            param("a", "[["),
            param("a", "1"),
            param("a", ""),
            param("*", "1"),
        ] {
            assert!(validate_param("in", &p).is_err(), "{p:?}");
        }
        assert!(validate_param("out", &param("*", "any")).is_err());
    }
}
