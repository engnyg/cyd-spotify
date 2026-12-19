"""Build the Zhuyin dictionary blob ("ZYD1", see lib/zhuyin/src/dict.h).

Real dictionary (from McBopomofo, MIT):
  python -I tools/build_dict.py --mcbopomofo .downloads/mcbopomofo/Source/Data
    -> lib/zhuyin_data/src/zhuyin_dict.c + zhuyin_dict.h
Test dictionary from a TSV (phrase<TAB>syllables<TAB>frequency):
  python -I tools/build_dict.py --tsv test/fixtures/mini_dict.tsv --header test/fixtures/mini_dict.h
"""
import argparse
import math
import pathlib
import struct

ROOT = pathlib.Path(__file__).resolve().parent.parent
INITIALS = "ㄅㄆㄇㄈㄉㄊㄋㄌㄍㄎㄏㄐㄑㄒㄓㄔㄕㄖㄗㄘㄙ"
MEDIALS = "ㄧㄨㄩ"
FINALS = "ㄚㄛㄜㄝㄞㄟㄠㄡㄢㄣㄤㄥㄦ"
TONES = {"ˊ": 2, "ˇ": 3, "ˋ": 4, "˙": 5}
MAX_PHRASES = 50000
HIDDEN = 0x8000


def parse_syllable(s: str):
    ini = med = fin = 0
    tone = 1
    if not s:
        return None
    for ch in s:
        if ch in INITIALS and not ini:
            ini = INITIALS.index(ch) + 1
        elif ch in MEDIALS and not med:
            med = MEDIALS.index(ch) + 1
        elif ch in FINALS and not fin:
            fin = FINALS.index(ch) + 1
        elif ch in TONES:
            tone = TONES[ch]
        else:
            return None
    if not (ini or med or fin):
        return None
    return (ini << 9) | (med << 7) | (fin << 3) | tone


def freq_bucket(occ: int) -> int:
    return min(255, int(round(math.log2(occ + 1) * 16)))


def build(chars: dict, phrases: list) -> bytes:
    """chars: {(char, syl): freq}; phrases: [(text, [syl...], freq)] (text length 2-4)."""
    # Every phrase character needs a (char, syl) entry; add hidden ones where missing.
    hidden = set()
    for text, syls, _ in phrases:
        for ch, s in zip(text, syls):
            if (ch, s) not in chars:
                chars[(ch, s)] = 0
                hidden.add((ch, s))
    order = sorted(chars, key=lambda k: (k[1], k in hidden, -chars[k], ord(k[0])))
    index = {k: i for i, k in enumerate(order)}
    assert len(order) < 65536
    char_bytes = b"".join(struct.pack("<HH", k[1] | (HIDDEN if k in hidden else 0), ord(k[0])) for k in order)

    by_len = {2: [], 3: [], 4: []}
    for text, syls, freq in phrases:
        by_len[len(text)].append((tuple(syls), -freq, text, [index[(c, s)] for c, s in zip(text, syls)], freq))
    p_bytes, f_bytes, counts = {}, {}, {}
    for n in (2, 3, 4):
        rows = sorted(by_len[n])
        counts[n] = len(rows)
        p_bytes[n] = b"".join(struct.pack("<" + "H" * n, *r[3]) for r in rows)
        f_bytes[n] = bytes(freq_bucket(r[4]) for r in rows)

    header_size = 48
    off = header_size
    offs = {}
    offs["chars"] = off
    off += len(char_bytes)
    for n in (2, 3, 4):
        offs[f"p{n}"] = off
        off += len(p_bytes[n])
    for n in (2, 3, 4):
        offs[f"f{n}"] = off
        off += len(f_bytes[n])
    header = b"ZYD1" + struct.pack(
        "<11I", len(order), counts[2], counts[3], counts[4], offs["chars"], offs["p2"], offs["p3"], offs["p4"],
        offs["f2"], offs["f3"], offs["f4"])
    assert len(header) == header_size
    return header + char_bytes + b"".join(p_bytes[n] for n in (2, 3, 4)) + b"".join(f_bytes[n] for n in (2, 3, 4))


