---
name: feedback-tools
description: Tools built for development are kept in tools/ with a docstring, not thrown away
metadata:
  type: feedback
---

A script that helps development (translating, building, running, reading a
format, comparing versions) belongs in `tools/`, with a docstring that
shows the call. One-off checks stay in a scratch folder.

**Why:** the owner wants other machines and contributors to have the same
tools.

**How to apply:** Python 3.10 without packages beyond `capstone`, paths
relative to the repository, the same call on Windows, Linux and macOS.
