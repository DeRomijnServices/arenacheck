# How the models ran

Every attempt started in a new empty folder with `TASK.md` and `test.py`. The order of the models rotated per round. Gemini 4 Carbon came later and played its three attempts in a row, see `what-went-wrong.md`. All attempts ran one at a time on the same computer, an Apple silicon Mac.

System line for every model: `You are a contestant in a contest between AI models. Follow the task text exactly. Work only inside the current folder.`

First message for every model: `Read TASK.md in this folder and do the task.`

## Claude Opus 5.5

Tool: Claude Code. Model id: `claude-opus-5-5`. Effort: medium.

```
claude -p 'Read TASK.md in this folder and do the task.' --model claude-opus-5-5 --effort medium --output-format stream-json --verbose --tools Bash,Read,Write,Edit --allowedTools Bash Read Write Edit --permission-mode acceptEdits --setting-sources '' --strict-mcp-config --disable-slash-commands --no-session-persistence --system-prompt 'You are a contestant in a contest between AI models. Follow the task text exactly. Work only inside the current folder.'
```

## Claude Fable 5.2

Tool: Claude Code. Model id: `claude-fable-5-2`. Effort: medium.

```
claude -p 'Read TASK.md in this folder and do the task.' --model claude-fable-5-2 --effort medium --output-format stream-json --verbose --tools Bash,Read,Write,Edit --allowedTools Bash Read Write Edit --permission-mode acceptEdits --setting-sources '' --strict-mcp-config --disable-slash-commands --no-session-persistence --system-prompt 'You are a contestant in a contest between AI models. Follow the task text exactly. Work only inside the current folder.'
```

## GPT-6.3 Astra

Tool: Codex. Model id: `gpt-6.3-astra`. Effort: medium.

```
codex exec --json --skip-git-repo-check --ephemeral --ignore-user-config --ignore-rules -m gpt-6.3-astra -c 'model_reasoning_effort="medium"' -c 'web_search="disabled"' -s danger-full-access 'You are a contestant in a contest between AI models. Follow the task text exactly. Work only inside the current folder. Read TASK.md in this folder and do the task.'
```

## Kimi K3.1 Pro

Tool: API. Model id: `kimi-k3.1-pro`. Effort: default.

Moonshot AI has an API; the model ran in a small loop of our own. Each turn the model may call these tools, and gets the output back. The loop stops when it calls none.

| Tool | Description the model sees |
|---|---|
| `bash` | Run a shell command in the current folder. Returns output and exit code. |
| `write_file` | Write a text file in the current folder (overwrites). |
| `read_file` | Read a text file. |

Output above 24000 characters is cut in the middle. A command is stopped after 600 seconds. Everything the model runs is inside the sandbox; the API key is not.

## Gemini 4 Carbon

Tool: Antigravity. Model id: `gemini-4-carbon-medium`. Effort: medium.

```
agy -p 'You are a contestant in a contest between AI models. Follow the task text exactly. Work only inside the current folder. Read TASK.md in this folder and do the task.' --model gemini-4-carbon-medium --output-format stream-json --dangerously-skip-permissions --disable-slash-commands
```

## Gemini 4 Neon

Tool: Antigravity. Model id: `gemini-4-neon-medium`. Effort: medium.

```
agy -p 'You are a contestant in a contest between AI models. Follow the task text exactly. Work only inside the current folder. Read TASK.md in this folder and do the task.' --model gemini-4-neon-medium --output-format stream-json --dangerously-skip-permissions --disable-slash-commands
```

## The sandbox

The whole process of a model ran under `sandbox-exec` of macOS. Closed for reading and writing: our project folders, the judge, the folders of other entries, earlier sessions of the tools, other disks and the shared temporary folders. Open: its own folder, the programs of the system, and the network, because the tools need their own service.

## Time

20 minutes from the first message. The clock keeps running during a test. An invalid fort gets one repair round of at most 5 minutes; nobody needed it.
