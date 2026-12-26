#!/usr/bin/env python3
"""Offline, copy-only editor interchange for scrcpy J5. No network or ADB."""
import argparse
import base64
import ctypes as C
import json
from pathlib import Path
import struct
import sys

I32 = C.c_int32
U16 = C.c_uint16
EXT = {".j5fluxo": "J5FLW10", ".j5bloco": "J5BLCK4"}
RELATIVE = {".j5fluxo": "J5FLOW9", ".j5bloco": "J5BLCK3"}
PREVIOUS = {".j5fluxo": "J5FLOW8", ".j5bloco": "J5BLCK2"}
LEGACY = {".j5fluxo": "J5FLOW7", ".j5bloco": "J5BLCK1"}


class Box(C.LittleEndianStructure):
    _fields_ = [(n, I32) for n in ("x", "y", "w", "h")]


class Step(C.LittleEndianStructure):
    _fields_ = (
        [(n, I32) for n in ("type", "tol", "ms", "yes", "no", "mode", "act", "align")]
        + [("name", U16 * 64), ("vx", U16 * 24), ("vy", U16 * 24)]
        + [(n, Box) for n in ("roi", "tpl", "xy")]
        + [("pixels", C.c_ubyte * 65536), ("text", U16 * 160)]
        + [(n, I32) for n in ("unit", "nk", "dir")]
        + [("keys", I32 * 8), ("other", Box), ("jitter", I32)]
        + [(n, I32) for n in ("loop_first", "loop_last", "loop_count")]
        + [("loop_file", U16 * 1024), ("before_click_ms", I32),
           ("drag_flags", I32), ("observation", U16 * 512)]
        + [("tpl2", Box), ("pixels2", C.c_ubyte * 65536),
           ("tpl3", Box), ("pixels3", C.c_ubyte * 65536)]
    )


LEGACY_SIZE = Step.drag_flags.offset
SINGLE_IMAGE_SIZE = Step.tpl2.offset
assert LEGACY_SIZE == 68288 and SINGLE_IMAGE_SIZE == 69316 and C.sizeof(Step) == 200420
STRINGS = {"name", "vx", "vy", "text", "loop_file", "observation"}
BOXES = {"roi", "tpl", "tpl2", "tpl3", "xy", "other"}
PIXELS = {"pixels", "pixels2", "pixels3"}
TYPES = (
    "Imagem", "Delay", "Clique", "OCR", "Tecla", "Combinação", "Digitar",
    "Mover", "Percurso", "Rolar", "Clique atual", "Posição", "Voltar",
    "Recentes", "Loop", "Vá para", "Bloco", "Fim de bloco",
)


def extension(path):
    ext = path.suffix.lower()
    if ext not in EXT:
        raise ValueError("Use um arquivo .j5fluxo ou .j5bloco.")
    return ext


def row_to_json(row):
    d = {}
    for name, typ in Step._fields_:
        value = getattr(row, name)
        if name in STRINGS:
            text = bytes(value).decode("utf-16-le", "surrogatepass").split("\0", 1)[0]
            d[name] = text
        elif name in BOXES:
            d[name] = [getattr(value, k) for k in ("x", "y", "w", "h")]
        elif name in PIXELS:
            d[name] = base64.b64encode(bytes(value).rstrip(b"\0")).decode("ascii")
        elif name == "keys":
            d[name] = list(value)
        else:
            d[name] = value
    d["acao_legivel"] = TYPES[row.type - 1] if 1 <= row.type <= len(TYPES) else "inválida"
    return d


def integer(x):
    if type(x) is not int or not -(2**31) <= x < 2**31:
        raise ValueError(f"Inteiro de 32 bits esperado: {x!r}")
    return x


def row_from_json(d):
    row = Step()
    for name, typ in Step._fields_:
        if name not in d:
            continue
        value = d[name]
        if name in STRINGS:
            if not isinstance(value, str) or "\0" in value:
                raise ValueError(f"Texto inválido no campo {name}.")
            raw = value.encode("utf-16-le", "surrogatepass")
            if len(raw) > C.sizeof(typ) - 2:
                raise ValueError(f"Texto longo demais no campo {name}.")
            C.memmove(C.addressof(row) + getattr(Step, name).offset, raw, len(raw))
        elif name in PIXELS:
            raw = base64.b64decode(value, validate=True)
            if len(raw) > C.sizeof(typ):
                raise ValueError("Recorte grande demais.")
            C.memmove(C.addressof(row) + getattr(Step, name).offset, raw, len(raw))
        elif name in BOXES or name == "keys":
            expected = 8 if name == "keys" else 4
            if not isinstance(value, list) or len(value) != expected:
                raise ValueError(f"{name}: esperados {expected} inteiros.")
            setattr(row, name, typ(*(integer(v) for v in value)))
        else:
            setattr(row, name, integer(value))
    return row


def read_doc(path):
    ext = extension(path)
    with path.open("rb") as f:
        marker = f.read(16)
        if marker == (EXT[ext] + "\0").encode("utf-16-le"):
            size = C.sizeof(Step)
        elif marker in ((RELATIVE[ext] + "\0").encode("utf-16-le"), (PREVIOUS[ext] + "\0").encode("utf-16-le")):
            size = SINGLE_IMAGE_SIZE
        elif marker == (LEGACY[ext] + "\0").encode("utf-16-le"):
            size = LEGACY_SIZE
        else:
            raise ValueError("Formato não reconhecido. Exporte uma cópia nesta versão do scrcpy.")
        width, height, total = struct.unpack("<iii", f.read(12))
        if total < 1 or path.stat().st_size != 28 + size * total:
            raise ValueError("Arquivo truncado ou com tamanho inválido.")
        actions = [row_to_json(Step.from_buffer_copy(f.read(size).ljust(C.sizeof(Step),b"\0"))) for _ in range(total)]
    return {"schema": 1, "tipo": ext, "largura": width, "altura": height, "comandos": actions}


