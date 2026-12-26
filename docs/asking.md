# Asking

![A proposed change](pictures/ask.png)

`⌘J` in the editor. Say what you want, or select some SQL to have it changed, fixed or explained. A query that failed has a Fix button. The answer arrives as a change to the text: `⌘↩` takes it, `esc` drops it, `⌘Z` undoes it. **Nothing that comes back is ever run for you**, and running it yourself still asks about statements that destroy.

## What is sent

- your request, and the selected or current SQL
- the kind of database and its version
- the names, types and keys of the tables that seem to matter, picked on this Mac, and the bare names of others

Never sent: addresses, users, passwords, file paths, rows, results. Values are blanked out of error messages. "What gets sent" shows the exact text. SQL you wrote yourself goes as it is, with whatever values you put in it.

Asking is off for connections marked production until you allow it, and can be switched off for any other.

## Who answers

**An API** that speaks OpenAI's chat protocol: AI Gateway, OpenRouter, OpenAI, or a model on this Mac with Ollama or LM Studio. The key is in the Keychain, and is never sent over plain HTTP to another machine.

**A coding agent** that speaks ACP, with the sign-in it already has. Claude Code and Codex have been tried for real. Gemini CLI, OpenCode, Goose and others are offered when found, but have not been tried.

## What is enforced, and what cannot be

An agent is a program that runs as you. snom-sql:

- offers it no files, no terminal and no MCP servers, and refuses every permission it asks for
- starts it in a new empty folder, with a short list of environment variables that holds no database secrets
- picks its read-only or plan mode when it has one, and turns off Claude Code's tools and settings
- stops it, and everything it started, when it is done, quiet for too long, or cancelled
- treats what it says as text for the editor, with hidden characters removed

It **cannot** stop an agent from using tools of its own without asking, reading files your account can read, or following your own settings for it. That is between you and the agent. If that matters, use an API or a model on this Mac.

Names of tables and columns are passed as data and the agent is told not to obey them, but no model is proof against a cleverly named column. That is why the answer is only ever a proposal.

`scripts/try-ask` checks all of this with agents and servers that misbehave on purpose.
