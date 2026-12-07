#!/usr/bin/env python3
"""docgen.py - the user guide in AmigaGuide and HTML from one Markdown file.

    docgen.py SOURCE.md --guide OUT.guide --html OUT.html [--version V] [--date DD.MM.YYYY]

SOURCE uses a small part of Markdown: "# Title" once (the main node), "## Title" for each
further node, paragraphs, "- " and "1. " lists (continued by indented lines), ``` code blocks,
pipe tables, **bold**, `code` and links [text](#node) or [text](https://...). A "## Title"
becomes the node named by its slug; [x](#slug) links to it. The text must be ASCII (an
AmigaGuide file is read as ISO-8859-1 on AROS). Fails on a link to a missing node.
"""
import argparse
import html
import re
import sys
import textwrap

WIDTH = 76


def slug(title):
    return re.sub(r'[^a-z0-9]+', '-', title.lower()).strip('-')


def parse(text):
    """-> [(title, slug, blocks)]; a block is ('p', text) | ('ul'|'ol', [items]) | ('code', text) | ('table', rows)."""
    nodes, blocks, lines, i = [], None, text.split('\n'), 0
    while i < len(lines):
        l = lines[i]
        m = re.match(r'^(#{1,2}) (.+)$', l)
        if m:
            if (m.group(1) == '#') != (not nodes):
                sys.exit(f'docgen: line {i + 1}: one "# " title first, then "## " nodes')
            blocks = []
            nodes.append((m.group(2), 'main' if m.group(1) == '#' else slug(m.group(2)), blocks))
            i += 1
            continue
        if blocks is None:
            if l.strip():
                sys.exit(f'docgen: line {i + 1}: text before the "# " title')
            i += 1
            continue
        if not l.strip():
            i += 1
            continue
        if l.startswith('```'):
            j = i + 1
            while j < len(lines) and not lines[j].startswith('```'):
                j += 1
            if j == len(lines):
                sys.exit(f'docgen: line {i + 1}: code block not closed')
            blocks.append(('code', '\n'.join(lines[i + 1:j])))
            i = j + 1
            continue
        if l.startswith('|'):
            rows = []
            while i < len(lines) and lines[i].startswith('|'):
                cells = [c.strip() for c in lines[i].strip().strip('|').split('|')]
                if not all(re.fullmatch(r':?-+:?', c) for c in cells):
                    rows.append(cells)
                i += 1
            blocks.append(('table', rows))
            continue
        m = re.match(r'^(- |\d+\. )', l)
        if m:
            kind, items = ('ul' if l.startswith('- ') else 'ol'), []
            while i < len(lines):
                m = re.match(r'^(- |\d+\. )(.*)$', lines[i])
                if m and (('ul' if m.group(1) == '- ' else 'ol') == kind):
                    items.append(m.group(2))
                elif lines[i].startswith('  ') and lines[i].strip() and items:
                    items[-1] += ' ' + lines[i].strip()
                else:
                    break
                i += 1
            blocks.append((kind, items))
            continue
        para = []
        while i < len(lines) and lines[i].strip() and not re.match(r'^(#|```|\||- |\d+\. )', lines[i]):
            para.append(lines[i].strip())
            i += 1
        blocks.append(('p', ' '.join(para)))
    return nodes


INLINE = re.compile(r'\*\*(.+?)\*\*|`([^`]+)`|\[([^\]]+)\]\(([^)]+)\)')


def check_links(nodes):
    names = {n[1] for n in nodes}
    for title, _, blocks in nodes:
        for b in blocks:
            texts = [b[1]] if b[0] == 'p' else b[1] if b[0] in ('ul', 'ol') else \
                [c for r in b[1] for c in r] if b[0] == 'table' else []
            for t in texts:
                for m in INLINE.finditer(t):
                    if m.group(4) and m.group(4).startswith('#') and m.group(4)[1:] not in names:
                        sys.exit(f'docgen: "{title}": link to missing node {m.group(4)}')


# ------------------------------------------------------------------ AmigaGuide

def g_esc(s):
    return s.replace('\\', '\\\\').replace('@', '\\@')


