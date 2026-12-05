#!/usr/bin/env python3
"""D1-bulk helper: wraps player-visible string literals in UT() and lists UT() keys.

  convert_ut.py convert <area> <file.cpp>...   rewrite files in place (keeps CRLF and Latin-1)
  convert_ut.py convert-fmt <area> <file.cpp>...  UplinkSnprintf ( buf, size, "Text %s %d", args ) with player-visible text
                                                  becomes UtFormat ( buf, size, UT("key", "Text {1} {2}"), args )
  convert_ut.py extract <dir-or-file>...       print every UT("key", "english") as JSON (key -> english)

Converted calls (only when the argument is exactly one plain string literal):
  EclRegisterButton / EclRegisterImageButton   caption and tooltip
  EclRegisterCaptionChange                     new caption
  ->SetCaption / ->SetTooltip                  the text
Skipped on purpose: empty or symbol-only text, text with printf % formats (needs UtFormat by hand),
and any text that also appears somewhere else in the file as a literal (it may be compared).
Keys are <area>.<file>.<slug>; an existing UT key is never touched.
"""
import json, os, re, sys

CALLS = {
    'EclRegisterButton': 'button',
    'EclRegisterImageButton': 'button',
    'EclRegisterCaptionChange': 'caption',
    'SetCaption': 'single',
    'SetTooltip': 'single',
}

def read(path):
    raw = open(path, 'rb').read()
    return raw.decode('latin-1')

def write(path, text):
    open(path, 'wb').write(text.encode('latin-1'))

def scan_string(s, i):
    """s[i] == '"'; returns index after the closing quote."""
    j = i + 1
    while j < len(s):
        if s[j] == '\\': j += 2; continue
        if s[j] == '"': return j + 1
        if s[j] == '\n': return j
        j += 1
    return j

def find_args(s, open_idx):
    """open_idx at '('; returns (list of (start, end) top-level arg spans, index after ')')."""
    depth = 0; i = open_idx; args = []; start = open_idx + 1
    while i < len(s):
        c = s[i]
        if c == '"': i = scan_string(s, i); continue
        if c == "'":
            j = i + 1
            while j < len(s) and s[j] != "'":
                j += 2 if s[j] == '\\' else 1
            i = j + 1; continue
        if s.startswith('//', i):
            i = s.find('\n', i);  i = len(s) if i < 0 else i; continue
        if s.startswith('/*', i):
            i = s.find('*/', i); i = len(s) if i < 0 else i + 2; continue
        if c in '([{': depth += 1
        elif c in ')]}':
            depth -= 1
            if depth == 0:
                args.append((start, i)); return args, i + 1
        elif c == ',' and depth == 1:
            args.append((start, i)); start = i + 1
        i += 1
    return None, i

STRING_ARG = re.compile(r'^\s*"((?:[^"\\\n]|\\.)*)"\s*$')

def convertible(text):
    if '%' in text: return False
    if re.match(r'^[\w\-./:@]+$', text) and ('.' in text or '/' in text): return False     # host names, file names
    if not re.search(r'[A-Za-z]{2}', text): return False
    if text.strip() != text and len(text.strip()) < 2: return False
    return True

def slug(text):
    t = re.sub(r'\\.', ' ', text)
    t = re.sub(r'[^A-Za-z0-9]+', '_', t).strip('_').lower()
    words = t.split('_')[:5]
    return '_'.join(words)[:32] or 'text'

