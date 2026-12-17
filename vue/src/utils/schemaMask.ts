/**
 * Module schema mask comparison.
 *
 * The web build declares its enabled modules in `MODULES` (generated
 * protocol.ts), the device reports the same list in `default.json`. When the
 * two differ, frames may not decode: the web bundle was built for another
 * firmware configuration. The check stays passive — it only reports.
 */
export interface ISchemaMaskCheck {
  expected: string[];
  actual: string[];
  missing: string[];
  extra: string[];
}

const unique = (values: readonly string[]): string[] => [...new Set(values)];

/**
 * Compares two module masks by set, ignoring order and duplicates.
 * `missing` — modules the web build expects but the device does not report;
 * `extra` — modules the device reports but the web build was not built for.
 */
export const compareSchemaMask = (expected: readonly string[], actual: readonly string[]): ISchemaMaskCheck => {
  const expectedList = unique(expected);
  const actualList = unique(actual);
  const expectedSet = new Set(expectedList);
  const actualSet = new Set(actualList);

  return {
    expected: expectedList,
    actual: actualList,
    missing: expectedList.filter((id) => !actualSet.has(id)),
    extra: actualList.filter((id) => !expectedSet.has(id)),
  };
};
