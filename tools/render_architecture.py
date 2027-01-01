"""Render a short architecture explanation from UTF-8 JSON on stdin."""

import html
import json
import os
from pathlib import Path
import shutil
import stat
import subprocess
import sys
import tempfile


PAGE = """<!doctype html>
<html lang="en">
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<meta http-equiv="Content-Security-Policy" content="default-src 'none'; style-src 'unsafe-inline'">
<title>{title}</title>
<style>
:root {{
  color-scheme: light dark;
  --surface: light-dark(#fff, #202b30);
  --canvas: light-dark(#eef4f3, #111a1d);
  --ink: light-dark(#172c30, #edf5f5);
  --accent: light-dark(#005e56, #91dfd0);
  --line: light-dark(#b6cbca, #4c6467);
  font: 100%/1.6 system-ui, sans-serif;
  background: var(--canvas);
  color: var(--ink);
}}
main {{ max-width: 46rem; margin: 3rem auto; padding: 0 1rem; overflow-wrap: anywhere }}
h1 {{ font-size: clamp(1.7rem, 5vw, 2.8rem); line-height: 1.15; margin-bottom: .65rem }}
h2 {{ font-size: 1.15rem; margin: 2rem 0 .6rem }}
ul {{ padding-left: 1.4rem }}
.flow {{ list-style: none; padding: 0 }}
.flow li, details {{
  background: var(--surface);
  border: 1px solid var(--line);
  border-radius: .6rem;
  margin-bottom: .65rem;
  padding: .7rem 1rem;
}}
.edge {{ display: inline-block; padding: 0 .4rem }}
a {{ color: var(--accent) }}
summary {{ cursor: pointer; font-weight: 650 }}
details:target {{ border-color: var(--accent) }}
:focus-visible {{ outline: 2px solid var(--accent); outline-offset: 3px }}
code {{ font-size: .9em }}
</style>
<main>
<h1>{title}</h1>
<p>{summary}</p>
{connections}
<h2>Modules</h2>
{modules}
</main>
</html>
"""


def field(record, key, kind):
    value = record.get(key) if isinstance(record, dict) else None
    if not isinstance(value, kind) or (kind is str and not value.strip()):
        raise ValueError(f"{key} must be a {'nonempty string' if kind is str else 'list'}")
    return value


def render(explanation):
    title = html.escape(field(explanation, "title", str))
    summary = html.escape(field(explanation, "summary", str))
    records = field(explanation, "modules", list)
    if not records:
        raise ValueError("include at least one module")
    modules, links = [], {}
    for number, record in enumerate(records, 1):
        key = field(record, "id", str)
        if key in links:
            raise ValueError("module IDs must be unique")
        name = html.escape(field(record, "name", str))
        description = html.escape(field(record, "description", str))
        sources = []
        for source in field(record, "sources", list):
            if (not isinstance(source, str) or not source.strip()
                    or any(char in source for char in "\\:\r\n\0")
                    or any(part in {"", ".", ".."} for part in source.split("/"))):
                raise ValueError("source references must be repository-relative paths")
            sources.append(f"<li><code>{html.escape(source)}</code></li>")
        anchor = f"module-{number}"
        links[key] = f'<a href="#{anchor}">{name}</a>'
        references = f'<ul aria-label="Source files">{"".join(sources)}</ul>' if sources else ""
        modules.append(
            f'<details id="{anchor}"><summary>{name}</summary><p>{description}</p>{references}</details>'
        )

    connections = []
    for edge in field(explanation, "connections", list):
        source, target = field(edge, "from", str), field(edge, "to", str)
        if source not in links or target not in links:
            raise ValueError("connections must reference existing module IDs")
        label = html.escape(field(edge, "label", str))
        connections.append(
            f'<li>{links[source]} <span class="edge">{label} &rarr;</span> {links[target]}</li>'
        )
    flow = f'<h2>Connections</h2><ul class="flow">{"".join(connections)}</ul>' if connections else ""
    return PAGE.format(title=title, summary=summary, connections=flow, modules="\n".join(modules))


def save_view(document):
    root = Path.cwd()
    overrides = ("GIT_DIR", "GIT_WORK_TREE", "GIT_COMMON_DIR", "GIT_INDEX_FILE")
    if any(key in os.environ for key in overrides):
        raise ValueError("remove Git directory and index overrides")
    executable = shutil.which("git")
    git = Path(executable).resolve() if executable else None
    if git is None or git.is_relative_to(root):
        raise ValueError("run with Git installed outside this checkout")
    worktree = subprocess.run([str(git), "rev-parse", "--show-toplevel"],
                              capture_output=True, check=False)
    if worktree.returncode != 0 or Path(os.fsdecode(worktree.stdout.rstrip(b"\r\n"))).resolve() != root:
        raise ValueError("run from the Git worktree root")
    ignored = subprocess.run(
        [str(git), "check-ignore", "-q", "--", ".tmp/"],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=False,
    )
    if ignored.returncode != 0:
        raise ValueError("run from a checkout with .tmp/ ignored")
    folder = root / ".tmp"
    folder.mkdir(exist_ok=True)
    metadata = folder.lstat()
    if (not stat.S_ISDIR(metadata.st_mode)
            or getattr(metadata, "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT):
        raise ValueError(".tmp must be a local directory")
    path = None
    try:
        # Exclusive creation preserves earlier views, including on repeated runs.
        with tempfile.NamedTemporaryFile(dir=folder, prefix="architecture-", suffix=".html",
                                         delete=False) as output:
            path = Path(output.name)
            output.write(document)
    except OSError:
        if path is not None:
            path.unlink(missing_ok=True)
        raise
    return path.relative_to(root).as_posix()


def main():
    try:
        explanation = json.loads(sys.stdin.buffer.read().decode("utf-8"))
        document = render(explanation).encode("utf-8")
        path = save_view(document)
    except (OSError, ValueError, RecursionError) as error:
        print(f"Could not render architecture: {error}", file=sys.stderr)
        return 1
    print(path)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
