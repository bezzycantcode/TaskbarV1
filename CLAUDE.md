# Working on Barsmith

## Releasing: group changes, publish only when asked
- Build and test changes as they are asked for, but do not publish a version until the user says to. Then publish everything waiting as one version.
- Until then, commit and push finished work to the session's own branch only, and leave the version number, `version.txt`, `Barsmith-Setup.exe` and `versions/` alone: once those reach `main`, computers see a new version.
- `./build.sh` rewrites those files. Run it only for a release; to test, compile separately.
- Before starting and before publishing, fetch `main` and look for other `claude/*` branches with waiting work. Tell the user what is waiting; never overwrite another session's work.

## Publishing, once the user says so
1. Raise the version in `src/app.h`, `src/app.rc` (both forms) and `installer.nsi`, run `./build.sh`, test, then push to `main`.
2. Give the user the code: the first 20 characters of the SHA-256 of `versions/<version>/Barsmith-Setup.exe`, in capitals, in groups of four.
3. The user compares it in settings > System > Approve updates, presses Approve and pastes back `APPROVE <version> <signature>`.
4. Run `python3 tools/accept-approval.py <version> <signature>`. If it says Valid, commit `versions/<version>/signature.txt` and push it to `main`. Until then no computer installs the version.

Never change `UPDATE_KEY` in `src/signing.h`, weaken the signature check or rebuild a version that is already approved, unless the user clearly asks for exactly that. Never ask for the secret key.

## Talking to the user
Short answers in plain words, with simple numbered steps. Split large jobs over several agents; do small ones directly.
