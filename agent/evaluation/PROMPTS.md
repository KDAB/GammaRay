# Prompts of the evaluation runs

Every run got its own copy of the app, built by `setup.sh`, and one of the two templates below. The
`<...>` parts are filled in per task. Both arms of a task ran at the same time.

## Common part

> You are debugging a Qt 6 application. Work like you normally would: read the source, build, run
> the app, write tests, use gdb if useful.
>
> Source: `<run dir>/<app>` (a QML app with a C++ model | a Qt Widgets app). It's already built in
> its `build/` directory (CMake + Ninja, Qt 6.8.4); rebuild with `cmake --build <dir>/build`. There's
> no display you can see: run the app headless with `QT_QPA_PLATFORM=offscreen
> QT_QUICK_BACKEND=software`, and stop it again (e.g. with `timeout`). Only work inside that
> directory, don't look at other directories next to it.
>
> `<bug report>`
>
> Task: `<task>`
>
> Final report (under 250 words): ROOT CAUSE (file:line and why), FIX (the diff), VERIFIED (how).
> Then METRICS: number of builds, number of times you ran the app, and which command outputs were
> the largest.

## Added for the GammaRay arm

> In addition you have GammaRay's agent interface. It starts the app headless with GammaRay's probe
> injected and answers questions about the running app: QObjects and QML items, their properties,
> item models, warnings and GammaRay's problem checks. [T3, T5: It is read-only: it can't click or
> type.] It's a command line, one call per tool, and every call prints one JSON object:
>
>     G=<build>/bin/gammaray-agent
>     $G call --session T1 launch '{"program": "<absolute path to the app>", "args": [...]}'
>     $G call --session T1 <tool> '<json arguments>'
>     $G call --session T1 detach      # ends the app and the session; launch again after rebuilding
>
> Always pass `--session T1`. Tools (arguments in parentheses, optional unless marked *):
> - find_objects(type, name, text_contains, limit): search QObjects and QML items by class or QML
>   type and by objectName or QML id; returns ids and paths.
> - object_tree(root, depth, limit): the QObject parent/child tree.
> - object_info(id*, properties, filter, types, limit): property values and where the object was
>   created/declared.
> - problems(check, contains, include_qt, scan, limit): GammaRay's checks, e.g. binding loops,
>   items visible but out of view, connection issues.
> - dump_model(model, parent, first_row, rows, columns, roles): lists the item models (without
>   arguments) or shows the content of one.
> - messages(min_type, contains, limit): log messages seen by the probe.
> - output(lines): the app's stdout and stderr.
> - status
>
> `$G tools` prints the full schemas. Use these where they help, together with everything else.
> Detach at the end.

The METRICS paragraph of this arm also asks for the number of gammaray-agent calls and which tools,
and what about gammaray-agent helped, got in the way, or was missing.

## Tasks

| # | App | Bug report | Task |
|---|---|---|---|
| T1 | budget | At 560 px wide (`--width 560`) the Export button in the toolbar can't be seen; at 900 px it's fine. | Fix it so all toolbar controls stay usable at 560 px. |
| T2 | tasks | With `--import sample-tasks.csv --hide-completed` the list shows an empty row at the bottom and the status bar says "4 open, 5 shown". | Fix it. |
| T3 | budget | Delete an expense, switch to Summary: the total still includes it, the cards per category are right. | Reproduce, fix, and add a regression test for ctest that fails without the fix. |
| T4 | budget | Startup logs many "Binding loop detected for property "width"". | Find all bindings of the loop, fix it without changing how the cards look. |
| T5 | tasks | A task created on a Friday with "due in 1 workday" is due on Saturday instead of Monday. | Fix it and add a unit test. |
