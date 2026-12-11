use std::error::Error;

use crate::types::Spec;

/// 문자열 목록을 비교 엔진에 내놓는다(Go `StringLister`).
pub trait StringLister {
    /// 목록 복사본.
    fn string_list(&self) -> Vec<String>;
}

/// 이름 붙은 바뀌지 않는 문자열 목록 판정 기준(Go `StringListSpec`).
#[derive(Debug, Clone, Default, PartialEq, Eq)]
pub struct StringListSpec {
    name: String,
    items: Vec<String>,
}

impl StringListSpec {
    /// 호출자의 목록을 복사해 목록 spec을 만든다(Go `NewStringListSpec`).
    pub fn new(name: &str, items: &[String]) -> Self {
        StringListSpec {
            name: name.to_string(),
            items: items.to_vec(),
        }
    }
}

impl StringLister for StringListSpec {
    /// 복사본을 돌려줘 호출자가 기준을 바꾸지 못하게 한다.
    fn string_list(&self) -> Vec<String> {
        self.items.clone()
    }
}

impl Spec for StringListSpec {
    fn spec_name(&self) -> &str {
        &self.name
    }

    /// 이름이 비면 거부한다.
    fn validate(&self) -> Result<(), Box<dyn Error>> {
        if self.name.is_empty() {
            return Err("string list Spec name is empty".into());
        }
        Ok(())
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    // string_list_spec_spec_name_test.go
    #[test]
    fn test_string_list_spec_spec_name() {
        assert_eq!(
            StringListSpec::new("roles", &["admin".to_string()]).spec_name(),
            "roles"
        );
        assert_eq!(StringListSpec::default().spec_name(), "");
    }

    // string_list_spec_test.go
    #[test]
    fn test_string_list_spec_copies_items() {
        let mut input = vec!["a".to_string()];
        let s = StringListSpec::new("list", &input);
        input[0] = "changed".into();
        let mut out = s.string_list();
        out[0] = "also changed".into();
        assert!(s.string_list()[0] == "a" && s.spec_name() == "list" && s.validate().is_ok());
    }

    // string_list_spec_validate_test.go
    #[test]
    fn test_string_list_spec_validate() {
        assert!(StringListSpec::new("list", &["a".to_string()])
            .validate()
            .is_ok());
        let err = StringListSpec::new("", &[]).validate().unwrap_err();
        assert!(err.to_string().contains("name is empty"));
    }
}
