"""Maakt het schone pakket voor GitHub. Start: python package.py

Alleen wat hieronder staat gaat mee. Daarna wordt alles nog eens nagekeken:
geen spelschijf, geen BIOS van Sony, geen geheugenkaarten, geen HD-texturen,
geen modellen of geluiden uit het spel en geen persoonlijke instellingen.
"""
import hashlib, json, os, re, shutil, subprocess, sys, zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent
NAAM = "BattleChaseRemaster"
BUILD, ENGINE, UI = ROOT / "build/release", ROOT / "psxrecomp", ROOT / "recomp-ui"
EXE = "battlechase.exe"
GAME_ID = "SLES-00766"
TITEL = "Mega Man: Battle & Chase Remaster"


def stop(tekst):
    print("\nMISLUKT: " + tekst)
    sys.exit(1)


def kopie(bron, doel):
    if not bron.is_file():
        stop("dit bestand ontbreekt: %s" % bron)
    doel.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(bron, doel)


def som(pad):
    h = hashlib.sha256()
    with open(pad, "rb") as f:
        for blok in iter(lambda: f.read(1 << 20), b""):
            h.update(blok)
    return h.hexdigest()


def game_toml():
    """De instellingen waarmee een nieuwe speler begint."""
    t = (ROOT / "game.toml").read_text(encoding="utf-8")
    def zet(t, oud, nieuw):
        if t.count(oud) != 1:
            stop("game.toml ziet er anders uit dan verwacht bij: " + oud)
        return t.replace(oud, nieuw)
    t = zet(t, 'name = "battlechase"\n', 'name = "%s"\n' % TITEL)
    t = zet(t, 'window_title = "battlechase Recompiled"', 'window_title = "%s"' % TITEL)
    return zet(t, 'renderer = "opengl"\naspect_ratio = "4:3"\n', '''renderer = "opengl"
aspect_ratio = "4:3"
vsync = "on"
render_thread = true
internal_resolution = "4x"
texture_filtering = "xbr"
texture_lod = "mipmap"
anisotropic_filtering = 16
dithering = "fine"
antialiasing = true
fmv_filter = "bicubic"
fmv_chroma_smoothing = true
geometry_correction = true
perspective_texturing = true

[audio]
spu_hq = true
''')