def rows_checked(doc, ext):
    entries = doc["comandos"]
    w, h = integer(doc["largura"]), integer(doc["altura"])
    if doc["schema"] != 1 or doc["tipo"] != ext or not 4 <= w <= 640 or not 4 <= h <= 640 or not entries:
        raise ValueError("Formato, resolução ou lista de comandos inválidos.")
    stack = []
    for i, d in enumerate(entries, 1):
        v = row_from_json(d)
        if not (1 <= v.type <= (18 if ext == ".j5bloco" else 16) and
                -1 <= v.yes <= len(entries) and -2 <= v.no <= len(entries)):
            raise ValueError(f"Comando ou destino inválido na linha {i}.")
        if v.type == 3 and v.mode == 3 and not (-4096 <= v.other.x <= 4096 and -4096 <= v.other.y <= 4096):
            raise ValueError(f"Deslocamento inválido na linha {i}.")
        if v.drag_flags not in ((0, 3) if v.type == 9 else (0,)):
            raise ValueError(f"Modo de arrasto inválido na linha {i}.")
        if v.type == 17:
            if not v.name[0] or not i < v.loop_last <= len(entries) or (stack and v.loop_last >= stack[-1]):
                raise ValueError(f"Início de bloco inválido na linha {i}.")
            stack.append(v.loop_last)
        if v.type == 18 and (not stack or stack.pop() != i):
            raise ValueError(f"Fim de bloco inválido na linha {i}.")
        if v.type == 16 and not v.loop_file[0] and (v.yes < 1 or v.yes == i):
            raise ValueError(f"Vá para sem destino válido na linha {i}.")
        yield v
    if stack:
        raise ValueError("Há um bloco sem fechamento.")


def write_doc(path, doc):
    ext = extension(path)
    # Validate before creating a copy. The scrcpy editor validates again on open.
    relative = multiple = False
    for row in rows_checked(doc, ext):
        relative |= (row.type == 3 and row.mode == 3) or (row.type == 4 and row.act == 2)
        multiple |= row.type == 1 and any(getattr(box, k) for box in (row.tpl2, row.tpl3)
                                           for k in ("x", "y", "w", "h"))
    fmt = EXT if multiple else RELATIVE if relative else PREVIOUS
    size = C.sizeof(Step) if multiple else SINGLE_IMAGE_SIZE
    with path.open("xb") as f:
        f.write((fmt[ext] + "\0").encode("utf-16-le"))
        f.write(struct.pack("<iii", doc["largura"], doc["altura"], len(doc["comandos"])))
        for row in rows_checked(doc, ext):
            f.write(bytes(row)[:size])


def safe_child(parent, name, *, must_exist=False):
    if not name or name in (".", "..") or any(c in name for c in "/\\:") or name.endswith((" ", ".")):
        raise ValueError("Informe só o nome do arquivo, sem caminho.")
    p = parent / name
    if p.is_symlink() or p.resolve().parent != parent or (must_exist and not p.is_file()):
        raise ValueError("O arquivo deve estar na pasta autorizada, sem redirecionamento.")
    return p


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--raiz", type=Path, default=Path(__file__).resolve().parent)
    ap.add_argument("--agente", choices=("C","M"), default="C")
    sub = ap.add_subparsers(dest="acao", required=True)
    for name in ("estado", "listar"):
        sub.add_parser(name)
    for name in ("exportar-json", "gerar-copia"):
        q = sub.add_parser(name)
        q.add_argument("entrada")
        q.add_argument("saida")
    args = ap.parse_args()
    root = args.raiz.resolve()
    cdir = root / "Integracao" / ("Socrates " + args.agente)
    copies = cdir / "Copias"
    drafts = cdir / "Corrigidos"
    for d in (cdir, copies, drafts):
        if not d.is_dir() or d.resolve() != d:
            raise ValueError("Ative o agente correspondente no scrcpy para inicializar as pastas locais.")
    if args.acao == "estado":
        data = json.loads(safe_child(cdir, "estado.json", must_exist=True).read_text(encoding="utf-8"))
        print(json.dumps(data, ensure_ascii=False, indent=2))
    elif args.acao == "listar":
        print(json.dumps({d.name: sorted(p.name for p in d.iterdir() if p.is_file() and not p.is_symlink())
                          for d in (copies, drafts)}, ensure_ascii=False, indent=2))
    elif args.acao == "exportar-json":
        out = safe_child(drafts, args.saida)
        if out.suffix.lower() != ".json":
            raise ValueError("A saída de edição deve terminar em .json.")
        data = read_doc(safe_child(copies, args.entrada, must_exist=True))
        with out.open("x", encoding="utf-8") as f:
            json.dump(data, f, ensure_ascii=True, indent=2)
            f.write("\n")
        print(out.name)
    else:
        source = safe_child(drafts, args.entrada, must_exist=True)
        if source.suffix.lower() != ".json":
            raise ValueError("A entrada deve ser um JSON de edição.")
        write_doc(safe_child(drafts, args.saida), json.loads(source.read_text(encoding="utf-8")))
        print(args.saida)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, KeyError, TypeError, struct.error) as exc:
        sys.exit(f"Não concluído: {exc}")
