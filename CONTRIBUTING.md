# Contributing to squared

Thank you for looking. squared is part of the
[squared SDK](https://squared-netizen.github.io/squared-netizen/),
maintained by one person, so a short note first saves everyone time.

squared is a ground-up rewrite and is changing quickly. Contributions are
welcome, but APIs, architecture and project structure may still change a
lot while the rewrite is under way.

## Get in touch first

Anyone who wants to contribute should write to the maintainer first, at
**SOTeric2@proton.me**.

- **Something large** (a new feature, a change to a format or an API):
  open an issue describing it before writing the code.
- **A fix or a small change**: a pull request from a branch is welcome.
  Say what it changes and why, and how you checked it.
- **A security issue**: never in public. See [SECURITY.md](SECURITY.md).

## Branches

`main` is the development branch: base all new work on it. Earlier
implementations are kept for reference only; they are not maintained and
should not be used as the basis for new work.

## Before a pull request

1. Check the documentation (`docs/`) and the open issues.
2. Keep the change focused, with no unrelated refactoring.
3. Build and test from `packages/package.squared-core/tree/squared`, as
   its README sets up: `sqmake`, `sqmake test`, and `tools/lint.sh`
   (formatting, source rules and clang-tidy; a finding fails CI). Existing
   tests must keep passing.
4. Update the documentation when a public API or behaviour changes.

## The pull request

- Say clearly what changed and why.
- Include tests for new or changed behaviour where practical.
- Add no dependency that is not needed. Builds are offline: nothing in a
  build may download anything.
- Follow the existing style (`.clang-format`, `.clang-tidy`).

The pull request's CI must be green before it is merged. The maintainer has
the final say on architecture and design.

## Licence

squared is under the MIT licence ([LICENSE](LICENSE)). By contributing,
you agree that your contribution is licensed under it too.
