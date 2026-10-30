# Evaluation, round 2

Status of the work after the first evaluation (AGENT_INTERFACE_EVALUATION.md). Single runs with
gammaray-agent only; the baseline is the one of round 1. Cost is weighted like the price: uncached
input 1, cache writes 1.25, cache reads 0.1, output 5. Time isn't measured, the runs are too small.

## What changed since round 1

- The probe answers each tool in one round trip (AgentQuery) instead of the client polling
  RemoteModel; locators (ids, stable paths, unique names) work everywhere.
- New tools: item_tree, check_model (and launch's check_models), bindings, invoke_method,
  set_property, restart, batch; a guide for agents (MCP instructions, `gammaray-agent guide`).
- item_tree: layout children kept at their preferred size (fixed_w), what a row or column needs
  (children_min_w), Qt's own items hidden (internals=true shows them), depth counts the
  application's items, cut-offs are reported.
- Names matching an application object and a Qt-internal one resolve to the application's.
- GammaRay fixes, marked `Pick-to: master`, at the bottom of the branch; pick them in order:
  messages before the probe exists, binding loops found by Qt as problems, settled binding cycles,
  out-of-view check, main thread affinity, bindings of bindable properties.

## Results

| Task | Round 1 baseline | Round 1 GammaRay | Round 2 GammaRay |
|---|---:|---:|---:|
| T1 QML layout | 87.6K, 7 turns | 138.9K, 13 turns | 90.9K, 8 turns |
| T2 model | 103.4K, 9 turns | 92.2K, 7 turns | 58.7K, 6 turns |
| T4 binding loop | 99.5K, 7 turns | 94.7K, 7 turns | 100.9K, 11 turns |

T1 went through three more iterations (90.6K, 111.0K, 90.9K); each fixed what the previous run
stumbled over. All runs found the planted bug and fixed it correctly.

## Prompt of the GammaRay runs

The common part of PROMPTS.md, then: "In addition you have gammaray-agent, a command line for
GammaRay..." with the launch/call examples, `Always pass --session <task>`, the output of
`gammaray-agent guide`, and the one-line tool list. No "detach at the end": the guide says when.

## Open

1. bindings misses reads of bindable properties (`parent.width`), so the loop of T4 isn't closed in
   the binding tree and the loop scan can't find it. Find the dependencies through the observers a
   QQmlPropertyBinding installs on the bindable properties of the objects it reaches.
2. Duplicate dependencies in the binding tree (`parent` twice).
3. find_objects should hide Qt-internal items by default, like item_tree.
4. check_model after the fact can't see signals sent before; say so first when the target wasn't
   launched with check_models.
5. A run through real MCP: blocked from inside a session (nested `claude -p`), to be started by
   hand, see eval/mcp-gammaray.json and eval/prompt-t1-mcp.txt in build-claude/.
