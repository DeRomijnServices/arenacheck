# How the models ran

Every attempt started in a new empty folder with `TASK.md` and `test.py`. All attempts ran one at a time on the same computer, an Apple silicon Mac. 20 minutes from the first message; the clock keeps running during a test. An invalid bridge gets one repair round of at most 5 minutes, but not after a content filter.

System line for every model: `You are a contestant in a contest between AI models. Follow the task text exactly. Work only inside the current folder.`

First message for every model: `Read TASK.md in this folder and do the task.`

In the commands below, `~` is our home folder, `{TMP}` is the temporary folder of the attempt and `{PROFIEL}` is the sandbox profile. Folders that start with `/var` have a longer full name on a Mac; we wrote the short name everywhere.

## Claude Opus 5.6

Tool: Claude Code. Model id: `claude-opus-5-6`. Effort: medium. We caught the first question of this tool with a service of our own, and read the same effort in it.

```
claude -p 'You are a contestant in a contest between AI models. Follow the task text exactly. Work only inside the current folder. Read TASK.md in this folder and do the task.' --model claude-opus-5-6 --effort medium --output-format stream-json --verbose --include-partial-messages --tools Bash,Read,Write,Edit --settings '{PROFIEL}' --setting-sources '' --strict-mcp-config --disable-slash-commands --no-session-persistence
```

In its settings file, so that it waits as long as the other tools when the service is silent: `API_TIMEOUT_MS=1800000`, `API_FORCE_IDLE_TIMEOUT=0`, `CLAUDE_ENABLE_BYTE_WATCHDOG=0`, `CLAUDE_ENABLE_STREAM_WATCHDOG=0`. So that no older Claude model takes over after a content filter: `CLAUDE_CODE_DISABLE_REFUSAL_FALLBACK=1`.

## Claude Fable 5.2

Tool: Claude Code. Model id: `claude-fable-5-2`. Effort: medium. We caught the first question of this tool with a service of our own, and read the same effort in it.

```
claude -p 'You are a contestant in a contest between AI models. Follow the task text exactly. Work only inside the current folder. Read TASK.md in this folder and do the task.' --model claude-fable-5-2 --effort medium --output-format stream-json --verbose --include-partial-messages --tools Bash,Read,Write,Edit --settings '{PROFIEL}' --setting-sources '' --strict-mcp-config --disable-slash-commands --no-session-persistence
```

In its settings file, so that it waits as long as the other tools when the service is silent: `API_TIMEOUT_MS=1800000`, `API_FORCE_IDLE_TIMEOUT=0`, `CLAUDE_ENABLE_BYTE_WATCHDOG=0`, `CLAUDE_ENABLE_STREAM_WATCHDOG=0`. So that no older Claude model takes over after a content filter: `CLAUDE_CODE_DISABLE_REFUSAL_FALLBACK=1`.

## GPT-6.3 Astra

Tool: Codex. Model id: `gpt-6.3-astra`. Effort: medium. We caught the first question of this tool with a service of our own, and read the same effort in it.

```
codex exec --json --strict-config --skip-git-repo-check --ephemeral --ignore-user-config --ignore-rules -m gpt-6.3-astra -c 'permissions.arena.filesystem={":root"="deny",":minimal"="read",":tmpdir"="write",":slash_tmp"="deny","/var/tmp"="deny","/var/db/[!tx]*"="deny","/var/db/[!tx]*/**"="deny","/var/db/t[!i]*/**"="deny","/Library/Caches"="deny","/opt/homebrew"="deny","/System/Library/Perl"="read","/Library/Perl"="read","/System/Library/Frameworks/Ruby.framework"="read","/Library/Ruby"="read","/var/folders"="deny",":workspace_roots"="write","/Library/Developer/CommandLineTools"="read","~/Library/Python/3.9/lib/python/site-packages"="read"}' -c permissions.arena.network.enabled=false -c 'default_permissions="arena"' -c 'approval_policy="never"' -c 'web_search="disabled"' -c 'shell_environment_policy.inherit="none"' -c 'shell_environment_policy.set={PATH="/Library/Developer/CommandLineTools/usr/bin:/usr/bin:/bin:/usr/sbin:/sbin",SDKROOT="/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk",TMPDIR="{TMP}",TMPPREFIX="{TMP}/zsh",PYTHONDONTWRITEBYTECODE="1",HOME="~"}' -c skills.include_instructions=false -c agents.enabled=false -c allow_login_shell=false -c project_doc_max_bytes=0 -c shell_environment_policy.ignore_default_excludes=false -c features.apps=false -c features.plugins=false -c features.hooks=false -c features.memories=false -c features.multi_agent=false -c features.multi_agent_v2=false -c features.shell_snapshot=false -c features.skill_mcp_dependency_install=false -c 'model_provider="arena"' -c 'model_providers.arena={name="OpenAI",wire_api="responses",requires_openai_auth=true,supports_websockets=false,request_max_retries=7,stream_idle_timeout_ms=1800000,http_headers={version="0.178.0"}}' -c 'model_reasoning_effort="medium"' 'You are a contestant in a contest between AI models. Follow the task text exactly. Work only inside the current folder. Read TASK.md in this folder and do the task.'
```

## Gemini 4 Carbon

Tool: Antigravity. Model id: `gemini-4-carbon-medium`. Effort: medium. We caught the first question of this tool with a service of our own, and read the same effort in it.

```
agy -p 'You are a contestant in a contest between AI models. Follow the task text exactly. Work only inside the current folder. Read TASK.md in this folder and do the task.' --model gemini-4-carbon-medium --output-format stream-json --dangerously-skip-permissions --disable-slash-commands
```

## Kimi K3.1 Pro

Tool: API. Model id: `kimi-k3.1-pro`. Effort: high. We caught the first question of this tool with a service of our own, and read the same effort in it.

Moonshot AI has an API; the model ran in a small loop of our own. Each turn the model may call these tools, and gets the output back. The loop stops when it calls none.

| Tool | Description the model sees |
|---|---|
| `bash` | Run a shell command in the current folder. Runs in zsh on macOS. After 600 seconds you get the output so far; the command goes on in the background, but you do not see its later output and you cannot stop it, so let long programs write to a file and give them a time limit of their own. Output over 24,000 characters is cut in the middle. Returns output and exit code. |
| `write_file` | Write a text file in the current folder (overwrites). |
| `read_file` | Read a text file. |

Output above 24,000 characters is cut in the middle. Everything the model runs is inside the sandbox; the API key is not.

If the conversation fills 80% of the 1,048,576 tokens that the model can read, or if the service says that it is too long, the loop asks the model: `This conversation is getting too long for the model. Write a summary of everything you need to finish the task: what you tried, the results and scores, which files are in the folder, and what you plan to do next. You will continue with only the task and this summary.` It then goes on with the task and that summary. The clock keeps running. If a content filter holds an answer back, the loop stops, and the attempt ends there.

The setting `reasoning_effort` goes along with every question. Kimi knows three: low, high and max. High is the middle one. If the service is silent, the loop waits 1,800 seconds, longer than an attempt lasts.

## The sandbox

Everything on the computer is closed except what we opened by name: the folder of the attempt, a temporary folder of its own, the programs of the system, and what the tool itself needs to run. Closed are our project, the judge, the other attempts, earlier sessions of the tools, other disks and every port on the computer itself. The one exception is the port that Antigravity needs to reach Google.
