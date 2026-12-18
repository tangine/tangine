#include "test.h"

#include <stdio.h>

int toulmin_test_checks = 0;
int toulmin_test_failures = 0;

/* 각 테스트 파일이 노출하는 진입점. Phase가 늘면 여기에 등록한다. */
void test_map_context(void);
void test_graph(void);
void test_evaluate(void);
void test_trace(void);
void test_expect_and_cases(void);
void test_run(void);
void test_run_compose(void);
void test_verdict(void);
void test_supersedes(void);
void test_judgments(void);
void test_tick(void);
void test_tick_exception(void);
void test_quantify(void);
void test_contract(void);

int main(void) {
    test_map_context();
    test_graph();
    test_evaluate();
    test_trace();
    test_expect_and_cases();
    test_run();
    test_run_compose();
    test_verdict();
    test_supersedes();
    test_judgments();
    test_tick();
    test_tick_exception();
    test_quantify();
    test_contract();

    printf("%d checks, %d failures\n", toulmin_test_checks, toulmin_test_failures);
    return toulmin_test_failures == 0 ? 0 : 1;
}