def convert_file(path, area):
    s = read(path)
    stem = os.path.splitext(os.path.basename(path))[0]
    stem = re.sub(r'_interface$|interface$', '', stem) or stem
    stem = re.sub(r'[^a-z0-9]', '', stem.lower())
    # every literal in the file, counted, to find texts that are used elsewhere
    literal_count = {}
    for m in re.finditer(r'"((?:[^"\\\n]|\\.)*)"', s):
        literal_count[m.group(1)] = literal_count.get(m.group(1), 0) + 1
    used_keys = set(re.findall(r'UT\s*\(\s*"([^"]+)"', s))
    text_to_key = {}
    edits = []          # (start, end, replacement)
    for m in re.finditer(r'\b(' + '|'.join(CALLS) + r')\s*\(', s):
        # skip declarations / definitions / comment lines
        line_start = s.rfind('\n', 0, m.start()) + 1
        prefix = s[line_start:m.start()]
        if '//' in prefix or prefix.strip().startswith('*') or re.search(r'\b(void|int|bool|static)\s+\w*(::)?\s*$', prefix):
            continue
        args, end = find_args(s, m.end() - 1)
        if not args: continue
        kind = CALLS[m.group(1)]
        if kind == 'button':
            if len(args) == 6: idxs = [4]
            elif len(args) == 7: idxs = [4, 5]
            else: continue
        elif kind == 'caption':
            idxs = [1] if len(args) >= 2 else []
        else:
            idxs = [0] if len(args) == 1 else []
        for n, ai in enumerate(idxs):
            a0, a1 = args[ai]
            sm = STRING_ARG.match(s[a0:a1])
            if not sm: continue
            text = sm.group(1)
            if not convertible(text) or literal_count.get(text, 0) != 1 and text not in text_to_key: 
                # literal appears more than once in the file: fine only if all uses are our own captions
                if not convertible(text): continue
            key = text_to_key.get(text)
            if key is None:
                tip = kind == 'button' and len(args) == 7 and ai == 5
                base = '%s.%s.%s%s' % (area, stem, slug(text), '_tip' if tip else '')
                key = base; k = 2
                while key in used_keys: key = '%s_%d' % (base, k); k += 1
                used_keys.add(key); text_to_key[text] = key
            lit_start = a0 + len(s[a0:a1]) - len(s[a0:a1].lstrip())
            lit_end = a1 - (len(s[a0:a1]) - len(s[a0:a1].rstrip()))
            edits.append((lit_start, lit_end, 'UT("%s", "%s")' % (key, text)))
    # drop edits whose text is also a literal elsewhere that we do not convert (possible comparison)
    converted_counts = {}
    for st, en, rep in edits:
        t = re.match(r'UT\("[^"]+", "(.*)"\)$', rep).group(1)
        converted_counts[t] = converted_counts.get(t, 0) + 1
    final = [e for e in edits if literal_count.get(re.match(r'UT\("[^"]+", "(.*)"\)$', e[2]).group(1), 0) == converted_counts[re.match(r'UT\("[^"]+", "(.*)"\)$', e[2]).group(1)]]
    if not final: return 0
    out = s
    for st, en, rep in sorted(final, key=lambda e: -e[0]):
        out = out[:st] + rep + out[en:]
    # mark changed lines
    lines_changed = set()
    for st, en, rep in final: lines_changed.add(s.count('\n', 0, st))
    # include: add after the last #include
    inc = '#include "reimagined/localization/localization.h"'
    if inc not in out:
        incs = [m for m in re.finditer(r'^#include[^\r\n]*', out, re.M)]
        nl = '\r\n' if '\r\n' in out else '\n'
        mm = [m for m in incs if 'mmgr.h' in m.group(0)]
        pos = mm[0].start() if mm else incs[-1].end()          # mmgr.h must stay the last include
        text = inc + '\t// ReImagined (D1-bulk)' + nl if mm else nl + inc + '\t// ReImagined (D1-bulk)'
        out = out[:pos] + text + out[pos:]
        lines_changed = set(l + 1 if l >= out[:pos].count('\n') else l for l in lines_changed)
    # per-line comment
    nl = '\r\n' if '\r\n' in out else '\n'
    parts = out.split(nl)
    for l in lines_changed:
        if l < len(parts) and '//' not in parts[l] and 'UT(' in parts[l]:
            parts[l] += '\t\t// ReImagined (D1-bulk)'
    out = nl.join(parts)
    write(path, out)
    return len(final)

SPEC = re.compile(r'%(?:%|(?:\d*\.?\d+)?l?[sdiufc])')

def split_args(s, a0, a1):
    """top-level comma split of s[a0:a1] (the text between the call's parentheses)."""
    depth = 0; i = a0; start = a0; out = []
    while i < a1:
        c = s[i]
        if c == '"': i = scan_string(s, i); continue
        if c == "'":
            j = i + 1
            while j < a1 and s[j] != "'": j += 2 if s[j] == '\\' else 1
            i = j + 1; continue
        if c in '([{': depth += 1
        elif c in ')]}': depth -= 1
        elif c == ',' and depth == 0:
            out.append((start, i)); start = i + 1
        i += 1
    out.append((start, a1))
    return out

def visible_format(text):
    plain = SPEC.sub('', text)
    if re.match(r'^[a-z]', text): return False                 # button names like "keyboard %s"
    if '_' in text or '/' in text or '.txt' in text: return False
    if re.match(r'^[A-Z]{2,}[a-z]*\s*%[sd]$', text): return False       # button names like "BBmessage %d", "HWsale %d"
    return re.search(r'[A-Za-z]{4,}', plain) is not None or re.search(r'[A-Za-z]{2,}', plain) is not None and ' ' in plain

