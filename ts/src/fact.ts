/**
 * Fact is an optional convention type for the evidence a rule function
 * returns. The engine does not require or interpret it — downstream consumers
 * check the evidence themselves.
 */
export interface Fact {
  where: unknown;
  expected: unknown;
  actual: unknown;
}
