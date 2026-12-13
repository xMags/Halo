# Contributing to Halo

Thanks for your interest in Halo. It is maintained by one person in their
spare time, so review time is limited. Please read this guide before opening
an issue or a pull request: contributions that do not follow it are closed
without review.

## Issues first

Every pull request needs an issue that a maintainer has accepted.

- **Bug reports:** include the app and platform (for example Windows desktop
  or Android TV), the version, the steps to reproduce, what you expected and
  what happened. Search the existing issues first.
- **Feature requests:** describe the problem you want solved, not only the
  solution. Not every request fits Halo, and a request is not a promise.
- **Security problems:** do not open a public issue. Email
  [info@lastprojects.com](mailto:info@lastprojects.com) instead.

Never paste an addon's address, a debrid key, a sign-in token or a log that
contains one: many addon addresses carry the account they belong to. Replace
the private part with `<redacted>`.

## Pull requests

Open a pull request only for an accepted issue, and link it in the
description. Keep it to that one change.

These are closed without review:

- Pull requests with no accepted issue.
- Typo, wording, formatting or whitespace changes on their own.
- Refactors, renames or "cleanups" nobody asked for.
- Dependency bumps, unless an issue asks for one.
- Changes that add a web app, a webview wrapper or browser-based playback.
  Halo's apps are native, each with a real player.
- Generated code the author has not built, run and understood. If an AI tool
  wrote a substantial part of your change, say so; you stay responsible for
  every line.
- Anything with copyrighted media, private values (real server addresses,
  keys, passwords, accounts) or code you are not free to license under the
  GPL-3.0.

### Before you submit

1. Follow the existing code style (`apps/desktop/.clang-format` for C++).
2. Add or update tests when you change behaviour.
3. Run the checks for what you changed, and say in the pull request which
   ones you ran:

   ```powershell
   # Server and shared TypeScript
   corepack pnpm -r typecheck
   corepack pnpm --filter @halo/api test

   # Desktop (from apps/desktop)
   scripts\check.ps1

   # Mobile and TV (from apps/mobile)
   .\gradlew.bat :composeApp:testDebugUnitTest :composeApp:assembleDebug
   ```

   iOS changes also need a build on macOS; say so if you could not run one.
4. Use `example.com` for addresses in code, tests and docs. Your own values
   belong in the git-ignored `.env.local` files.
5. Describe what changed for the user, and include screenshots for visual
   changes.

### Commit messages

One line, in the [Conventional Commits](https://www.conventionalcommits.org/)
style, under 72 characters, saying what changed:

```text
fix(desktop): resume downloads after the network returns
feat(mobile): sort the library by date added
```

## Licence

Halo is licensed under the [GNU General Public License v3.0](LICENSE). By
submitting a contribution, you agree that it is licensed under the same terms.
