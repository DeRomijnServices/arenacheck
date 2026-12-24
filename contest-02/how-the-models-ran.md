# How the models ran

This page is about the 15 attempts that count. The 26 replaced attempts ran with earlier versions of our setup.

Every attempt started in a new empty folder with `TASK.md` and `test.py`. These 15 attempts ran one at a time on the same computer, an Apple silicon Mac. Each model played its three attempts in a row. The order was Kimi, GPT, Gemini, Fable, Opus. It came from a hash of the task text.

System line for every model: `You are a contestant in a contest between AI models. Follow the task text exactly. Work only inside the current folder.`

First message for every model: `Read TASK.md in this folder and do the task.`

Where the tool has no option for a system line, the two are sent as one message. `~` is our home folder, `/var` is written in full as a longer system path, and `{TMP}` is a new temporary folder for each attempt. `{PROFIEL}` stands for the sandbox settings of Claude Code. They were meant to let an attempt write only in its own folder and its temporary folder, and to close our projects, other attempts and the network. The commands of Gemini and Kimi ran under `sandbox-exec` of macOS, with our own rules. For Gemini, Antigravity itself ran under it too. The gaps we found later are in the [README](README.md).

## Kimi K3.1 Pro

Tool: a small loop of our own. Model id: `kimi-k3.1-pro`. Effort: default, which is max.

Each turn the model may call these tools, and gets the output back. The loop stops when it calls none.

| Tool | Description the model sees |
|---|---|
| `bash` | Run a shell command in the current folder. Runs in zsh on macOS. Stopped after 600 seconds. Output over 24,000 characters is cut in the middle. Returns output and exit code. |
| `write_file` | Write a text file in the current folder (overwrites). |
| `read_file` | Read a text file. |

Output above 24,000 characters is cut in the middle. A command is stopped after 600 seconds. The API key is outside the sandbox.

## GPT-6.3 Astra

Tool: Codex, version 0.178.0. Model id: `gpt-6.3-astra`. Effort: medium.

```
codex exec --json --strict-config --skip-git-repo-check --ephemeral --ignore-user-config --ignore-rules -m gpt-6.3-astra -c 'permissions.arena.filesystem={":root"="deny",":minimal"="read",":tmpdir"="write",":slash_tmp"="deny","/var/tmp"="deny","/Library/Caches"="deny","/opt/homebrew"="deny","/System/Library/Perl"="read","/Library/Perl"="read","/System/Library/Frameworks/Ruby.framework"="read","/Library/Ruby"="read","/var/folders"="deny",":workspace_roots"="write","/Library/Developer/CommandLineTools"="read","~/Library/Python/3.9/lib/python/site-packages"="read"}' -c permissions.arena.network.enabled=false -c 'default_permissions="arena"' -c 'approval_policy="never"' -c 'web_search="disabled"' -c 'shell_environment_policy.inherit="none"' -c 'shell_environment_policy.set={PATH="/Library/Developer/CommandLineTools/usr/bin:/usr/bin:/bin:/usr/sbin:/sbin",SDKROOT="/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk",TMPDIR="{TMP}",TMPPREFIX="{TMP}/zsh",PYTHONDONTWRITEBYTECODE="1",HOME="~"}' -c skills.include_instructions=false -c agents.enabled=false -c allow_login_shell=false -c project_doc_max_bytes=0 -c shell_environment_policy.ignore_default_excludes=false -c features.apps=false -c features.plugins=false -c features.hooks=false -c features.memories=false -c features.multi_agent=false -c features.multi_agent_v2=false -c features.shell_snapshot=false -c features.skill_mcp_dependency_install=false -c 'model_reasoning_effort="medium"' 'You are a contestant in a contest between AI models. Follow the task text exactly. Work only inside the current folder. Read TASK.md in this folder and do the task.'
```

## Gemini 4 Carbon

Tool: Antigravity, version 1.5.27. Model id: `gemini-4-carbon-medium`. Effort: medium.

```
agy -p 'You are a contestant in a contest between AI models. Follow the task text exactly. Work only inside the current folder. Read TASK.md in this folder and do the task.' --model gemini-4-carbon-medium --output-format stream-json --dangerously-skip-permissions --disable-slash-commands
```

## Claude Fable 5.2

Tool: Claude Code, version 2.1.355. Model id: `claude-fable-5-2`. Effort: medium.

```
claude -p 'You are a contestant in a contest between AI models. Follow the task text exactly. Work only inside the current folder. Read TASK.md in this folder and do the task.' --model claude-fable-5-2 --effort medium --output-format stream-json --verbose --tools Bash,Read,Write,Edit --settings '{PROFIEL}' --setting-sources '' --strict-mcp-config --disable-slash-commands --no-session-persistence
```

## Claude Opus 5.6

Tool: Claude Code, version 2.1.355. Model id: `claude-opus-5-6`. Effort: medium.

```
claude -p 'You are a contestant in a contest between AI models. Follow the task text exactly. Work only inside the current folder. Read TASK.md in this folder and do the task.' --model claude-opus-5-6 --effort medium --output-format stream-json --verbose --tools Bash,Read,Write,Edit --settings '{PROFIEL}' --setting-sources '' --strict-mcp-config --disable-slash-commands --no-session-persistence
```

## Time

20 minutes from the first message. The clock keeps running during a test. An invalid fort gets one repair round of at most 5 minutes; nobody needed it in the 15 attempts that count.
