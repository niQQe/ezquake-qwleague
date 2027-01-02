# Contributing to the QWLeague client

Bug reports, fixes and ideas are welcome.

Something stock ezQuake does too is best fixed in
[ezQuake](https://github.com/QW-Group/ezquake-source): we merge from it, and
everyone gets the fix.

## Reporting a bug

Search the existing issues first. Say what you did, what you expected, what
happened, your client's version and your system. Security problems go through
[SECURITY.md](SECURITY.md), never an issue.

## Sending a change

1. For anything bigger than a small fix, open an issue first, so we agree on
   it before you put the work in.
2. Fork the repository and branch from `dev`.
3. Build it: [BUILD.md](BUILD.md), and [QWLEAGUE.md](QWLEAGUE.md)'s *Building*.
4. Before you open the pull request, run `tools/qwl_dev.sh check` and
   `tools/qwl_dev.sh test`.
5. Open it against `dev`, one change each. Say what was wrong, how you fixed
   it and how you tested it.

A maintainer approves every pull request, and the builds and tests must pass.
On a pull request from a fork they start once a maintainer lets them. What is
merged into `dev` goes out to the players on QWLeague's dev site at once, so
expect questions.

Your change is under the same licence as the code: the GPL, version 2 or
later. Send only what you wrote or may give under it.

## The code

- Our code is under `src/qwleague/` and follows
  [docs/c-standard.md](docs/c-standard.md). [CLAUDE.md](CLAUDE.md) is the short
  version, with the steps before a commit.
- The rest of `src/` is ezQuake's. Keep a change there as small as it can be,
  mark it with a `QWLeague` comment, list it in QWLEAGUE.md, and never reformat
  or tidy what's around it.
- Commits: `type(scope): what changed`, each one building on its own.

New art or sounds need an agreement first: they aren't under the GPL
([ART-LICENSE.md](ART-LICENSE.md)).
