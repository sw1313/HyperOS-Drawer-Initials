"""Generate the fallback initials table from Unicode 17.0 kMandarin readings."""
import hashlib
import sys
import unicodedata
import zipfile
from pathlib import Path

archive = Path(sys.argv[1])
if hashlib.sha256(archive.read_bytes()).hexdigest() != "f7a48b2b545acfaa77b2d607ae28747404ce02baefee16396c5d2d7a8ef34b5e":
    raise SystemExit("Expected https://www.unicode.org/Public/17.0.0/ucd/Unihan.zip")
with zipfile.ZipFile(archive) as data:
    lines = data.read("Unihan_Readings.txt").decode().splitlines()
initials = bytearray()
for line in lines:
    if "\tkMandarin\t" not in line:
        continue
    code, _, reading = line.split("\t")
    offset = int(code[2:], 16) - 0x3400
    letter = unicodedata.normalize("NFD", reading)[0].lower()
    if offset < 0 or not "a" <= letter <= "z":
        continue
    if offset >= len(initials):
        initials.extend(bytes(offset + 1 - len(initials)))
    initials[offset] = ord(letter)
(Path(__file__).resolve().parents[1] / "app/src/main/cpp/initials.bin").write_bytes(initials)