def g_inline(t):
    """-> text with AmigaGuide commands; their length on screen is what visible() counts."""
    out, pos = [], 0
    for m in INLINE.finditer(t):
        out.append(g_esc(t[pos:m.start()]))
        if m.group(1):
            out.append('@{b}' + g_esc(m.group(1)) + '@{ub}')
        elif m.group(2):
            out.append(g_esc(m.group(2)))
        elif m.group(4).startswith('#'):
            out.append('@{" %s " link "%s"}' % (m.group(3).replace('"', "'"), m.group(4)[1:]))
        else:
            out.append(g_esc(f'{m.group(3)} ({m.group(4)})') if m.group(3) != m.group(4) else g_esc(m.group(4)))
        pos = m.end()
    out.append(g_esc(t[pos:]))
    return ''.join(out)


def visible(s):
    s = re.sub(r'@\{" (.*?) " link "[^"]*"\}', lambda m: '  ' + m.group(1) + '  ', s)
    s = re.sub(r'@\{u?b\}', '', s)
    return len(s.replace('\\\\', '\\').replace('\\@', '@'))


def g_wrap(text, first, rest):
    """Wrap guide text by its visible width; words never split inside a command."""
    words = re.findall(r'@\{" .*? " link "[^"]*"\}\S*|\S+', text)
    lines, cur, curlen, ind = [], first, len(first), first
    for w in words:
        wl = visible(w)
        if curlen > len(ind) and curlen + 1 + wl > WIDTH:
            lines.append(cur)
            cur, curlen, ind = rest + w, len(rest) + wl, rest
        else:
            sep = '' if curlen == len(ind) else ' '
            cur, curlen = cur + sep + w, curlen + len(sep) + wl
    lines.append(cur)
    return '\n'.join(lines)


def g_table(rows):
    plain = [[re.sub(r'`([^`]+)`', r'\1', re.sub(r'\*\*(.+?)\*\*', r'\1', c)) for c in r] for r in rows]
    w = [max(len(r[k]) for r in plain) for k in range(len(plain[0]))]
    if 2 + sum(w) + 2 * (len(w) - 1) > WIDTH:     # too wide: one wrapped entry per row
        out = []
        for r in plain[1:]:
            rest = '; '.join(f'{plain[0][k].lower()}: {c}' for k, c in enumerate(r) if k and c)
            out.append(g_wrap(g_esc(r[0] + (' - ' + rest if rest else '')), '  * ', '    '))
        return '\n'.join(out)
    out = []
    for n, r in enumerate(plain):
        out.append('  ' + '  '.join(c.ljust(w[k]) for k, c in enumerate(r)).rstrip())
        if n == 0:
            out.append('  ' + '  '.join('-' * x for x in w))
    return '\n'.join(g_esc(l) for l in out)


def guide(nodes, version, date):
    title = nodes[0][0]
    out = ['@database OpenCode.guide',
           f'@$VER: OpenCode.guide {version} ({date})',
           '@author "OpenCode for AROS"',
           '']
    for k, (t, name, blocks) in enumerate(nodes):
        out.append(f'@node "{name}" "{t.replace(chr(34), chr(39))}"')
        if k > 0:
            out.append('@toc "main"')
        out.append(f'@{{b}}{g_esc(t)}@{{ub}}\n')
        for kind, b in blocks:
            if kind == 'p':
                out.append(g_wrap(g_inline(b), '', '') + '\n')
            elif kind in ('ul', 'ol'):
                for n, it in enumerate(b, 1):
                    mark = '  * ' if kind == 'ul' else f'  {n}. '
                    out.append(g_wrap(g_inline(it), mark, ' ' * len(mark)))
                out.append('')
            elif kind == 'code':
                out.append('\n'.join('  ' + g_esc(l) for l in b.split('\n')) + '\n')
            elif kind == 'table':
                out.append(g_table(b) + '\n')
        if k == 0:
            out.append('@{b}Contents@{ub}\n')
            for t2, n2, _ in nodes[1:]:
                out.append(f'  @{{" {t2} " link "{n2}"}}')
            out.append('')
        out.append('@endnode\n')
    return '\n'.join(out)


