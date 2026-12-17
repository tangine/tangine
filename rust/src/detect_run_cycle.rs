use std::collections::HashMap;
use std::rc::Rc;

use crate::{graph::Graph, Error, ErrorKind};

/// 실행 간선(`Rule::run`)으로 이은 그래프들에서 순환을 3색 DFS로 찾는다.
/// 그래프 정체성(포인터)으로 키잉하므로 다이아몬드 DAG는 허용한다.
pub(crate) fn detect_run_cycle(
    root: &Graph,
    validate: &impl Fn(&Graph) -> Result<(), Error>,
) -> Result<(), Error> {
    const GRAY: u8 = 1;
    const BLACK: u8 = 2;
    let mut color: HashMap<*const (), u8> = HashMap::new();

    fn key(g: &Graph) -> *const () {
        Rc::as_ptr(&g.inner) as *const ()
    }

    fn dfs(
        g: &Graph,
        color: &mut HashMap<*const (), u8>,
        validate: &impl Fn(&Graph) -> Result<(), Error>,
    ) -> Result<(), Error> {
        color.insert(key(g), GRAY);
        let subs: Vec<Graph> = g
            .inner
            .borrow()
            .rules
            .iter()
            .filter_map(|r| r.run_graph.clone())
            .collect();
        for sub in subs {
            match color.get(&key(&sub)) {
                Some(&GRAY) => {
                    let name = sub.inner.borrow().name.clone();
                    return Err(Error::new(
                        ErrorKind::RunCycle,
                        format!("toulmin: run cycle detected at graph \"{name}\""),
                    ));
                }
                None => {
                    dfs(&sub, color, validate)?;
                }
                _ => {}
            }
        }
        color.insert(key(g), BLACK);
        validate(g)
    }

    dfs(root, &mut color, validate)
}
