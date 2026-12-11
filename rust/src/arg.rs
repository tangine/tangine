use std::any::Any;
use std::error::Error;
use std::rc::Rc;

use crate::in_spec::InSpec;
use crate::out_spec::OutSpec;
use crate::path::{is_nil, write_path};
use crate::types::{Context, Spec};
use crate::value_fmt::type_name_of;

/// 이름이 `name`인 `InSpec`(Go `Specs.input`). 같은 이름의 `OutSpec`은 세지 않는다.
fn input<'a>(specs: &'a [Rc<dyn Spec>], name: &str) -> Option<&'a InSpec> {
    specs.iter().find_map(|sp| {
        (sp.as_ref() as &dyn Any)
            .downcast_ref::<InSpec>()
            .filter(|i| i.name == name)
    })
}

/// 이름이 `name`인 입력을 읽는다(Go `Specs.Get`). `InSpec`에 `path`가 있으면 ctx에서(1–2단계),
/// 없으면 리터럴 `value`를 그 안의 `CtxRef`를 지금 ctx로 풀어 돌려준다(저장된 값은 그대로).
/// 그 이름의 `InSpec`이 없거나, ctx 경로가 없거나, `value`가 풀리지 않는 `CtxRef`면 `None`.
/// 안쪽의 풀리지 않는 `CtxRef`는 결과에서 nil(`()`)이고 `Some`이다. nil 값도 `Some(())`로
/// 돌려준다(`arg`은 둘 다 거부하고 `opt_arg`은 nil을 영값으로 읽는다).
pub fn specs_get(ctx: &dyn Context, specs: &[Rc<dyn Spec>], name: &str) -> Option<Rc<dyn Any>> {
    let i = input(specs, name)?;
    let (v, ok, _) = i.resolve(ctx);
    ok.then_some(v)
}

/// 이름이 `name`인 `OutSpec`의 ctx 경로에 `v`를 쓴다(Go `Specs.Set`). 호출 측이 그 출력을
/// 선언하지 않았으면 아무것도 하지 않고 `Ok`다. 무엇을 쓸지는 함수가 아니라 호출 측이 정한다.
pub fn specs_set(
    ctx: &dyn Context,
    specs: &[Rc<dyn Spec>],
    name: &str,
    v: Rc<dyn Any>,
) -> Result<(), Box<dyn Error>> {
    for sp in specs {
        let Some(out) = (sp.as_ref() as &dyn Any).downcast_ref::<OutSpec>() else {
            continue;
        };
        if out.name != name {
            continue;
        }
        out.validate()?;
        return write_path(ctx, &out.path, v);
    }
    Ok(())
}

/// `v`를 `T`로 바꾼다(Go `castArg`). `T`가 `Rc<dyn Any>`면 `v` 그대로다(Go `Arg[any]`).
fn cast<T: Clone + 'static>(name: &str, v: &Rc<dyn Any>) -> Result<T, Box<dyn Error>> {
    if let Some(t) = (v as &dyn Any).downcast_ref::<T>() {
        return Ok(t.clone());
    }
    if let Some(t) = v.downcast_ref::<T>() {
        return Ok(t.clone());
    }
    Err(format!(
        "toulmin: input {name:?}: want {}, got {}",
        want_name::<T>(),
        type_name_of(v.as_ref())
    )
    .into())
}

/// 오류 메시지의 기대 형 이름. 아는 형은 Go 이름으로 쓴다.
fn want_name<T: 'static>() -> String {
    let full = std::any::type_name::<T>();
    match full {
        "alloc::string::String" => "string".into(),
        "i64" => "int64".into(),
        "f64" => "float64".into(),
        "bool" => "bool".into(),
        _ => full.into(),
    }
}

/// 필수 입력 `name`을 `T`로 읽는다(Go `Arg[T]`; 읽는 법은 `specs_get`). 그 이름의 `InSpec`이
/// 없거나 ctx 경로가 없으면("missing"), 값 안의 `CtxRef`가 어느 깊이에서든 풀리지 않으면
/// ("unresolved ref <path>"), 값이 nil이면("nil value"), `T`가 아니면 오류다. 수 리터럴은
/// `i64`로 온다. nil이 뜻 있는 입력인 함수는 `specs_get`으로 읽는다.
/// `T = Rc<dyn Any>`는 Go `Arg[any]`다.
pub fn arg<T: Clone + 'static>(
    ctx: &dyn Context,
    specs: &[Rc<dyn Spec>],
    name: &str,
) -> Result<T, Box<dyn Error>> {
    let Some(i) = input(specs, name) else {
        return Err(format!("toulmin: missing input {name:?}").into());
    };
    let (v, ok, mut missing) = i.resolve(ctx);
    if !missing.is_empty() {
        missing.sort();
        return Err(format!(
            "toulmin: input {name:?}: unresolved ref {}",
            missing.join(", ")
        )
        .into());
    }
    if !ok {
        return Err(format!(
            "toulmin: missing input {name:?}: path {} absent",
            i.path.join(".")
        )
        .into());
    }
    if is_nil(v.as_ref()) {
        return Err(format!("toulmin: input {name:?}: nil value").into());
    }
    cast::<T>(name, &v)
}

/// 선택 입력용 `arg`(Go `OptArg[T]`): 입력이 없거나, ctx 경로(또는 맨 위 `CtxRef`)가 없거나,
/// 값이 nil이면 `T::default()`이고 오류가 아니다. 값 안쪽의 풀리지 않는 `CtxRef`는 nil이다
/// (`specs_get` 참고). 다른 형의 값은 여전히 오류다.
pub fn opt_arg<T: Clone + Default + 'static>(
    ctx: &dyn Context,
    specs: &[Rc<dyn Spec>],
    name: &str,
) -> Result<T, Box<dyn Error>> {
    match specs_get(ctx, specs, name) {
        None => Ok(T::default()),
        Some(v) if is_nil(v.as_ref()) => Ok(T::default()),
        Some(v) => cast::<T>(name, &v),
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    // cast_arg_test.go
    #[test]
    fn test_cast_arg() {
        let x: Rc<dyn Any> = Rc::new("x".to_string());
        assert_eq!(cast::<String>("a", &x).unwrap(), "x");
        let one: Rc<dyn Any> = Rc::new(1i64);
        assert!(cast::<String>("a", &one).is_err());
        let any: Rc<dyn Any> = cast::<Rc<dyn Any>>("a", &one).unwrap();
        assert!(Rc::ptr_eq(&any, &one));
    }

    // specs_input_test.go
    #[test]
    fn test_specs_input() {
        let specs: Vec<Rc<dyn Spec>> = vec![
            Rc::new(OutSpec {
                name: "a".into(),
                path: vec![],
            }),
            Rc::new(InSpec {
                name: "b".into(),
                ..Default::default()
            }),
            Rc::new(InSpec {
                name: "a".into(),
                value: Rc::new(1i64),
                ..Default::default()
            }),
        ];
        let found = input(&specs, "a").expect("found");
        assert_eq!(found.value.downcast_ref::<i64>(), Some(&1));
        assert!(input(&specs, "none").is_none());
    }
}
