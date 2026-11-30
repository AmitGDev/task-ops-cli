# TaskOps CLI

A small C++23 command-line tool that sends a task to a running [TaskOps](#how-it-fits-into-taskops) instance by writing its signal file.

## What it does

`taskops.exe` writes a single line, `<command>,<unix timestamp>`, to `signal.txt` inside an instance's `watched\orders` folder. TaskOps' observer watches that file and runs the instance's task script whenever its content changes.

```text
invoice_ready,1765430400
```

- The timestamp (seconds since the Unix epoch) is always appended and is not configurable. It makes every write unique, so repeating the same command still triggers a fresh run.
- The target folder is created automatically if it does not exist.
- The tool exits with `0` on success. On any failure it prints the error to stderr and exits with `1`.

## Usage

```text
taskops.exe [--instance NAME] [--command CMD]
```

| Option | Default | Meaning |
|---|---|---|
| `--instance NAME` | none | Target the named instance. Without it, the default host instance is used. |
| `--command CMD` | `execute` | The command string written to the signal. |

Unrecognized arguments, and a flag given without a value, are ignored.

### Examples

| Command | Writes to | Content written |
|---|---|---|
| `taskops.exe` | `C:\ProgramData\TaskOps\watched\orders\signal.txt` | `execute,<timestamp>` |
| `taskops.exe --command invoice_ready` | same folder | `invoice_ready,<timestamp>` |
| `taskops.exe --instance project-alpha` | `C:\ProgramData\TaskOps\project-alpha\watched\orders\signal.txt` | `execute,<timestamp>` |
| `taskops.exe --instance project-alpha --command sync` | same as above | `sync,<timestamp>` |

On success it prints the path it wrote:

```text
Successfully wrote signal to: C:\ProgramData\TaskOps\watched\orders\signal.txt
```

## Where it writes

The tool resolves its target folder the same way the TaskOps launcher (`run.py`) resolves an instance, so the two never disagree about layout:

| Platform | Data root | Used when |
|---|---|---|
| Windows | `%ProgramData%`, falling back to `C:\ProgramData` | Always |
| Other | `/var/lib` | Always |

The full path is `<data root>\TaskOps\[<instance>\]watched\orders\signal.txt`. With no `--instance`, the instance folder is omitted and the default host instance is used.

## How it fits into TaskOps

TaskOps is a small file-signal automation system. An orchestrator starts one observer per configured folder. Each observer watches its folder for changes to `signal.txt` and, when the content changes and contains a comma, passes the command part to a task script. This CLI is the writer on the user side of that flow.

## Notes

- Windows is the primary target. The non-Windows data root exists so the tool builds and runs elsewhere, and it has to match whatever the launcher resolves on that platform.
- The `watched\orders` subfolder name is fixed. Signaling a different folder would need a new option.

## Requirements

A C++23-compatible compiler and standard library. On Linux, GCC 16 or later.

## Build and Run

- [Build on Windows](https://github.com/AmitGDev/cpp-ci-template#build-on-windows)
- [Build on Linux](https://github.com/AmitGDev/cpp-ci-template#build-on-linux)

## Code Style

- [C++](https://github.com/AmitGDev/cpp-coding-standard)
- [Python](https://github.com/AmitGDev/cpp-ci-template#python)
- [CMake](https://github.com/AmitGDev/cpp-ci-template#cmake)

## License

Copyright © 2026 Amit Gefen.

---

**Last Updated:** 2026-11-30  
**Maintainer:** AmitGDev
