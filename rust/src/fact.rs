use std::any::Any;
use std::fmt;
use std::rc::Rc;

use crate::value_fmt::fmt_value;

/// 규칙 함수의 증거(evidence) 값에 쓰는 선택 관례 형(where/expected/actual)(Go `Fact`).
/// 엔진은 요구하지도 해석하지도 않는다. 쓰는 쪽이 `downcast_ref::<Fact>()`로 꺼낸다.
/// `Default`의 각 칸은 nil(`()`)이다.
#[derive(Clone)]
pub struct Fact {
    pub r#where: Rc<dyn Any>,
    pub expected: Rc<dyn Any>,
    pub actual: Rc<dyn Any>,
}

impl Default for Fact {
    fn default() -> Self {
        Fact {
            r#where: Rc::new(()),
            expected: Rc::new(()),
            actual: Rc::new(()),
        }
    }
}

impl fmt::Debug for Fact {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.debug_struct("Fact")
            .field(
                "where",
                &format_args!("{}", fmt_value(self.r#where.as_ref())),
            )
            .field(
                "expected",
                &format_args!("{}", fmt_value(self.expected.as_ref())),
            )
            .field(
                "actual",
                &format_args!("{}", fmt_value(self.actual.as_ref())),
            )
            .finish()
    }
}
