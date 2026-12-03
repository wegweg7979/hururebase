# hururebase

![hururebase showing hurubase's plan for bluefin](docs/window.png)

[hurubase](../hurunagus-rebase) is the safe rebase helper: give it an image
address, it preflights, plans, asks, and after the reboot walks a fix checklist.
It lives in a terminal, which is right for the parts that change the machine — but
the plan is long, the prompts are one at a time, and what it says about the *next*
step is easy to lose in scrollback. hururebase is that flow in a window.

## What it shows, and where it comes from

| Panel | Source |
|---|---|
| Running deployment, staged, deployment count | `rpm-ostree status --json` |
| Targets and their desktop / DM / apply tool | `hurubase --list`, parsed |
| The plan: refusals, warnings, apply path, notes | `hurubase --check <address>`, verbatim |
| Rebase progress after a reboot | `/var/lib/hurubase/state` |
| The run itself | `hurubase <address>` under a pseudo-terminal |

Nothing here re-derives the safety verdict. If hurubase would refuse, the window
says refused, in hurubase's words — a second opinion that disagreed with the tool
that applies the change would be worse than none.

## The parts that matter in practice

- **Its own questions, answered from the window.** hurubase prompts on `/dev/tty`,
  so the run happens inside a pty (`script -qfec …`): the exact question it printed
  (`Apply this rebase to … now?`) appears over the console with Yes/No, and the
  answer goes back exactly as if typed. No answer is ever assumed.
- **Passwords stay out of the GUI.** If `sudo -n` works, the run stays in the
  window. If it does not — the normal case — the Apply button opens the same
  command in **foot**, where sudo prompts as usual. The app never asks for,
  receives, or types a password, and it says which of the two it will do.
- **Refusals are loud.** A plan with a refusal turns the pane's border red, the
  apply button off, and the count into the section header.
- **After the reboot it knows where you are.** Step 1 vs step 2 vs "booted on the
  target, checklist left" come from hurubase's own state file, so the Continue
  button is about the step you are actually on.

## Keys

| Key | Action |
|---|---|
| click a target | select it and preflight it |
| `P` | preflight the address in the field |
| `A` | apply the rebase (or open it in foot) |
| `C` | continue the recorded rebase |
| `L` | show/hide the console |
| `Q` / `Esc` | quit |

## From a shell

```text
hururebase                    the window
hururebase --target REF       open on that address, already preflighted
hururebase --list             hurubase --list, unmodified
hururebase --check REF        hurubase --check REF, unmodified
hururebase --json             deployment, staged, rebase state, variants
```

`--json` is what the fleet board or a script wants: it answers "which image is this
box on, is a rebase half-finished, and is sudo passwordless here".

## Install

```sh
sudo dnf copr enable wegweg7979/hururebase
sudo dnf install hururebase
```

From source:

```sh
bin/build          # cmake + make into build/hururebase
bin/test           # offscreen Qt Test: parsers, ref validation, a real pty prompt round-trip
```

The RPM spec in `rpm/` builds from the GitHub tag, same as the other huru apps.
hurubase is deliberately not a dependency — the app discovers it
(`HURUBASE_BIN`, `~/.local/bin`, `~/Documents/GitHub/hurunagus-rebase`,
`/usr/bin`).

## Scope

- It never decides a rebase is safe, never reboots, never prunes a deployment,
  and never edits hurubase's state.
- An address is validated before it reaches a shell: `registry/owner/name[:tag]`,
  no spaces, no shell metacharacters.
- Closing the window while a run is in flight stops it (SIGTERM through the pty),
  which is also how hurubase's own Ctrl+C would behave.
