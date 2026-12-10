#!/usr/bin/env python3
"""Aplica (ou desfaz) a tradução em inglês do Mario Kart Arcade GP DX 1.18 no Linux.

Usa os arquivos do MKDX-English-Mod (Harmmmm, files-1.18/files.csv), que é o mesmo que o
patcher .exe oficial faz: grava cada textura no offset indicado dentro dos .pac e substitui
os textos .txbn e alguns modelos. Além disso:
  * guarda os bytes originais em uma pasta de backup, para poder voltar ao japonês;
  * ajusta a grafia para inglês americano (EUA) nos textos.

uso:  mkdx_english.py apply  --game PASTA_DO_JOGO --mod PASTA/files-1.18 --backup PASTA_BACKUP
      mkdx_english.py revert --game PASTA_DO_JOGO --backup PASTA_BACKUP
      mkdx_english.py status --game PASTA_DO_JOGO --backup PASTA_BACKUP
"""
import argparse, csv, hashlib, json, os, shutil, sys

EXE_MD5 = "d37248b8711df6a92e04acef8f59a874"   # MK_AGP3_FINAL.exe 1.18 (o mesmo que o patcher oficial aceita)

# Grafia americana (substituições com o mesmo tamanho, texto em UTF-16BE)
US_FIXES = [
    ("I travelled all around ", "I traveled all around  "),
    ("Amongst the special karts there are rare", "Among the special karts, there are rare "),
]


def resolve(root, rel):
    """Acha o arquivo ignorando maiúsculas/minúsculas (o jogo foi feito para Windows)."""
    cur = root
    for part in rel.replace("\\", "/").split("/"):
        if not part:
            continue
        cand = os.path.join(cur, part)
        if not os.path.exists(cand):
            try:
                low = {n.lower(): n for n in os.listdir(cur)}
            except FileNotFoundError:
                return os.path.join(root, rel.replace("\\", "/"))
            cand = os.path.join(cur, low.get(part.lower(), part))
        cur = cand
    return cur


def md5(path):
    h = hashlib.md5()
    with open(path, "rb") as f:
        for b in iter(lambda: f.read(1 << 20), b""):
            h.update(b)
    return h.hexdigest()


def us_english(data, name):
    if not name.lower().endswith(".txbn"):
        return data, 0
    n = 0
    for a, b in US_FIXES:
        assert len(a) == len(b)
        ea, eb = a.encode("utf-16-be"), b.encode("utf-16-be")
        if ea in data:
            data = data.replace(ea, eb); n += 1
    return data, n


def own_copy(path):
    """Never write through a link: the game folder Arcade GDX builds links most files to the player's
    own copy, and that copy must stay untouched. Turns a link (or a hard link) into a real file first."""
    if not os.path.lexists(path):
        return
    if os.path.islink(path) or os.stat(path).st_nlink > 1:
        tmp = path + ".agdx-copy"
        shutil.copyfile(path, tmp)
        os.replace(tmp, path)


def targets(mod):
    """Files of the game the translation writes into (they must be real copies in the built game)."""
    return [r[0] for r in load_rows(mod)]


def load_rows(mod):
    with open(os.path.join(mod, "files.csv"), encoding="utf-8-sig", newline="") as f:
        rows = list(csv.reader(f))[1:]
    out = []
    for r in rows:
        if len(r) < 3 or ".." in r[0] or ".." in r[1]:
            continue
        out.append((r[0], r[1], r[2]))
    return out


def apply(a):
    exe = resolve(a.game, "MK_AGP3_FINAL.exe")
    if md5(exe) != EXE_MD5:
        sys.exit("MK_AGP3_FINAL.exe is not the 1.18 build the translation supports.")
    man_path = os.path.join(a.backup, "manifest.json")
    if os.path.exists(man_path):
        print("A tradução já está aplicada (há backup em %s). Use 'revert' para voltar ao japonês." % a.backup)
        return
    rows = load_rows(a.mod)
    os.makedirs(os.path.join(a.backup, "data"), exist_ok=True)
    manifest = {"exe_md5": EXE_MD5, "entries": []}
    fixes = 0
    for i, (target, src, off) in enumerate(rows):
        tpath = resolve(a.game, target)
        spath = resolve(a.mod, src)
        if not os.path.exists(spath):
            print("faltando no mod:", src); continue
        if not os.path.exists(tpath) and off != "replace":
            print("faltando no jogo, pulando:", target); continue
        data = open(spath, "rb").read()
        data, n = us_english(data, src); fixes += n
        bfile = "%04d.bin" % i
        if off == "replace":
            existed = os.path.exists(tpath)
            own_copy(tpath)
            if existed:
                shutil.copyfile(tpath, os.path.join(a.backup, "data", bfile))
            with open(tpath, "wb") as f:
                f.write(data)
            manifest["entries"].append({"target": target, "mode": "replace", "existed": existed, "backup": bfile})
        else:
            o = int(off)
            own_copy(tpath)
            with open(tpath, "r+b") as f:
                f.seek(o); orig = f.read(len(data))
                if len(orig) != len(data):
                    print("trecho fora do arquivo, pulando:", target); continue
                open(os.path.join(a.backup, "data", bfile), "wb").write(orig)
                f.seek(o); f.write(data)
            manifest["entries"].append({"target": target, "mode": "region", "offset": o, "size": len(data), "backup": bfile})
        if (i + 1) % 50 == 0:
            print("  %d/%d" % (i + 1, len(rows)), flush=True)
        # grava o manifesto aos poucos para permitir desfazer mesmo após uma interrupção
        if (i + 1) % 25 == 0:
            json.dump(manifest, open(man_path + ".partial", "w"))
    json.dump(manifest, open(man_path, "w"), indent=1)
    if os.path.exists(man_path + ".partial"):
        os.remove(man_path + ".partial")
    print("Tradução aplicada: %d arquivos/trechos, %d ajustes de grafia americana." % (len(manifest["entries"]), fixes))


def revert(a):
    man_path = os.path.join(a.backup, "manifest.json")
    if not os.path.exists(man_path):
        man_path += ".partial"
        if not os.path.exists(man_path):
            sys.exit("Nenhum backup encontrado em %s." % a.backup)
    man = json.load(open(man_path))
    for e in reversed(man["entries"]):
        tpath = resolve(a.game, e["target"])
        b = os.path.join(a.backup, "data", e["backup"])
        own_copy(tpath)
        if e["mode"] == "replace":
            if e["existed"]:
                shutil.copyfile(b, tpath)
            elif os.path.exists(tpath):
                os.remove(tpath)
        else:
            with open(tpath, "r+b") as f:
                f.seek(e["offset"]); f.write(open(b, "rb").read())
    shutil.rmtree(a.backup)
    print("Jogo restaurado para o japonês original.")


def status(a):
    applied = os.path.exists(os.path.join(a.backup, "manifest.json"))
    print("inglês" if applied else "japonês")


def main(argv=None):
    p = argparse.ArgumentParser(prog="agdx english")
    p.add_argument("cmd", choices=["apply", "revert", "status"])
    p.add_argument("--game", required=True)
    p.add_argument("--mod")
    p.add_argument("--backup", required=True)
    a = p.parse_args(argv)
    if a.cmd == "apply":
        if not a.mod: sys.exit("--mod é obrigatório para apply")
        apply(a)
    elif a.cmd == "revert":
        revert(a)
    else:
        status(a)

