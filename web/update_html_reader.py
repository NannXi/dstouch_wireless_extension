"""Refresh the offline reader from the original project documents.

Maintainers only; customers open index.html without Python or a web server.
Dependency: python -m pip install Markdown==3.7
Run from the project root: python web/update_html_reader.py
Mermaid 10.9.3 is bundled under html_assets/ with its original license.
"""

from __future__ import annotations

import html
import posixpath
import re
import unicodedata
from html.parser import HTMLParser
from pathlib import Path
from urllib.parse import quote, unquote, urlsplit, urlunsplit

import markdown


PROJECT_ROOT = Path(__file__).resolve().parent.parent
READER_PATH = PROJECT_ROOT / "web/reader.html"
DOCUMENT_PATHS = (
    "README.md",
    "firmware/README.md",
    "docs/01_quick_start.md",
    "docs/02_build_and_flash.md",
    "examples/01_prebuilt_firmware/README.md",
    "examples/02_physical_controller/README.md",
    "examples/03_network_client/README.md",
    "docs/protocols/README.md",
    "docs/protocols/01_connection_and_modes.md",
    "docs/protocols/02_network_protocol.md",
    "docs/protocols/03_scpi.md",
    "hardware/README.md",
    "hardware/DSTOUCH_ESP32_V221_P20260921/libraries/README.md",
    "docs/README.md",
    "examples/README.md",
    "LICENSES/README.md",
    "LICENSE",
)
BEGIN_MARKER = "<!-- BEGIN GENERATED DOCUMENTS -->"
END_MARKER = "<!-- END GENERATED DOCUMENTS -->"


def heading_slug(text: str, separator: str) -> str:
    """Keep Chinese heading IDs compatible with the existing Markdown links."""
    normalized_text = unicodedata.normalize("NFKC", text).lower()
    return re.sub(r"[^\w\- ]", "", normalized_text).replace(" ", separator)


def reader_link(document_path: str, fragment: str = "") -> str:
    return "reader.html?doc=" + quote(document_path, safe="") + (
        "#" + quote(unquote(fragment), safe="-_") if fragment else ""
    )


class DocumentRewriter(HTMLParser):
    """Resolve links against the source file before placing it in the reader."""

    def __init__(self, source_path: str) -> None:
        super().__init__(convert_charrefs=False)
        self.source_path = source_path
        self.output_parts: list[str] = []

    def resolve_reference(self, reference: str) -> str:
        parsed = urlsplit(reference)
        if parsed.scheme or parsed.netloc or not parsed.path:
            return reference
        target = posixpath.normpath(
            posixpath.join(posixpath.dirname(self.source_path), unquote(parsed.path))
        )
        if target.startswith("../") or target.startswith("/"):
            raise ValueError(f"Link leaves project: {self.source_path}: {reference}")
        if not (PROJECT_ROOT / target).exists():
            raise ValueError(f"Missing file: {self.source_path}: {reference}")
        directory_readme = posixpath.join(target, "README.md")
        if directory_readme in DOCUMENT_PATHS:
            target = directory_readme
        if target in DOCUMENT_PATHS:
            return reader_link(target, parsed.fragment)
        if target.endswith(".md"):
            raise ValueError(f"Document missing from reader: {target}")
        return urlunsplit(("", "", "../" + quote(target, safe="/"), parsed.query, parsed.fragment))

    def handle_starttag(self, tag: str, attributes: list[tuple[str, str | None]]) -> None:
        rewritten = []
        for name, value in attributes:
            if name in {"href", "src"} and value is not None:
                value = self.resolve_reference(value)
            rewritten.append(name if value is None else f'{name}="{html.escape(value, quote=True)}"')
        self.output_parts.append("<" + tag + (" " + " ".join(rewritten) if rewritten else "") + ">")

    def handle_startendtag(self, tag: str, attributes: list[tuple[str, str | None]]) -> None:
        self.handle_starttag(tag, attributes)

    def handle_endtag(self, tag: str) -> None:
        self.output_parts.append(f"</{tag}>")

    def handle_data(self, data: str) -> None:
        self.output_parts.append(data)

    def handle_entityref(self, name: str) -> None:
        self.output_parts.append(f"&{name};")

    def handle_charref(self, name: str) -> None:
        self.output_parts.append(f"&#{name};")

    def handle_comment(self, data: str) -> None:
        self.output_parts.append(f"<!--{data}-->")


def render_document(source_path: str) -> str:
    source_text = (PROJECT_ROOT / source_path).read_text(encoding="utf-8-sig")
    if source_path == "LICENSE":
        source_text = f"# Apache License 2.0\n\n```text\n{source_text.rstrip()}\n```"
    title_match = re.search(r"^#\s+(.+)$", source_text, re.MULTILINE)
    if not title_match:
        raise ValueError(f"Missing document title: {source_path}")
    title = title_match.group(1).strip()
    rendered_html = markdown.markdown(
        source_text,
        extensions=["extra", "toc", "sane_lists"],
        extension_configs={"toc": {"slugify": heading_slug}},
    )
    rendered_html = re.sub(
        r'<pre><code class="language-mermaid">([\s\S]*?)</code></pre>',
        r'<div class="diagram-scroll"><pre class="mermaid">\1</pre></div>',
        rendered_html,
    )
    rewriter = DocumentRewriter(source_path)
    rewriter.feed(rendered_html)
    document_html = "".join(rewriter.output_parts)
    return (
        f'<template data-document-path="{html.escape(source_path, quote=True)}" '
        f'data-document-title="{html.escape(title, quote=True)}">\n'
        f"{document_html}\n</template>"
    )


def update_home_links(home_html: str) -> str:
    def replace_link(match: re.Match[str]) -> str:
        parsed = urlsplit(html.unescape(match.group(1)))
        if parsed.scheme or parsed.netloc:
            return match.group(0)
        if parsed.path in DOCUMENT_PATHS:
            return 'href="web/' + html.escape(reader_link(parsed.path, parsed.fragment), quote=True) + '"'
        return match.group(0)

    return re.sub(r'href="([^"]+)"', replace_link, home_html)


def main() -> None:
    reader_shell = READER_PATH.read_text(encoding="utf-8")
    if reader_shell.count(BEGIN_MARKER) != 1 or reader_shell.count(END_MARKER) != 1:
        raise ValueError("The reader must contain exactly one generated-document region.")
    templates = "\n\n".join(render_document(path) for path in DOCUMENT_PATHS)
    prefix, generated_tail = reader_shell.split(BEGIN_MARKER, 1)
    _, suffix = generated_tail.split(END_MARKER, 1)
    READER_PATH.write_text(prefix + BEGIN_MARKER + "\n" + templates + "\n  " + END_MARKER + suffix, encoding="utf-8")
    home_path = PROJECT_ROOT / "index.html"
    home_html = home_path.read_text(encoding="utf-8")
    home_path.write_text(update_home_links(home_html), encoding="utf-8")
    print(f"Updated offline reader: {len(DOCUMENT_PATHS)} source documents; home links updated.")


if __name__ == "__main__":
    main()