def c_array(name: str, blob: bytes) -> str:
    lines = [f"const unsigned char {name}[{len(blob)}] = {{"]
    for i in range(0, len(blob), 24):
        lines.append("  " + ",".join(str(b) for b in blob[i:i + 24]) + ",")
    lines.append("};")
    lines.append(f"const unsigned int {name}_len = {len(blob)};")
    return "\n".join(lines) + "\n"


def from_tsv(path: pathlib.Path):
    chars, phrases = {}, []
    for line in path.read_text(encoding="utf-8").splitlines():
        if not line.strip():
            continue
        text, reading, freq = line.split("\t")
        syls = [parse_syllable(s) for s in reading.split()]
        assert None not in syls and len(syls) == len(text), line
        if len(text) == 1:
            chars[(text, syls[0])] = int(freq)
        else:
            phrases.append((text, syls, int(freq)))
    return chars, phrases


def from_mcbopomofo(data: pathlib.Path, charset: set):
    occ = {}
    for line in (data / "phrase.occ").read_text(encoding="utf-8").splitlines():
        parts = line.split()
        if len(parts) >= 2 and parts[-1].isdigit():
            occ[" ".join(parts[:-1])] = int(parts[-1])
    chars = {}
    for line in (data / "BPMFBase.txt").read_text(encoding="utf-8").splitlines():
        parts = line.split()
        if len(parts) < 5 or len(parts[0]) != 1 or not parts[4].startswith("big5"):
            continue
        ch, s = parts[0], parse_syllable(parts[1])
        if s is None or ch not in charset or not (0x3400 <= ord(ch) <= 0x9FFF):
            continue
        chars[(ch, s)] = max(chars.get((ch, s), 0), occ.get(ch, 0))
    phrases = []
    for line in (data / "BPMFMappings.txt").read_text(encoding="utf-8").splitlines():
        parts = line.split()
        if len(parts) < 3:
            continue
        text, readings = parts[0], parts[1:]
        if not 2 <= len(text) <= 4 or len(readings) != len(text) or any(c not in charset for c in text):
            continue
        syls = [parse_syllable(r) for r in readings]
        if None in syls:
            continue
        phrases.append((text, syls, occ.get(text, 0)))
    phrases.sort(key=lambda p: -p[2])
    return chars, phrases[:MAX_PHRASES]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--tsv")
    ap.add_argument("--header")
    ap.add_argument("--mcbopomofo")
    a = ap.parse_args()
    if a.tsv:
        chars, phrases = from_tsv(pathlib.Path(a.tsv))
        blob = build(chars, phrases)
        out = pathlib.Path(a.header)
        out.write_text("// Generated by tools/build_dict.py from " + pathlib.Path(a.tsv).name +
                       " - do not edit.\n#pragma once\n" + c_array("mini_dict_blob", blob).replace(
                           "const unsigned", "static const unsigned"), encoding="utf-8")
        print(f"{out}: {len(blob)} bytes")
        return
    charset = set((ROOT / "assets" / "charset.txt").read_text(encoding="utf-8").split("\n"))
    chars, phrases = from_mcbopomofo(pathlib.Path(a.mcbopomofo), charset)
    blob = build(chars, phrases)
    out_dir = ROOT / "lib" / "zhuyin_data" / "src"
    out_dir.mkdir(parents=True, exist_ok=True)
    (out_dir / "zhuyin_dict.c").write_text(
        "// Generated by tools/build_dict.py from McBopomofo data (MIT, see assets/LICENSES.md) - do not edit.\n"
        + c_array("zhuyin_dict_blob", blob), encoding="utf-8")
    (out_dir / "zhuyin_dict.h").write_text(
        "#pragma once\n#ifdef __cplusplus\nextern \"C\" {\n#endif\n"
        "extern const unsigned char zhuyin_dict_blob[];\nextern const unsigned int zhuyin_dict_blob_len;\n"
        "#ifdef __cplusplus\n}\n#endif\n", encoding="utf-8")
    lens = {n: sum(1 for p in phrases if len(p[0]) == n) for n in (2, 3, 4)}
    print(f"chars={len(chars)} phrases={len(phrases)} {lens} blob={len(blob)} bytes")


if __name__ == "__main__":
    main()
