use std::any::Any;
use std::collections::HashMap;
use std::error::Error;
use std::rc::Rc;

use crate::ctx_ref::CtxRef;
use crate::types::Context;
use crate::value_fmt::type_name_of;

/// 맵 값(Go `map[string]any`).
pub(crate) type AnyMap = HashMap<String, Rc<dyn Any>>;
/// 목록 값(Go `[]any`).
pub(crate) type AnyList = Vec<Rc<dyn Any>>;

/// nil(`()`)인가.
pub(crate) fn is_nil(v: &dyn Any) -> bool {
    v.is::<()>()
}

/// path가 1–2단계이고 빈 단계가 없는지 본다(Go `validatePath`).
pub(crate) fn validate_path(kind: &str, name: &str, path: &[String]) -> Result<(), Box<dyn Error>> {
    if kind == "out" && path.first().is_some_and(|s| s == "judgments") {
        return Err("judgments is read-only".into());
    }
    if path.is_empty() || path.len() > 2 {
        return Err(format!(
            "{kind} spec {name:?}: path must have 1 or 2 steps, got {}",
            path.len()
        )
        .into());
    }
    if path.iter().any(|s| s.is_empty()) {
        return Err(format!("{kind} spec {name:?}: empty path step").into());
    }
    Ok(())
}

/// `cur[step]`(Go `stepInto`). `HashMap<String, Rc<dyn Any>>`만 걷는다.
/// Go는 구조체(포인터)의 공개 필드도 걷지만 Rust에는 반영(reflection)이 없어 걷지 않는다.
pub(crate) fn step_into(cur: &Rc<dyn Any>, step: &str) -> Option<Rc<dyn Any>> {
    cur.downcast_ref::<AnyMap>()
        .and_then(|m| m.get(step).cloned())
}

/// `ctx[a]` 또는 `ctx[a][b]`를 읽는다(Go `readPath`).
pub(crate) fn read_path(ctx: &dyn Context, path: &[String]) -> Option<Rc<dyn Any>> {
    let v = ctx.get(&path[0])?;
    if path.len() == 1 {
        return Some(v);
    }
    step_into(&v, &path[1])
}

/// `CtxRef` 경로를 끝까지 걷는다(Go `readRef`). 빈 경로나 없는 단계는 `None`.
pub(crate) fn read_ref(ctx: &dyn Context, path: &[String]) -> Option<Rc<dyn Any>> {
    let first = path.first()?;
    let mut v = ctx.get(first)?;
    for step in &path[1..] {
        v = step_into(&v, step)?;
    }
    Some(v)
}

/// `ctx[path[0]] = v`, 2단계면 `ctx[a]` 맵을 복사해 `b = v`를 넣은 새 맵으로 바꾼다
/// (`a`가 없거나 nil이면 새 맵). 다른 값이면 오류(Go `writePath`). path는 검증된 것이다.
pub(crate) fn write_path(
    ctx: &dyn Context,
    path: &[String],
    v: Rc<dyn Any>,
) -> Result<(), Box<dyn Error>> {
    if path.len() == 1 {
        ctx.set(&path[0], v);
        return Ok(());
    }
    let cur = ctx.get(&path[0]);
    let next = match &cur {
        None => AnyMap::new(),
        Some(c) if is_nil(c.as_ref()) => AnyMap::new(),
        Some(c) => match c.downcast_ref::<AnyMap>() {
            Some(m) => m.clone(),
            None => {
                return Err(format!(
                    "toulmin: cannot write {}[{:?}]: ctx[{:?}] is {}, not map[string]any",
                    path[0],
                    path[1],
                    path[0],
                    type_name_of(c.as_ref())
                )
                .into())
            }
        },
    };
    let mut next = next;
    next.insert(path[1].clone(), v);
    ctx.set(&path[0], Rc::new(next));
    Ok(())
}

/// `v` 안의 모든 `CtxRef`(맨 위, 또는 맵·목록 안)를 ctx의 현재 값으로 바꾼다(Go `resolveRefs`).
/// 없는 참조는 nil이 되고 경로("a.b")가 `missing`에 붙는다. 참조를 품은 맵·목록만 복사하며
/// `v`는 바꾸지 않는다. 두 번째 값은 바뀐 것이 있는지다(없으면 `v`를 그대로 돌려준다).
pub(crate) fn resolve_refs(
    ctx: &dyn Context,
    v: &Rc<dyn Any>,
    missing: &mut Vec<String>,
) -> (Rc<dyn Any>, bool) {
    if let Some(r) = v.downcast_ref::<CtxRef>() {
        return match read_ref(ctx, &r.path) {
            Some(x) => (x, true),
            None => {
                missing.push(r.path.join("."));
                (Rc::new(()), true)
            }
        };
    }
    if let Some(m) = v.downcast_ref::<AnyMap>() {
        return match resolve_map(ctx, m, missing) {
            Some(out) => (Rc::new(out), true),
            None => (v.clone(), false),
        };
    }
    if let Some(s) = v.downcast_ref::<AnyList>() {
        return match resolve_slice(ctx, s, missing) {
            Some(out) => (Rc::new(out), true),
            None => (v.clone(), false),
        };
    }
    (v.clone(), false)
}

