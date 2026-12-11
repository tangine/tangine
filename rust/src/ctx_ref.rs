/// `InSpec` 리터럴 안(맨 위, 또는 `HashMap<String, Rc<dyn Any>>`·`Vec<Rc<dyn Any>>` 값의
/// 어느 깊이든)에 두는 ctx 참조(Go `CtxRef`). `specs_get`(과 `arg`, `opt_arg`)이 입력을 읽을 때
/// 각 `CtxRef`를 현재 ctx의 `path` 값으로 바꾼다. `InSpec`에 저장된 값은 바꾸지 않는다.
/// 첫 단계는 ctx 키, 이후 단계는 맵 키다.
///
/// 풀리지 않는 참조는 `arg`에서 오류이고, `specs_get`·`opt_arg`은 맨 위 참조를 없는 입력으로,
/// 안쪽 참조를 nil(`()`)로 다룬다.
#[derive(Debug, Clone, Default, PartialEq, Eq)]
pub struct CtxRef {
    pub path: Vec<String>,
}
