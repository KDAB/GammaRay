# gammaray-agent: where things stand

Read this first when picking the work up again. State of 2026-11-12.

## Branches

- `work/binding-fixes`: master plus the GammaRay fixes found while building the agent, meant to go
  to master on their own (oldest first):
  1. Record the messages logged before the probe exists
  2. Report the binding loops Qt finds as problems
  3. Don't report settled binding cycles as binding loops
  4. Report fewer QtQuick items as out of view
  5. Don't report the main thread for living in itself
  6. Find the QML bindings of bindable properties
  7. Find what bindings read from bindable properties
- `work/agent-interface-spike`: `work/binding-fixes` plus the agent commits (gammaray-agent, the
  AgentQuery tool in the probe, item_tree/check_model, batch, the evaluation material).

A new GammaRay fix goes onto `work/binding-fixes` first; then move the agent commits onto it:
`git rebase --onto work/binding-fixes <previous tip of work/binding-fixes> work/agent-interface-spike`.

## Builds and scratch

- `build-agent/`: Debug build of the agent branch (Qt 6.8.4 from ~/kdab/6.8.4/gcc_64, tests on, no
  KDSME); `build-agent/bin/gammaray-agent`. Rebuild it after switching branches.
- `build-claude/`: scratch. `eval/` has the evaluation runs (runs/, runs2/, runs3/), the prompts
  of round 3 (prompts3/) and the MCP config for a hand-started run. `wt-binding/` is a worktree with
  its own build (`build/`) used for the binding fix, its HEAD is detached.
- A fresh build dir needs the Qt paths of build-agent's CMakeCache (Qt6*_DIR) and
  `-DCMAKE_DISABLE_FIND_PACKAGE_KF6CoreAddons=ON -DCMAKE_DISABLE_FIND_PACKAGE_KF6SyntaxHighlighting=ON`,
  otherwise the system Qt gets mixed in.

## Evaluation

- Rounds: AGENT_INTERFACE_EVALUATION.md (round 1, untracked at the repo root), ROUND2.md, ROUND3.md
  (Sonnet and Haiku with and without gammaray-agent).
- Tasks and apps: README.md, PROMPTS.md, ANSWERS.md (keep it away from the agents), setup.sh.
- Runs are subagents with the exact prompt of the round; `metrics.py` computes weighted cost and
  turns from a run's transcript. Measure cost and turns, not time; one run per cell; improvements
  must be generic, not tuned to one task.

## Where we are

- With gammaray-agent, Opus and Sonnet get cheaper on the tasks where the running app shows what
  the source doesn't (T1 layout: one item_tree call instead of logging and 8 rebuilds; T2 model).
- Haiku costs a tenth of Sonnet but isn't cheaper with gammaray-agent yet: it trips over the
  interface (unknown arguments, ambiguous names, batch stopping on an error).
- T4: since the last fix, bindings shows the whole binding loop through `parent.width`.

## Next

The open list in ROUND3.md, items 1 to 10. The interface items (1 to 4) are what Haiku stumbled
over; after them, rerun the Haiku tasks and T4 Sonnet.
