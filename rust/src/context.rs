use std::any::Any;
use std::cell::RefCell;
use std::collections::HashMap;
use std::rc::Rc;

use crate::{path::AnyMap, types::Context};

/// `HashMap` 기반 기본 `Context` 구현.
#[derive(Default)]
pub struct MapContext {
    data: RefCell<HashMap<String, Rc<dyn Any>>>,
    judgments: RefCell<Rc<AnyMap>>,
}

impl MapContext {
    pub(crate) fn store_judgment(&self, ctx: &dyn Context, name: &str, record: Rc<dyn Any>) {
        // On a child scope's first write inherit a snapshot, never the mutable parent.
        if self.judgments.borrow().is_empty() {
            if let Some(parent) = ctx
                .get("judgments")
                .and_then(|v| v.downcast::<AnyMap>().ok())
            {
                *self.judgments.borrow_mut() = parent;
            }
        }
        Rc::make_mut(&mut self.judgments.borrow_mut()).insert(name.into(), record);
    }

    /// 빈 컨텍스트를 만든다.
    pub fn new() -> Self {
        Self::default()
    }
}

impl Context for MapContext {
    fn get(&self, key: &str) -> Option<Rc<dyn Any>> {
        if key == "judgments" {
            let records = self.judgments.borrow();
            return (!records.is_empty()).then(|| records.clone() as Rc<dyn Any>);
        }
        self.data.borrow().get(key).cloned()
    }

    fn set(&self, key: &str, value: Rc<dyn Any>) {
        if key != "judgments" {
            self.data.borrow_mut().insert(key.to_string(), value);
        }
    }
    fn judgment_context(&self) -> Option<&MapContext> {
        Some(self)
    }
}