def vul(stage):
    kopie(BUILD / EXE, stage / EXE)
    for naam in ("psx_game_version.txt", "battlechase.execution.json",
                 "bios/openbios.bin", "bios/OpenBIOS.LICENSE"):
        kopie(BUILD / naam, stage / naam)
    kopie(ROOT / "recomplauncher.json", stage / "recomplauncher.json")
    (stage / "game.toml").write_text(game_toml(), encoding="utf-8", newline="\n")
    shutil.copytree(BUILD / "assets", stage / "assets")
    for sub in ("fonts", "img"):
        n = UI / "assets/common" / sub / "NOTICE.md"
        if n.is_file():
            kopie(n, stage / "assets" / sub / "NOTICE.md")

    for pad in sorted((ROOT / "data/shaders").glob("aaa*")):
        if pad.suffix in (".pfx", ".glsl"):
            kopie(pad, stage / "shaders" / pad.name)
    for naam in ("setup.bcr", "upscale.net", "cool_stuff.png", "maker_logo.png", "maker_logo_small.png", "look_remaster.jpg", "look_ps1.jpg"):
        kopie(ROOT / "data/studio" / naam, stage / "studio" / naam)

    # Mods: precies de lijst die bij dit spelbestand hoort.
    ids = [r.strip() for r in (BUILD / "psx_mod_catalog_psx-runtime.txt").read_text(encoding="utf-8").splitlines()]
    for mod in (i for i in ids if i and not i.startswith("#")):
        bron = BUILD / "mods/bundled" / mod
        if not bron.is_dir():
            stop("mod ontbreekt: " + mod)
        shutil.copytree(bron, stage / "mods/bundled" / mod)
    if subprocess.run([sys.executable, str(ENGINE / "tools/mod_channel_filter.py"), str(stage / "mods/bundled")]).returncode:
        stop("de mods konden niet worden nagekeken")

    # Omgezette spelcode: alleen de versie die dit spelbestand ook echt gebruikt.
    smaak = (BUILD / "psxrecomp_overlay_flavor-psx-runtime.txt").read_text().strip()
    basis = BUILD / "cache" / GAME_ID / "gcc/win-x64"
    mappen = [m for m in basis.glob("cg*_f" + smaak) if m.is_dir()]
    if len(mappen) != 1:
        stop("verwachtte 1 map met omgezette spelcode, vond er %d" % len(mappen))
    aantal = 0
    for dll in sorted(mappen[0].rglob("*.dll")):
        if dll.name.startswith("."):
            continue
        for pad in (dll, dll.with_suffix(".ranges")):
            kopie(pad, stage / pad.relative_to(BUILD))
        aantal += 1
    if not aantal:
        stop("geen omgezette spelcode gevonden")
    print("  %d delen omgezette spelcode" % aantal)

    lic = stage / "licenses"
    for map_ in (ENGINE / "runtime/licenses", ENGINE / "tools/release/licenses/static",
                 ENGINE / "tools/release/licenses/assets", ENGINE / "tools/release/licenses/fonts"):
        for pad in sorted(map_.iterdir()):
            if pad.is_file() and pad.suffix != ".json" and not pad.name.startswith("."):
                kopie(pad, lic / pad.name)
    for naam in ("LICENSE", "PERMISSIONS.md", "THIRD_PARTY_ATTRIBUTION.md"):
        kopie(ENGINE / naam, lic / ("psxrecomp-" + naam))
    kopie(UI / "LICENSE", lic / "recomp-ui-LICENSE")
    versie = (ROOT / "VERSION").read_text().strip()
    if (BUILD / "psx_game_version.txt").read_text().strip() != versie:
        stop("het spel is nog versie %s. Bouw het eerst opnieuw."
             % (BUILD / "psx_game_version.txt").read_text().strip())
    tekst = (ROOT / "packaging/START_HERE.txt").read_text(encoding="utf-8")
    (stage / "START_HERE.txt").write_text(tekst.replace("@VERSION@", versie), encoding="utf-8", newline="\r\n")
    return versie


VERBODEN = {".cue", ".iso", ".img", ".chd", ".ccd", ".sub", ".mds", ".mdf", ".pbp", ".ecm", ".mcd", ".mcr",
            ".srm", ".gme", ".rom", ".ram", ".bcs", ".bct", ".bcn", ".c", ".cpp", ".cc", ".h", ".log", ".webp", ".csv"}
PERSOONLIJK = {"settings.toml", "disc.cfg", "bios.cfg", "state.toml", "input.ini", "keybinds.ini", "debug_menu.ini",
               "launcher-window.ini", "overlay_captures.json", "diagnostics-location.txt", "psx_last_run_report.json"}


def controle(stage):
    gebruiker = [os.environ.get("USERNAME", ""), os.environ.get("USER", "")]
    namen = [("\\users\\%s\\" % g.lower()) for g in gebruiker if g] + [("/users/%s/" % g.lower()) for g in gebruiker if g]
    for pad in sorted(p for p in stage.rglob("*") if p.is_file()):
        rel = pad.relative_to(stage).as_posix()
        if pad.suffix.lower() in VERBODEN or pad.name.lower() in PERSOONLIJK:
            stop("dit mag niet mee: " + rel)
        if pad.suffix.lower() == ".bin" and rel != "bios/openbios.bin":
            stop("dit mag niet mee: " + rel)
        if rel.startswith(("saves/", "fotos/", "generated/", "mods/texture-packs/", "disc/")):
            stop("dit mag niet mee: " + rel)
        data = pad.read_bytes()
        if data[1:6] == b"CD001" or data[:8] == b"PS-X EXE" or data[:2] == b"MC" and len(data) == 131072:
            stop("dit lijkt op een spelbestand: " + rel)
        laag = data.lower()
        for n in namen:
            if n.encode() in laag or n.encode("utf-16-le") in laag:
                stop("jouw Windows-naam staat in: " + rel)
    if (stage / "bios/openbios.bin").stat().st_size != 524288:
        stop("OpenBIOS klopt niet")


