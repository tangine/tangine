//! Go arg_test.go, opt_arg_test.go, specs_get_test.go, specs_set_test.go,
//! in_spec_*_test.go, out_spec_*_test.go 이식.

use std::any::Any;
use std::collections::HashMap;
use std::rc::Rc;

use toulmin::{
    arg, opt_arg, specs_get, specs_set, Context, CtxRef, InSpec, MapContext, OutSpec, Spec,
};

type Map = HashMap<String, Rc<dyn Any>>;
type List = Vec<Rc<dyn Any>>;

fn p(parts: &[&str]) -> Vec<String> {
    parts.iter().map(|x| x.to_string()).collect()
}
fn r(parts: &[&str]) -> Rc<dyn Any> {
    Rc::new(CtxRef { path: p(parts) })
}
fn lit(name: &str, v: Rc<dyn Any>) -> Rc<dyn Spec> {
    Rc::new(InSpec {
        name: name.into(),
        value: v,
        ..Default::default()
    })
}
fn at(name: &str, path: &[&str]) -> Rc<dyn Spec> {
    Rc::new(InSpec {
        name: name.into(),
        path: p(path),
        ..Default::default()
    })
}
fn map(items: Vec<(&str, Rc<dyn Any>)>) -> Rc<dyn Any> {
    Rc::new(
        items
            .into_iter()
            .map(|(k, v)| (k.to_string(), v))
            .collect::<Map>(),
    )
}
fn nil() -> Rc<dyn Any> {
    Rc::new(())
}

fn user_ctx() -> MapContext {
    let ctx = MapContext::new();
    ctx.set("user", map(vec![("id", Rc::new(7i64)), ("nick", nil())]));
    ctx
}

