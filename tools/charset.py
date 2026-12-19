"""Build the font character set: assets/charset.txt (one character per line).

Covers ASCII/Latin, punctuation, Bopomofo + tone marks, kana, the whole CJK Unified
Ideographs block (traditional + simplified + Japanese kanji) and full-width forms.
No Hangul (user decision 2026-12-19).
Run: python -I tools/charset.py
"""
import pathlib

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / "assets" / "charset.txt"
RANGES = [
    (0x20, 0x7E),      # ASCII
    (0xA0, 0xFF),      # Latin-1
    (0x100, 0x17F),    # Latin Extended-A
    (0x2000, 0x206F),  # General punctuation
    (0x3000, 0x303F),  # CJK symbols and punctuation
    (0x3040, 0x30FF),  # Hiragana + Katakana
    (0x3100, 0x312F),  # Bopomofo
    (0x4E00, 0x9FFF),  # CJK Unified Ideographs
    (0xFF00, 0xFFEF),  # Half/full-width forms
]
TONES = [0x02C7, 0x02CA, 0x02CB, 0x02D9]  # ˇ ˊ ˋ ˙


def main() -> None:
    cps = set(TONES)
    for lo, hi in RANGES:
        cps.update(range(lo, hi + 1))
    ordered = sorted(cps)
    OUT.parent.mkdir(exist_ok=True)
    OUT.write_text("\n".join(chr(c) for c in ordered) + "\n", encoding="utf-8")
    print(f"{len(ordered)} characters -> {OUT}")


if __name__ == "__main__":
    main()
