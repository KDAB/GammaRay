# Evaluation of gammaray-agent

Material of the evaluation in AGENT_INTERFACE_EVALUATION.md (phase 0 of the agent interface
proposal). Not meant to be merged: the apps contain planted bugs.

- `budget/`: QML app with a C++ model, bugs for T1, T3 and T4.
- `tasks/`: Qt Widgets app, bugs for T2 and T5.
- `ANSWERS.md`: the planted bugs. Keep it away from the agents.
- `PROMPTS.md`: the prompts of both arms and the tasks.
- `setup.sh`: copies and builds one app per run, e.g.
  `QT_PREFIX=~/Qt/6.8.4/gcc_64 ./setup.sh T1-base T1-agent`. The runs go to `$RUNS`, by default
  `/tmp/gammaray-agent-eval`. GammaRay has to be built against the same Qt.