/// 맵 값들을 풀어 복사본을 돌려준다. 참조가 없으면 `None`(Go `resolveMap`).
pub(crate) fn resolve_map(
    ctx: &dyn Context,
    m: &AnyMap,
    missing: &mut Vec<String>,
) -> Option<AnyMap> {
    let mut out: Option<AnyMap> = None;
    // Go는 맵 순회 순서가 정해져 있지 않다. 여기서는 키 순서로 돌아 missing 순서를 고정한다.
    let mut keys: Vec<&String> = m.keys().collect();
    keys.sort();
    for k in keys {
        let (r, changed) = resolve_refs(ctx, &m[k], missing);
        if changed {
            out.get_or_insert_with(|| m.clone()).insert(k.clone(), r);
        }
    }
    out
}

/// 목록 원소들을 풀어 복사본을 돌려준다. 참조가 없으면 `None`(Go `resolveSlice`).
pub(crate) fn resolve_slice(
    ctx: &dyn Context,
    s: &AnyList,
    missing: &mut Vec<String>,
) -> Option<AnyList> {
    let mut out: Option<AnyList> = None;
    for (i, e) in s.iter().enumerate() {
        let (r, changed) = resolve_refs(ctx, e, missing);
        if changed {
            out.get_or_insert_with(|| s.clone())[i] = r;
        }
    }
    out
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::MapContext;

    fn s(v: &str) -> Rc<dyn Any> {
        Rc::new(v.to_string())
    }
    fn p(parts: &[&str]) -> Vec<String> {
        parts.iter().map(|x| x.to_string()).collect()
    }
    fn r(parts: &[&str]) -> Rc<dyn Any> {
        Rc::new(CtxRef { path: p(parts) })
    }

    // read_path_test.go
    #[test]
    fn test_read_path() {
        let ctx = MapContext::new();
        let mut m = AnyMap::new();
        m.insert("user-id".into(), Rc::new(7i64));
        ctx.set("user", Rc::new(m));
        assert!(read_path(&ctx, &p(&["user"])).is_some());
        assert!(read_path(&ctx, &p(&["none", "x"])).is_none());
        let v = read_path(&ctx, &p(&["user", "user-id"])).unwrap();
        assert_eq!(v.downcast_ref::<i64>(), Some(&7));
    }

    // read_ref_test.go (Go의 구조체 필드 단계는 맵으로 바꿨다)
    #[test]
    fn test_read_ref() {
        let ctx = MapContext::new();
        let mut profile = AnyMap::new();
        profile.insert("UserID".into(), s("u7"));
        let mut user = AnyMap::new();
        user.insert("profile".into(), Rc::new(profile));
        ctx.set("user", Rc::new(user));
        assert!(read_ref(&ctx, &[]).is_none());
        let v = read_ref(&ctx, &p(&["user", "profile", "UserID"])).unwrap();
        assert_eq!(v.downcast_ref::<String>().unwrap(), "u7");
        assert!(read_ref(&ctx, &p(&["none", "x"])).is_none());
        assert!(read_ref(&ctx, &p(&["user", "none", "x"])).is_none());
    }

    // step_into_test.go (맵 경우만; 구조체 경우는 Rust에 반영이 없어 옮기지 않았다)
    #[test]
    fn test_step_into() {
        let mut m = AnyMap::new();
        m.insert("a".into(), Rc::new(1i64));
        let mv: Rc<dyn Any> = Rc::new(m);
        assert_eq!(step_into(&mv, "a").unwrap().downcast_ref::<i64>(), Some(&1));
        let empty: Rc<dyn Any> = Rc::new(AnyMap::new());
        assert!(step_into(&empty, "a").is_none());
        let n: Rc<dyn Any> = Rc::new(42i64);
        assert!(step_into(&n, "x").is_none());
    }

    // write_path_test.go
    #[test]
    fn test_write_path() {
        let ctx = MapContext::new();
        write_path(&ctx, &p(&["a"]), Rc::new(1i64)).unwrap();
        write_path(&ctx, &p(&["user", "token"]), s("t")).unwrap();
        let old = ctx.get("user").unwrap();
        write_path(&ctx, &p(&["user", "id"]), Rc::new(1i64)).unwrap();
        let cur = ctx.get("user").unwrap();
        let m = cur.downcast_ref::<AnyMap>().unwrap();
        assert_eq!(m["token"].downcast_ref::<String>().unwrap(), "t");
        assert_eq!(m["id"].downcast_ref::<i64>(), Some(&1));
        assert_eq!(old.downcast_ref::<AnyMap>().unwrap().len(), 1);
        assert!(write_path(&ctx, &p(&["a", "b"]), Rc::new(2i64)).is_err());
    }

    // validate_path_test.go
    #[test]
    fn test_validate_path() {
        assert!(validate_path("in", "a", &p(&["x"])).is_ok());
        assert!(validate_path("in", "a", &p(&["x", "y"])).is_ok());
        assert!(validate_path("in", "a", &[]).is_err());
        assert!(validate_path("in", "a", &p(&["x", "y", "z"])).is_err());
        assert!(validate_path("in", "a", &p(&["x", ""])).is_err());
    }

    // resolve_map_test.go
    #[test]
    fn test_resolve_map() {
        let ctx = MapContext::new();
        let mut miss = Vec::new();
        ctx.set("a", s("A"));
        let mut plain = AnyMap::new();
        plain.insert("x".into(), Rc::new(1i64));
        let plain: Rc<dyn Any> = Rc::new(plain);
        let (v, changed) = resolve_refs(&ctx, &plain, &mut miss);
        assert!(
            !changed && Rc::ptr_eq(&v, &plain),
            "ref-free map must be returned unchanged"
        );
        let mut m = AnyMap::new();
        m.insert("x".into(), Rc::new(1i64));
        m.insert("r".into(), r(&["a"]));
        m.insert("y".into(), s("y"));
        let out = resolve_map(&ctx, &m, &mut miss).unwrap();
        assert_eq!(out["r"].downcast_ref::<String>().unwrap(), "A");
        assert_eq!(out["x"].downcast_ref::<i64>(), Some(&1));
        assert_eq!(out["y"].downcast_ref::<String>().unwrap(), "y");
    }

    // resolve_slice_test.go
    #[test]
    fn test_resolve_slice() {
        let ctx = MapContext::new();
        let mut miss = Vec::new();
        ctx.set("a", s("A"));
        let plain: Rc<dyn Any> = Rc::new(vec![Rc::new(1i64) as Rc<dyn Any>, Rc::new(2i64)]);
        let (v, changed) = resolve_refs(&ctx, &plain, &mut miss);
        assert!(
            !changed && Rc::ptr_eq(&v, &plain),
            "ref-free slice must be returned unchanged"
        );
        let input: AnyList = vec![Rc::new(1i64), r(&["a"]), Rc::new(3i64)];
        let out = resolve_slice(&ctx, &input, &mut miss).unwrap();
        assert_eq!(out[1].downcast_ref::<String>().unwrap(), "A");
        assert_eq!(out[2].downcast_ref::<i64>(), Some(&3));
        assert!(input[1].is::<CtxRef>(), "original slice modified");
    }

    // resolve_refs_test.go
    #[test]
    fn test_resolve_refs() {
        let ctx = MapContext::new();
        let mut user = AnyMap::new();
        user.insert("id".into(), Rc::new(7i64));
        ctx.set("user", Rc::new(user));
        let mut miss = Vec::new();
        let (v, changed) = resolve_refs(&ctx, &r(&["user", "id"]), &mut miss);
        assert!(changed && v.downcast_ref::<i64>() == Some(&7));
        let (v, changed) = resolve_refs(&ctx, &r(&["none"]), &mut miss);
        assert!(changed && is_nil(v.as_ref()) && miss == vec!["none".to_string()]);

        let mut opts = AnyMap::new();
        opts.insert("user-id".into(), r(&["user", "id"]));
        let mut input = AnyMap::new();
        input.insert("opts".into(), Rc::new(opts));
        input.insert(
            "list".into(),
            Rc::new(vec![Rc::new(1i64) as Rc<dyn Any>, r(&["user", "id"])]),
        );
        let input: Rc<dyn Any> = Rc::new(input);
        let (v, changed) = resolve_refs(&ctx, &input, &mut miss);
        assert!(changed && miss.len() == 1);
        let m = v.downcast_ref::<AnyMap>().unwrap();
        let o = m["opts"].downcast_ref::<AnyMap>().unwrap();
        assert_eq!(o["user-id"].downcast_ref::<i64>(), Some(&7));
        let l = m["list"].downcast_ref::<AnyList>().unwrap();
        assert_eq!(l[1].downcast_ref::<i64>(), Some(&7));
        let orig = input.downcast_ref::<AnyMap>().unwrap()["opts"]
            .downcast_ref::<AnyMap>()
            .unwrap()["user-id"]
            .clone();
        assert!(orig.is::<CtxRef>(), "original value modified");
        let money = s("money");
        let (v, changed) = resolve_refs(&ctx, &money, &mut miss);
        assert!(!changed && Rc::ptr_eq(&v, &money));
    }
}