def convert_fmt_file(path, area):
    s = read(path)
    stem = os.path.splitext(os.path.basename(path))[0]
    stem = re.sub(r'_interface$|interface$', '', stem) or stem
    stem = re.sub(r'[^a-z0-9]', '', stem.lower())
    used_keys = set(re.findall(r'UT\s*\(\s*"([^"]+)"', s))
    seen_text = {}
    edits = []
    for m in re.finditer(r'\bUplinkSnprintf\s*\(', s):
        line_start = s.rfind('\n', 0, m.start()) + 1
        if '//' in s[line_start:m.start()]: continue
        args, end = find_args(s, m.end() - 1)
        if not args or len(args) < 4: continue
        fm = STRING_ARG.match(s[args[2][0]:args[2][1]])
        if not fm: continue
        fmt = fm.group(1)
        specs = SPEC.findall(fmt)
        real = [x for x in specs if x != '%%']
        if len(real) != len(args) - 3 or len(real) > 6 or len(real) == 0: continue
        if not visible_format(fmt): continue
        if any(x[-1] not in 'sdiu' and not x.endswith('f') and not x.endswith('ld') for x in real): continue
        if '{' in fmt or '}' in fmt: continue
        # build english text and argument list
        idx = [0]
        def rep(mm):
            if mm.group(0) == '%%': return '%'
            idx[0] += 1
            return '{%d}' % idx[0]
        text = SPEC.sub(rep, fmt)
        newargs = []
        for k, spec in enumerate(real):
            a0, a1 = args[3 + k]
            expr = s[a0:a1].strip()
            if spec.endswith('s'): newargs.append(expr)
            elif spec.endswith('f'):
                dec = re.search(r'\.(\d)', spec)
                newargs.append('UtArg ( (double) ( %s ), %s )' % (expr, dec.group(1) if dec else '6'))
            else: newargs.append('UtArg ( (int) ( %s ) )' % expr)
        if text in seen_text: key = seen_text[text]
        else:
            base = '%s.%s.%s' % (area, stem, slug(SPEC.sub(' ', fmt)))
            key = base; n = 2
            while key in used_keys: key = '%s_%d' % (base, n); n += 1
            used_keys.add(key); seen_text[text] = key
        buf = s[args[0][0]:args[0][1]].strip(); size = s[args[1][0]:args[1][1]].strip()
        rep_text = 'UtFormat ( %s, %s, UT("%s", "%s"), %s )' % (buf, size, key, text, ', '.join(newargs))
        edits.append((m.start(), end, rep_text))
    if not edits: return 0
    out = s
    for st, en, rep_text in sorted(edits, key=lambda e: -e[0]):
        out = out[:st] + rep_text + out[en:]
    lines_changed = set(s.count('\n', 0, st) for st, en, r in edits)
    inc = '#include "reimagined/localization/localization.h"'
    nl = '\r\n' if '\r\n' in out else '\n'
    if inc not in out:
        incs = [mm for mm in re.finditer(r'^#include[^\r\n]*', out, re.M)]
        mm_ = [mm for mm in incs if 'mmgr.h' in mm.group(0)]
        pos = mm_[0].start() if mm_ else incs[-1].end()
        text = inc + '\t// ReImagined (D1-bulk)' + nl if mm_ else nl + inc + '\t// ReImagined (D1-bulk)'
        out = out[:pos] + text + out[pos:]
        lines_changed = set(l + 1 if l >= out[:pos].count('\n') else l for l in lines_changed)
    parts = out.split(nl)
    for l in lines_changed:
        if l < len(parts) and '//' not in parts[l] and 'UtFormat' in parts[l]:
            parts[l] += '\t\t// ReImagined (D1-bulk)'
    write(path, nl.join(parts))
    return len(edits)

def extract(paths):
    result = {}
    files = []
    for p in paths:
        if os.path.isdir(p):
            for root, _, names in os.walk(p):
                files += [os.path.join(root, n) for n in names if n.endswith('.cpp')]
        else: files.append(p)
    for f in sorted(files):
        s = read(f)
        for m in re.finditer(r'\bUT\s*\(\s*"([^"]+)"\s*,\s*"((?:[^"\\\n]|\\.)*)"', s):
            result.setdefault(m.group(1), m.group(2).encode('latin-1', 'replace').decode('latin-1'))
    return result

if __name__ == '__main__':
    if len(sys.argv) >= 4 and sys.argv[1] == 'convert':
        total = 0
        for f in sys.argv[3:]:
            n = convert_file(f, sys.argv[2])
            if n: print('%4d  %s' % (n, f))
            total += n
        print('converted', total)
    elif len(sys.argv) >= 4 and sys.argv[1] == 'convert-fmt':
        total = 0
        for f in sys.argv[3:]:
            n = convert_fmt_file(f, sys.argv[2])
            if n: print('%4d  %s' % (n, f))
            total += n
        print('converted', total)
    elif len(sys.argv) >= 3 and sys.argv[1] == 'extract':
        print(json.dumps(extract(sys.argv[2:]), indent=2, ensure_ascii=False, sort_keys=True))
    else:
        print(__doc__)
