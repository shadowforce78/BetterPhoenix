"""Transforme src/core/prelude.js en src/core/prelude.inc. A relancer apres chaque modification de prelude.js."""
import pathlib
d = pathlib.Path(__file__).resolve().parent.parent / "src" / "core"
s = (d / "prelude.js").read_bytes().replace(b"\r\n", b"\n")
rows = [",".join(str(b) for b in s[i:i + 32]) for i in range(0, len(s), 32)]
(d / "prelude.inc").write_text("// genere par tools/embed.py\nstatic const unsigned char kPreludeBytes[] = {\n" + ",\n".join(rows) + ",0};\n")
