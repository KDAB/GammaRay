#!/usr/bin/env python3
# Weighted cost of a subagent transcript: uncached input + 1.25 cache writes + 0.1 cache reads
# + 5 output, counted once per API call (message id); turns = API calls.
import json
import sys


def metrics(path):
    calls = {}
    model = None
    tools = 0
    gcalls = 0
    for line in open(path):
        entry = json.loads(line)
        msg = entry.get('message') or {}
        if msg.get('role') != 'assistant' or 'usage' not in msg:
            continue
        model = msg.get('model', model)
        calls[msg.get('id')] = msg['usage']
        for block in msg.get('content') or []:
            if block.get('type') == 'tool_use':
                tools += 1
                cmd = json.dumps(block.get('input'))
                gcalls += cmd.count('gammaray-agent') + cmd.count('$G ')
    u = {k: sum(c.get(k, 0) or 0 for c in calls.values())
         for k in ('input_tokens', 'cache_creation_input_tokens', 'cache_read_input_tokens', 'output_tokens')}
    cost = u['input_tokens'] + 1.25 * u['cache_creation_input_tokens'] + 0.1 * u['cache_read_input_tokens'] + 5 * u['output_tokens']
    return model, cost, len(calls), tools, u


for path in sys.argv[1:]:
    label, _, path = path.rpartition('=')
    model, cost, turns, tools, u = metrics(path)
    print(f"{label or path}\t{model}\t{cost / 1000:.1f}K\t{turns} turns\t{tools} tool calls\t"
          f"in {u['input_tokens']} cw {u['cache_creation_input_tokens']} cr {u['cache_read_input_tokens']} out {u['output_tokens']}")
