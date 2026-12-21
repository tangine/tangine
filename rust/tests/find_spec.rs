//! Port of py/tests/test_find_spec.py.

use std::any::Any;
use std::rc::Rc;

use tangine::{find_spec, Spec};

#[derive(Debug)]
struct TestSpec {
    value: String,
}

impl Spec for TestSpec {
    fn spec_name(&self) -> &str {
        "TestSpec"
    }
    fn validate(&self) -> Result<(), Box<dyn std::error::Error>> {
        Ok(())
    }
}

// test_find_spec.py::test_find_by_name
#[test]
fn test_find_by_name() {
    let specs: Vec<Rc<dyn Spec>> = vec![Rc::new(TestSpec {
        value: "a".to_string(),
    })];
    let found = find_spec(&specs, "TestSpec").expect("spec should be found");
    let ts = (found.as_ref() as &dyn Any)
        .downcast_ref::<TestSpec>()
        .expect("downcast to TestSpec");
    assert_eq!(ts.value, "a");
}

// test_find_spec.py::test_not_found
#[test]
fn test_not_found() {
    assert!(find_spec(&[], "nope").is_none());
}
