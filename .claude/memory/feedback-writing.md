---
name: feedback-writing
description: Comments only where the code does not speak for itself, plain factual docs, no em or en dashes
metadata:
  type: feedback
---

Comments explain a reason, a constraint or a trap in one line, two at
most. Obvious code has no comment. No banners, no step numbers, no
restating of names. Docs are plain and factual: what is, in tables and
short sentences, without praise or filler. No em dashes or en dashes in
any text, code or commit.

**Why:** the owner wants code and docs that are worth reading.

**How to apply:** read every draft once more before committing: does each
comment say something the code does not, does every link resolve, does
every claim match the code. Search the change for U+2013 and U+2014.