# ------------------------------------------------------------------ HTML

def h_inline(t):
    out, pos = [], 0
    for m in INLINE.finditer(t):
        out.append(html.escape(t[pos:m.start()], quote=False))
        if m.group(1):
            out.append('<strong>' + html.escape(m.group(1), quote=False) + '</strong>')
        elif m.group(2):
            out.append('<code>' + html.escape(m.group(2), quote=False) + '</code>')
        else:
            out.append(f'<a href="{html.escape(m.group(4))}">{html.escape(m.group(3), quote=False)}</a>')
        pos = m.end()
    out.append(html.escape(t[pos:], quote=False))
    return re.sub(r'(?<![">])(https?://[^\s<),]+[^\s<),.])', r'<a href="\1">\1</a>', ''.join(out))


def page(nodes, version):
    title = nodes[0][0]
    out = ['<!DOCTYPE html>', '<html lang="en">', '<head>', '<meta charset="us-ascii">',
           f'<title>{html.escape(title)} {html.escape(version)}</title>',
           '<style>body{font-family:sans-serif;max-width:46em;margin:2em auto;padding:0 1em;line-height:1.45}'
           'pre{background:#eee;padding:.6em;overflow-x:auto}code{background:#eee}'
           'table{border-collapse:collapse}td,th{border:1px solid #bbb;padding:.2em .5em;text-align:left}'
           'img{max-width:100%}</style>', '</head>', '<body>']
    for k, (t, name, blocks) in enumerate(nodes):
        out.append(f'<h1 id="main">{html.escape(t)}</h1>' if k == 0 else f'<h2 id="{name}">{html.escape(t)}</h2>')
        for kind, b in blocks:
            if kind == 'p':
                out.append(f'<p>{h_inline(b)}</p>')
            elif kind in ('ul', 'ol'):
                out.append(f'<{kind}>' + ''.join(f'<li>{h_inline(x)}</li>' for x in b) + f'</{kind}>')
            elif kind == 'code':
                out.append(f'<pre>{html.escape(b, quote=False)}</pre>')
            elif kind == 'table':
                rows = [''.join(f'<th>{h_inline(c)}</th>' for c in b[0])] + \
                       [''.join(f'<td>{h_inline(c)}</td>' for c in r) for r in b[1:]]
                out.append('<table>' + ''.join(f'<tr>{r}</tr>' for r in rows) + '</table>')
        if k == 0:
            out.append('<h2>Contents</h2><ul>' +
                       ''.join(f'<li><a href="#{n2}">{html.escape(t2)}</a></li>' for t2, n2, _ in nodes[1:]) + '</ul>')
    out += [f'<p><small>OpenCode for AROS {html.escape(version)}</small></p>', '</body>', '</html>', '']
    return '\n'.join(out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('source')
    ap.add_argument('--guide')
    ap.add_argument('--html')
    ap.add_argument('--version', default='0')
    ap.add_argument('--date', default='01.01.2026')
    a = ap.parse_args()
    raw = open(a.source, 'rb').read()
    try:
        text = raw.decode('ascii')
    except UnicodeDecodeError as e:
        line = raw[:e.start].count(b'\n') + 1
        sys.exit(f'docgen: {a.source}:{line}: not ASCII')
    nodes = parse(text)
    check_links(nodes)
    if a.guide:
        g = guide(nodes, a.version, a.date)
        long = [l for l in g.split('\n') if not l.startswith('@') and visible(l) > WIDTH]
        if long:
            sys.exit(f'docgen: guide line wider than {WIDTH}: {long[0]!r}')
        open(a.guide, 'w', encoding='ascii', newline='\n').write(g)
    if a.html:
        open(a.html, 'w', encoding='ascii', newline='\n').write(page(nodes, a.version))
    print(f'docgen: {len(nodes)} nodes' + (f', {a.guide}' if a.guide else '') + (f', {a.html}' if a.html else ''))


if __name__ == '__main__':
    main()
