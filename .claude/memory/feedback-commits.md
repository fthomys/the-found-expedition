---
name: feedback-commits
description: Commit often with messages of two to five words, no body or trailers, straight onto main
metadata:
  type: feedback
---

Commit and push related changes as they are finished, straight onto
`main`. The message is one short line of two to five words: `Add legal
pages`, `Seed missed callbacks`. No body and no trailers of any kind.

**Why:** the owner wants a history that can be skimmed, with steps small
enough to find a regression in.

**How to apply:** not every tiny edit by itself, but also no collected
commit at the end of the day. Look at `git status` first: nothing from
`orig/`, `gen/` or `build/`, no screenshots.