#[test]
fn test_arg() {
    let ctx = user_ctx();
    ctx.set("null", nil());
    let specs: Vec<Rc<dyn Spec>> = vec![
        lit("code", Rc::new(403i64)),
        at("id", &["user", "id"]),
        at("gone", &["user", "none"]),
        at("null-path", &["null"]),
        at("null-field", &["user", "nick"]),
        lit("null-lit", nil()),
        lit("top-ref", r(&["none"])),
        lit("top-ref-nil", r(&["user", "nick"])),
        lit(
            "map-ref",
            map(vec![("a", r(&["user", "id"])), ("b", r(&["x", "y"]))]),
        ),
        lit(
            "slice-ref",
            Rc::new(vec![r(&["user", "id"]), map(vec![("c", r(&["z"]))])] as List),
        ),
        lit(
            "ok-ref",
            map(vec![("a", r(&["user", "id"])), ("n", r(&["user", "nick"]))]),
        ),
    ];
    assert_eq!(arg::<i64>(&ctx, &specs, "code").unwrap(), 403);
    assert_eq!(arg::<i64>(&ctx, &specs, "id").unwrap(), 7);
    let v = arg::<Map>(&ctx, &specs, "ok-ref").unwrap();
    assert_eq!(v["a"].downcast_ref::<i64>(), Some(&7));
    assert!(v["n"].is::<()>());
    for (name, want) in [
        ("none", r#"missing input "none""#),
        ("gone", r#"missing input "gone": path user.none absent"#),
        ("null-path", r#"input "null-path": nil value"#),
        ("null-field", r#"input "null-field": nil value"#),
        ("null-lit", r#"input "null-lit": nil value"#),
        ("top-ref", r#"input "top-ref": unresolved ref none"#),
        ("top-ref-nil", r#"input "top-ref-nil": nil value"#),
        ("map-ref", r#"input "map-ref": unresolved ref x.y"#),
        ("slice-ref", r#"input "slice-ref": unresolved ref z"#),
        ("code", r#"input "code": want string, got int64"#),
    ] {
        let err = arg::<String>(&ctx, &specs, name).unwrap_err().to_string();
        assert!(err.contains(want), "{name}: got {err}, want {want}");
    }
    let multi = vec![lit("m", map(vec![("b", r(&["q"])), ("a", r(&["p"]))]))];
    let err = arg::<Rc<dyn Any>>(&ctx, &multi, "m")
        .unwrap_err()
        .to_string();
    assert!(err.contains("unresolved ref p, q"), "{err}");
}

#[test]
fn test_opt_arg() {
    let ctx = user_ctx();
    let specs: Vec<Rc<dyn Spec>> = vec![
        lit("ttl", Rc::new(60i64)),
        at("gone", &["user", "none"]),
        at("null-field", &["user", "nick"]),
        lit("null-lit", nil()),
        lit("top-ref", r(&["none"])),
        lit(
            "map-ref",
            map(vec![("a", r(&["user", "id"])), ("b", r(&["x"]))]),
        ),
        lit(
            "slice-ref",
            Rc::new(vec![r(&["user", "id"]), r(&["x"])] as List),
        ),
    ];
    assert_eq!(opt_arg::<i64>(&ctx, &specs, "ttl").unwrap(), 60);
    for name in ["none", "gone", "null-field", "null-lit", "top-ref"] {
        assert_eq!(opt_arg::<i64>(&ctx, &specs, name).unwrap(), 0, "{name}");
    }
    let m = opt_arg::<Map>(&ctx, &specs, "map-ref").unwrap();
    assert!(m["a"].downcast_ref::<i64>() == Some(&7) && m["b"].is::<()>());
    let l = opt_arg::<List>(&ctx, &specs, "slice-ref").unwrap();
    assert!(l[0].downcast_ref::<i64>() == Some(&7) && l[1].is::<()>());
    assert!(opt_arg::<String>(&ctx, &specs, "ttl").is_err());
}

#[test]
fn test_specs_get() {
    let ctx = MapContext::new();
    ctx.set("exam-list", Rc::new(vec![1i64]));
    let specs: Vec<Rc<dyn Spec>> = vec![
        Rc::new(OutSpec {
            name: "list".into(),
            path: p(&["x"]),
        }),
        lit("key", Rc::new("money".to_string())),
        at("list", &["exam-list"]),
    ];
    let v = specs_get(&ctx, &specs, "key").unwrap();
    assert_eq!(v.downcast_ref::<String>().unwrap(), "money");
    let v = specs_get(&ctx, &specs, "list").unwrap();
    assert_eq!(v.downcast_ref::<Vec<i64>>().unwrap().len(), 1);
    let nested = vec![lit(
        "opts",
        map(vec![("ids", Rc::new(vec![r(&["exam-list"])] as List))]),
    )];
    let v = specs_get(&ctx, &nested, "opts").unwrap();
    let ids = v.downcast_ref::<Map>().unwrap()["ids"].clone();
    assert_eq!(
        ids.downcast_ref::<List>().unwrap()[0]
            .downcast_ref::<Vec<i64>>()
            .unwrap()
            .len(),
        1
    );
    assert!(specs_get(&ctx, &[lit("r", r(&["none"]))], "r").is_none());
    let v = specs_get(&ctx, &[lit("r", Rc::new(vec![r(&["none"])] as List))], "r").unwrap();
    assert!(v.downcast_ref::<List>().unwrap()[0].is::<()>());
    assert!(specs_get(&ctx, &specs, "none").is_none());
}

#[test]
fn test_specs_set() {
    let ctx = MapContext::new();
    let specs: Vec<Rc<dyn Spec>> = vec![
        at("total", &["in"]),
        Rc::new(OutSpec {
            name: "total".into(),
            path: p(&["sum"]),
        }),
        Rc::new(OutSpec {
            name: "bad".into(),
            path: vec![],
        }),
    ];
    specs_set(&ctx, &specs, "total", Rc::new(3i64)).unwrap();
    assert_eq!(ctx.get("sum").unwrap().downcast_ref::<i64>(), Some(&3));
    assert!(ctx.get("in").is_none(), "wrote to in path");
    specs_set(&ctx, &specs, "none", Rc::new(1i64)).expect("undeclared output must be a no-op");
    assert!(specs_set(&ctx, &specs, "bad", Rc::new(1i64)).is_err());
}

#[test]
fn test_in_spec_resolve_via_get() {
    // in_spec_resolve_test.go (resolve는 내부라 specs_get·arg로 본다)
    let ctx = MapContext::new();
    ctx.set("k", Rc::new("v".to_string()));
    let v = specs_get(&ctx, &[at("a", &["k"])], "a").unwrap();
    assert_eq!(v.downcast_ref::<String>().unwrap(), "v");
    assert!(specs_get(&ctx, &[at("a", &["none"])], "a").is_none());
    let v = specs_get(&ctx, &[lit("a", Rc::new(vec![r(&["k"])] as List))], "a").unwrap();
    assert_eq!(
        v.downcast_ref::<List>().unwrap()[0]
            .downcast_ref::<String>()
            .unwrap(),
        "v"
    );
    assert!(specs_get(&ctx, &[lit("a", r(&["none", "x"]))], "a").is_none());
    let err = arg::<Rc<dyn Any>>(&ctx, &[lit("a", r(&["none", "x"]))], "a").unwrap_err();
    assert!(err.to_string().contains("unresolved ref none.x"));
}

#[test]
fn test_in_out_spec_name_and_validate() {
    let i = InSpec {
        name: "a".into(),
        ..Default::default()
    };
    let o = OutSpec {
        name: "a".into(),
        path: vec![],
    };
    assert_eq!(i.spec_name(), "in:a");
    assert_ne!(i.spec_name(), o.spec_name());
    assert_eq!(
        OutSpec {
            name: "total".into(),
            path: vec![]
        }
        .spec_name(),
        "out:total"
    );
    for s in [
        InSpec {
            name: "a".into(),
            value: Rc::new("x".to_string()),
            ..Default::default()
        },
        InSpec {
            name: "a".into(),
            path: p(&["k"]),
            ..Default::default()
        },
        InSpec {
            name: "a".into(),
            path: p(&["k", "j"]),
            ..Default::default()
        },
    ] {
        assert!(s.validate().is_ok(), "{s:?}");
    }
    for s in [
        InSpec::default(),
        InSpec {
            name: "a".into(),
            path: p(&["a", "b", "c"]),
            ..Default::default()
        },
        InSpec {
            name: "a".into(),
            path: p(&[""]),
            ..Default::default()
        },
    ] {
        assert!(s.validate().is_err(), "{s:?}");
    }
    assert!(OutSpec {
        name: "a".into(),
        path: p(&["a", "b"])
    }
    .validate()
    .is_ok());
    assert!(OutSpec {
        name: String::new(),
        path: p(&["a"])
    }
    .validate()
    .is_err());
    assert!(OutSpec {
        name: "a".into(),
        path: vec![]
    }
    .validate()
    .is_err());
}

#[test]
fn test_in_spec_as_graph_spec() {
    // InSpec은 Spec이라 규칙에 붙일 수 있고, 규칙 함수가 specs_get으로 읽는다.
    let g = toulmin::Graph::new("t");
    type Verdict = Result<(f64, Option<Rc<dyn Any>>), Box<dyn std::error::Error>>;
    let f = |ctx: &dyn Context, specs: &[Rc<dyn Spec>]| -> Verdict {
        let v: i64 = arg(ctx, specs, "n")?;
        Ok((if v > 0 { 1.0 } else { -1.0 }, None))
    };
    g.rule(f)
        .unwrap()
        .with_spec(InSpec {
            name: "n".into(),
            value: Rc::new(1i64),
            ..Default::default()
        })
        .unwrap();
    let ctx: Rc<dyn Context> = Rc::new(MapContext::new());
    let res = g.evaluate(&ctx, None).unwrap();
    assert_eq!(res[0].verdict, 1.0);
}
