use std::any::Any;
use std::collections::HashMap;
use std::rc::Rc;

use crate::ctx_ref::CtxRef;

/// 오류 메시지용 형 이름(Go `%T` 대응). 아는 형만 Go 이름으로 쓰고, 나머지는 `"unknown"`.
pub(crate) fn type_name_of(v: &dyn Any) -> &'static str {
    macro_rules! names {
        ($($t:ty => $n:expr),* $(,)?) => {
            $(if v.is::<$t>() { return $n; })*
        };
    }
    names! {
        () => "<nil>",
        String => "string",
        &'static str => "string",
        i64 => "int64",
        i32 => "int32",
        i8 => "int8",
        i16 => "int16",
        u8 => "uint8",
        u16 => "uint16",
        u32 => "uint32",
        u64 => "uint64",
        usize => "uint",
        isize => "int",
        f64 => "float64",
        f32 => "float32",
        bool => "bool",
        HashMap<String, Rc<dyn Any>> => "map[string]any",
        Vec<Rc<dyn Any>> => "[]any",
        Vec<String> => "[]string",
        Vec<i64> => "[]int64",
        Vec<u8> => "[]byte",
        CtxRef => "toulmin.CtxRef",
    }
    "unknown"
}

/// 값을 사람이 읽는 꼴로 쓴다(규칙 ID와 `Debug`용). 모르는 형은 `<형>`으로 쓴다.
pub(crate) fn fmt_value(v: &dyn Any) -> String {
    if v.is::<()>() {
        return "nil".into();
    }
    if let Some(s) = v.downcast_ref::<String>() {
        return format!("{s:?}");
    }
    if let Some(s) = v.downcast_ref::<&'static str>() {
        return format!("{s:?}");
    }
    if let Some(x) = v.downcast_ref::<i64>() {
        return x.to_string();
    }
    if let Some(x) = v.downcast_ref::<f64>() {
        return x.to_string();
    }
    if let Some(x) = v.downcast_ref::<bool>() {
        return x.to_string();
    }
    if let Some(x) = v.downcast_ref::<Vec<String>>() {
        return format!("{x:?}");
    }
    if let Some(r) = v.downcast_ref::<CtxRef>() {
        return format!("CtxRef{:?}", r.path);
    }
    if let Some(l) = v.downcast_ref::<Vec<Rc<dyn Any>>>() {
        let parts: Vec<String> = l.iter().map(|e| fmt_value(e.as_ref())).collect();
        return format!("[{}]", parts.join(", "));
    }
    if let Some(m) = v.downcast_ref::<HashMap<String, Rc<dyn Any>>>() {
        let mut keys: Vec<&String> = m.keys().collect();
        keys.sort();
        let parts: Vec<String> = keys
            .into_iter()
            .map(|k| format!("{k:?}: {}", fmt_value(m[k].as_ref())))
            .collect();
        return format!("{{{}}}", parts.join(", "));
    }
    format!("<{}>", type_name_of(v))
}
