---
name: compact-command
description: Writes a complete, ready-to-paste /compact command for the current session, so work continues after compaction without losing decisions, state, findings or next steps. Use when the user asks for a compact command, a fat /compact, a handover before compacting, or says the context is nearly full ("compact command", "/compact schreiben", "Kontext ist voll").
---

# Compact command

Produce one text that starts with `/compact ` and that the user pastes as is.
Everything after `/compact` tells the summarizer what must survive. Claude
cannot run `/compact` itself.

## Before writing

1. Finish or stop what is running. Nothing in the text may depend on a
   process that ends with the session. If something has to keep running, name
   its task id and its output file.
2. Commit only if the user's rules allow it. Otherwise list what is
   uncommitted.
3. Check instead of remembering: `git status`, `git log --oneline`, the
   project's roadmap, memory and config. State and numbers come from there or
   from results of this session.
4. Move what belongs in the project (docs, memory) there first. The command
   then points to it and repeats only what is needed at once.

## What goes in

In this order, leaving out what does not apply:

1. One sentence for the summarizer: keep everything below word for word, do
   not shorten addresses, paths, commands or rules.
2. Who the user is to work with: language, tone, standing rules, what
   annoyed them, what they approved and for how long.
3. The goal, and the exact state: what works, how that was seen, what was
   never tested. Keep "seen working" apart from "should work".
4. Where things are: repository, branch, last commit, important files with
   one line each, scratch files still needed.
5. Commands that are used all the time, with their real run times.
6. Findings that were expensive: causes of faults, addresses, numbers,
   formats, decisions with their reason.
7. Wrong turns, so nobody repeats them.
8. Open problems, each with the place to start.
9. The next steps in order, the first one concrete enough to begin without
   asking.
10. Wishes the user mentioned for later.
11. What must not happen: files never to commit, actions that need a yes.

## Rules

- Facts only. Mark a guess as a guess.
- No secrets: no tokens, passwords, keys or private data. Name where they
  are kept instead.
- Permissions the user gave are quoted with their limits, never widened.
- Plain ASCII, because the text goes through terminals and clipboards.
  No em or en dashes.
- No code fences inside the text: it is shown in one itself.
- As long as it needs to be. 6,000 to 12,000 characters is normal for a long
  session; the limit is usefulness, not brevity.

## Handing it over

1. Save it as `compact-command.txt` in the session's scratch folder.
2. Show the full text in one code block.
3. Give the full path and the command that puts it on the clipboard. On
   Windows: `powershell -c "Get-Content -Raw 'PATH' | Set-Clipboard"`, on
   macOS `pbcopy < PATH`, on Linux `wl-copy < PATH` or
   `xclip -selection clipboard < PATH`. Do not touch the clipboard unasked.
4. Say in one line what was left out on purpose, if anything.