def launcher(stage):
    """recomplauncher.json: elk programma en bestand dat erin staat moet ook echt kloppen."""
    pad = stage / "recomplauncher.json"
    try:
        p = json.loads(pad.read_text(encoding="utf-8"))
    except ValueError as fout:
        stop("recomplauncher.json klopt niet: %s" % fout)
    if p.get("format") != 1 or p.get("repo") != "MrBrentSke/BattleChaseRemaster":
        stop("recomplauncher.json: format of repo klopt niet")
    for deel in ("start", "prepare"):
        for prog in p[deel]["program"]:
            if not (stage / prog).is_file():
                stop("recomplauncher.json noemt %s, maar dat zit niet in het pakket" % prog)
    # Wat het spel zelf schrijft mag niet in de zip zitten: een update zou het overschrijven.
    eigen = list(p.get("saves", [])) + list(p["prepare"].get("done", []))
    eigen += [f["path"] for c in p.get("config", []) for f in c["file"]]
    for plek in eigen:
        if not plek.startswith("{install}/") or ".." in plek:
            stop("recomplauncher.json: pad buiten de spelmap: " + plek)
        if (stage / plek[len("{install}/"):]).exists():
            stop("dit zou een update overschrijven: " + plek)


def main():
    uit = ROOT / "dist"
    stage = uit / NAAM
    if stage.exists():
        shutil.rmtree(stage)
    stage.mkdir(parents=True)
    print("[1/4] Bestanden verzamelen...")
    versie = vul(stage)
    print("[2/4] Nakijken...")
    controle(stage)
    launcher(stage)
    print("[3/4] Inpakken...")
    zipnaam = uit / ("%s-v%s-windows-x64.zip" % (NAAM, versie))
    alles = sorted(p for p in stage.rglob("*") if p.is_file())
    with zipfile.ZipFile(zipnaam, "w", zipfile.ZIP_DEFLATED, compresslevel=6) as z:
        for pad in alles:
            z.write(pad, NAAM + "/" + pad.relative_to(stage).as_posix())
    with zipfile.ZipFile(zipnaam) as z:
        if z.testzip() or len(z.namelist()) != len(alles):
            stop("de zip is beschadigd")
    (uit / (zipnaam.name + ".sha256")).write_text("%s  %s\n" % (som(zipnaam), zipnaam.name), newline="\n")

    # Proefmap: uitgepakt uit de zip zelf, dus precies wat een speler krijgt.
    print("[4/4] Proefmap klaarzetten...")
    proef = uit / "PROEF"
    bewaard = None
    if (proef / NAAM / "studio/setup.ok").is_file():                        # HD-werk van 15 minuten niet weggooien
        bewaard = uit / "PROEF-oud"
        if bewaard.exists():
            shutil.rmtree(bewaard)
        proef.rename(bewaard)
    elif proef.exists():
        shutil.rmtree(proef)
    with zipfile.ZipFile(zipnaam) as z:
        z.extractall(proef)
    if bewaard:
        print("  De vorige proefmap staat nog in " + str(bewaard))
    lijst = "\n".join("%10d  %s" % (p.stat().st_size, p.relative_to(stage).as_posix()) for p in alles)
    (uit / "inhoud.txt").write_text(lijst + "\n", encoding="utf-8")
    print("\nKLAAR. %d bestanden, zip van %.0f MB:" % (len(alles), zipnaam.stat().st_size / 1e6))
    print("  " + str(zipnaam))
    print("Testen als nieuwe speler:\n  " + str(proef / NAAM / EXE))


if __name__ == "__main__":
    try:
        main()
    except OSError as fout:
        stop(str(fout))
