# Evaluation, round 3: weaker models

Same tasks and prompts as round 2 (T1, T2, T4), now with Sonnet 5.5 and Haiku 5.5, each with and
without gammaray-agent, plus an Opus 5.5 rerun of T4 after `bindings` learned the dependencies on
bindable properties. One run per cell, all 13 runs at the same time. Opus without gammaray-agent is
the baseline of round 1.

Cost is weighted per model like its price (uncached input 1, cache writes 1.25, cache reads 0.1,
output 5) and also given in dollars (Opus $4/$20, Sonnet $2/$10, Haiku $0.10/$0.50 per million
input/output tokens; cache reads $0.20, $0.10 and, assumed, $0.01). Turns are API calls.

## Results

| Task | Model | Without | With gammaray-agent |
|---|---|---:|---:|
| T1 QML layout | Opus | 87.6K, 7 turns, $0.31 | 90.9K, 8 turns, $0.31 (round 2) |
| | Sonnet | 102.5K, 10 turns, $0.17 | 84.4K, 6 turns, $0.15 |
| | Haiku | 251.3K, 19 turns, $0.025 | 239.9K, 17 turns, $0.024 |
| T2 model | Opus | 103.4K, 9 turns, $0.35 | 58.7K, 6 turns, $0.19 (round 2) |
| | Sonnet | 82.3K, 6 turns, $0.15 | 74.9K, 5 turns, $0.13 |
| | Haiku | 134.0K, 11 turns, $0.013 | 155.5K, 12 turns, $0.016 |
| T4 binding loop | Opus | 99.5K, 7 turns, $0.35 | 109.7K, 8 turns, $0.38 (round 2: 100.9K, 11 turns) |
| | Sonnet | 73.2K, 5 turns, $0.13 | not valid, see below |
| | Haiku | 189.7K, 14 turns, $0.019 | 223.4K, 21 turns, $0.022 |

All runs found the planted bug and fixed it as the answer key describes. In T4 the fixes of Haiku
make the cards a few pixels narrower than the looping build; both runs argue that the old width was
an artifact of the loop.

T4 Sonnet with gammaray-agent is not valid: the permission classifier of the harness blocked its
launch, it didn't retry and solved the task from the source, so it measures the baseline once more.
Haiku runs also had one or two commands blocked and re-issued (T2 and T4, both arms).

## What the numbers say

- T1: without gammaray-agent, the weaker models measure the layout by adding logging to the QML:
  Sonnet 8 builds and 6 runs, Haiku 11 builds and 13 runs. With item_tree, 2 and 3 builds; the
  first item_tree call showed the cause (min_w 731 against 560, OUTSIDE WINDOW). The token cost
  hides most of it, because build output is small.
- T2: the bug is visible in taskmodel.cpp, all models find it by reading. gammaray-agent saves
  Sonnet a little and costs Haiku a little; Haiku used it to show the phantom row before and after
  (dump_model of proxy and source side by side).
- T4: with the binding fix, Opus' bindings call showed the whole cycle with file:line and values
  (round 2 couldn't close the loop through `parent.width`); fewer turns, a bit more cost. Haiku took
  21 turns, most of them spent on finding the right object for bindings.
- Sonnet with gammaray-agent was the cheapest in every valid pair. Haiku costs about a tenth of
  Sonnet in dollars in both arms; gammaray-agent doesn't make it cheaper yet, it calls more tools
  and stumbles over the interface where the stronger models don't.

## What got in the way (generic, from the runs)

1. Unknown arguments are ignored silently: `find_objects` with `objectName` instead of `name`
   returned all 578 objects. Reject unknown arguments and name the right one.
2. item_tree on a Widgets app fails and stops the whole batch. Say that the app has no QtQuick
   items, as an answer, and let the batch go on.
3. A name or type that matches several objects is an error that lists ids (bindings, object_info:
   `content`, `SummaryCard`, an AmountBadge type with 10 matches). Cost 2 calls for Opus and more
   for Haiku. List the matches with paths and what tells them apart, or answer for the first and say
   how many more there are.
4. bindings marks "[part of a loop]" but doesn't print the cycle; Haiku had to infer the binding in
   SummaryCard.qml:14, and "6 dependencies not shown" hid the childrenRect edge. When a loop is
   found, print its bindings in order with file:line and never trim them away.
5. item_tree's legend says "fixed_w: without fill_w ... min_w doesn't apply"; Sonnet and Haiku both
   first lowered a minimum and saw no change. Say it at the item: "keeps preferred width, set
   Layout.fillWidth to let it shrink".
6. item_tree flags cards past the right edge of a 900 px window as OUTSIDE WINDOW in T4, noise for
   that task. Check whether they are really outside or inside a scrollable parent.

## Open

From this round:

1. Reject unknown arguments and name the right one (item 1 above).
2. item_tree on an app without QtQuick: an answer, not an error that stops the batch (item 2).
3. Ambiguous names: list the matches with paths, or answer for the first (item 3).
4. bindings: print the cycle of a loop in order with file:line, never trim it (item 4).
5. item_tree: say "keeps preferred width, set Layout.fillWidth to let it shrink" at the item
   (item 5).
6. item_tree: check the OUTSIDE WINDOW flags of the cards in T4 (item 6).
7. Rerun T4 Sonnet with gammaray-agent, the run of this round isn't valid.

Still open from round 2:

8. find_objects should hide Qt-internal items by default, like item_tree.
9. check_model after the fact can't see signals sent before; say so first when the target wasn't
   launched with check_models.
10. A run through real MCP, started by hand (nested `claude -p` is blocked inside a session), see
    build-claude/eval/mcp-gammaray.json and prompt-t1-mcp.txt.

Done since round 2: bindings finds what bindings read from bindable properties (`parent.width`),
and lists each dependency once.

## Material

Prompts: those of round 2 with the run directory, the session name and the model changed. The
weighted cost and turns of a run come from its transcript: `metrics.py <label>=<transcript.jsonl>`.
