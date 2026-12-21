use std::fmt;

/// 오류 종류. C 포트의 `tangine_status` 오류 코드와 대응한다
/// (`TANGINE_ERR_BUILDER`·`TANGINE_ERR_NOMEM`은 Rust에 해당 상황이 없어 뺐다).
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum ErrorKind {
    /// 범위 위반 인자(qualifier·force), 다른 그래프 규칙과의 간선, spec 검증 실패.
    InvalidArg,
    /// 중복 규칙 등록.
    Duplicate,
    /// defeats 그래프 순환 또는 supersede 간선 순환.
    Cycle,
    /// 규칙 함수가 실패했거나 verdict가 NaN·범위 밖.
    Rule,
    /// RunOn 핸들러 실패.
    Handler,
    /// 실행 합성 순환.
    RunCycle,
    /// 실행 깊이 초과.
    RunDepth,
}

/// tangine 오류. `Display`는 다른 포트와 같은 메시지, `source()`는 원인 사슬이다.
#[derive(Debug)]
pub struct Error {
    kind: ErrorKind,
    message: String,
    source: Option<Box<dyn std::error::Error + 'static>>,
}

impl Error {
    pub(crate) fn new(kind: ErrorKind, message: impl Into<String>) -> Self {
        Error {
            kind,
            message: message.into(),
            source: None,
        }
    }

    pub(crate) fn with_source(
        kind: ErrorKind,
        message: impl Into<String>,
        source: Box<dyn std::error::Error + 'static>,
    ) -> Self {
        Error {
            kind,
            message: message.into(),
            source: Some(source),
        }
    }

    /// 오류 종류.
    pub fn kind(&self) -> ErrorKind {
        self.kind
    }
}

impl fmt::Display for Error {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.write_str(&self.message)
    }
}

impl std::error::Error for Error {
    fn source(&self) -> Option<&(dyn std::error::Error + 'static)> {
        self.source.as_deref()
    }
}
