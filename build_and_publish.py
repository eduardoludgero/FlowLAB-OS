#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Build e publicação de um app do FlowAPP Hub (FlowLAB-OS).

Sempre rode a partir da raiz do workspace:  C:\\Users\\Eduardo Ludgero\\FlowLAB OS Configs\\FlowLAB-OS

Uso:
    python build_and_publish.py build    <App> [arch]   # só compila (arch padrão: esp32p4)
    python build_and_publish.py populate <App>          # copia .app + ícones e atualiza os JSONs em hub/apps
    python build_and_publish.py publish  <App> [arch]   # build + confere símbolos + populate
    python build_and_publish.py check    <App> [arch]   # só a checagem de símbolos

Exemplo:
    python build_and_publish.py publish CelulaCarga esp32p4

O build ativa o ESP-IDF v6.1.1 (perfil da Espressif) numa sessão do PowerShell,
adiciona o g++ do host (usado pelas fontes embutidas do SDK) e chama
`python tt.py app build`. O populate lê o manifest.properties e escreve em
`hub/apps/<sdk>/` os arquivos que o FlowApp Hub lê: <id>-<code>.app, os ícones
`-icon.svg`/`-icon-mono.svg`, <id>.json e list-<arch>-1.json.

Entre o build e o populate, o publish roda Scripts/check-app-symbols.py contra o
checkout do firmware (FLOWLAB_FIRMWARE_PATH, com padrão nesta máquina). Um app que
referencia símbolo não exportado compila e empacota sem erro, mas o ELF loader
recusa na hora de abrir; essa etapa barra isso antes de o catálogo ser atualizado.
"""

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile

# ── Caminhos ──────────────────────────────────────────────────────────────────
WORKSPACE = os.path.dirname(os.path.abspath(__file__))  # raiz do repo (tem FlowAPP_Hub/ e hub/)
FLOWAPP_HUB = os.path.join(WORKSPACE, "FlowAPP_Hub")
APPS = os.path.join(FLOWAPP_HUB, "Apps")
TT_PY = os.path.join(FLOWAPP_HUB, "tt.py")
HUB = os.path.join(WORKSPACE, "hub")
SYMBOL_CHECK = os.path.join(FLOWAPP_HUB, "Scripts", "check-app-symbols.py")
LOCAL_ENV = os.path.join(FLOWAPP_HUB, "env.local.cmd")

DEFAULT_ARCH = "esp32p4"


# ── Configuracao da maquina ───────────────────────────────────────────────────
def load_local_env(path=LOCAL_ENV):
    """Aplica as variaveis de env.local.cmd (nao versionado) no processo.

    O arquivo usa a sintaxe do cmd — `set "NOME=VALOR"` — para que build.cmd, build.ps1 e
    este script compartilhem a mesma configuracao de maquina. Devolve True quando leu algo.
    """
    if not os.path.isfile(path):
        print(f"[env] {os.path.basename(path)} nao encontrado; usando os padroes desta maquina.")
        return False
    pattern = re.compile(r'^\s*set\s+"([^=]+)=(.*)"\s*$', re.IGNORECASE)
    found = False
    with open(path, encoding="utf-8", errors="replace") as file:
        for line in file:
            match = pattern.match(line)
            if match:
                os.environ[match.group(1).strip()] = match.group(2)
                found = True
    return found


load_local_env()

# Checkout do firmware (FlowLAB-OS). Usado so para conferir se o app referencia algum simbolo que
# o firmware nao exporta — um app assim compila, empacota e "publica", mas o ELF loader recusa em
# tempo de execucao ("Can't find <symbol>").
FIRMWARE = os.environ.get("FLOWLAB_FIRMWARE_PATH", r"C:\Users\Eduardo Ludgero\FlowLAB OS\Tactility")

# ESP-IDF 6.1.x (o SDK 0.8.0-dev exige a serie 6.1.x; 6.0.3/5.5 nao funcionam).
IDF_PROFILE = os.environ.get(
    "IDF_PROFILE", r"C:\Espressif\tools\Microsoft.v6.1.1.PowerShell_profile.ps1")
# g++ do host, necessario para a ferramenta de fontes do SDK no Windows.
# (MinGW em caminho sem espacos: o linker do MinGW corta o caminho no primeiro
# espaco e falha com "file format not recognized".)
GCC_BIN = os.environ.get("GCC_BIN", os.environ.get("HOST_GCC_BIN", r"C:\Users\Public\mingw64\bin"))


# ── Utilidades ────────────────────────────────────────────────────────────────
def read_properties(path):
    """Lê um .properties simples (manifest) para um dict, sem usar configparser."""
    props = {}
    with open(path, encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            if not line or line.startswith("#"):
                continue
            key, sep, value = line.partition("=")
            if sep:
                props[key.strip()] = value.strip()
    return props


def manifest_of(app):
    path = os.path.join(APPS, app, "manifest.properties")
    if not os.path.isfile(path):
        print(f"[erro] manifest não encontrado: {path}", file=sys.stderr)
        return None
    return read_properties(path)


# Bloco que fixa a revisão do chip no sdkconfig de app. A placa P4 "eco2" (rev < 3)
# NÃO decodifica bitmanip (Zba); sem isto o IDF 6.1 assume rev >= 3.01 e compila com
# -march=rv32imafcb_... (bitmanip), que trava o app com "Illegal instruction" no boot.
ISA_FIX_BLOCK = (
    "\n"
    "# Chip revision: P4 'eco2' (rev < 3) does NOT decode bitmanip (Zba).\n"
    "# Fix the revision so the app is compiled without -march=rv32imafcb_... .\n"
    "CONFIG_ESP32P4_SELECTS_REV_LESS_V3=y\n"
    "# CONFIG_ESP32P4_REV_MIN_0 is not set\n"
    "# CONFIG_ESP32P4_REV_MIN_1 is not set\n"
    "CONFIG_ESP32P4_REV_MIN_100=y\n"
    "CONFIG_ESP32P4_REV_MIN_FULL=100\n"
    "CONFIG_ESP_REV_MIN_FULL=100\n"
)


def ensure_isa_fix(app):
    """Garante que o SDK compile o app SEM bitmanip (placa P4 eco2, rev < 3).

    Edita ~/.flowlab/sdk/<sdk>/platform-<platform>/FlowLABSDK/sdkconfig.app.<platform>
    (o `tt app build` copia esse arquivo para o sdkconfig do app a cada build, então
    editar o sdkconfig do app não adianta). Sobrevive a `tt update-sdk`, que reinstala
    a SDK e apaga o patch.
    """
    manifest = manifest_of(app)
    if manifest is None:
        return
    sdk = manifest.get("target.sdk", "0.8.0-dev")
    platforms = [p.strip() for p in manifest.get("target.platforms", "esp32p4").split(",") if p.strip()]
    for platform in platforms:
        sdkconfig = os.path.join(
            os.path.expanduser("~"), ".flowlab", "sdk", sdk,
            f"platform-{platform}", "FlowLABSDK", f"sdkconfig.app.{platform}",
        )
        if not os.path.isfile(sdkconfig):
            print(f"[isa] SDK ainda não baixada ({sdkconfig}); rode o build uma vez e depois de novo para aplicar o fix.")
            continue
        with open(sdkconfig, encoding="utf-8") as f:
            content = f.read()
        if "CONFIG_ESP32P4_SELECTS_REV_LESS_V3=y" in content:
            print(f"[isa] ok: revisão < 3 já fixada em {sdkconfig}")
            continue
        with open(sdkconfig, "a", encoding="utf-8") as f:
            f.write(ISA_FIX_BLOCK)
        print(f"[isa] fix aplicado (rev < 3) em: {sdkconfig}")


# ── Build ─────────────────────────────────────────────────────────────────────
def build(app, arch=DEFAULT_ARCH):
    """Compila o app. Retorna o código de saída (0 = sucesso)."""
    app_path = os.path.join(APPS, app)
    if not os.path.isdir(app_path):
        print(f"[build] app não encontrado: {app_path}", file=sys.stderr)
        return 1
    if not os.path.isfile(IDF_PROFILE):
        print(f"[build] perfil do ESP-IDF não encontrado: {IDF_PROFILE}", file=sys.stderr)
        return 1

    # Placa P4 eco2 (rev < 3): garante que o app compile sem bitmanip.
    ensure_isa_fix(app)

    # Mesma receita do EXECUTION_LOG.md: ativar o IDF, pôr o g++ host no PATH e
    # chamar o tt.py (que baixa/prepara o SDK 0.8.0-dev na 1ª execução).
    ps = (
        f'. "{IDF_PROFILE}"; '
        f'if (Test-Path "{GCC_BIN}") {{ $env:Path = "{GCC_BIN};$env:Path" }}; '
        f'$env:IDF_TARGET = "{arch}"; '
        f'python "{TT_PY}" app build --path "{app_path}" -a {arch}; '
        f'exit $LASTEXITCODE'
    )
    print(f"[build] {app} -> {arch} (a 1ª execução baixa o SDK; pode demorar)...")
    print(f"[build] rodando: python tt.py app build --path {app_path} -a {arch}")
    return subprocess.call(
        ["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-Command", ps]
    )


# ── Populate (catálogo do hub) ────────────────────────────────────────────────
def sdk_folder(target_sdk):
    """O FlowAPP Publisher remove o sufixo -dev do target.sdk (ex.: 0.8.0-dev -> 0.8.0)."""
    return target_sdk[:-len("-dev")] if target_sdk.endswith("-dev") else target_sdk


def update_list(hub_apps, arch, app_id, name, code, short):
    """Atualiza (ou cria) list-<arch>-1.json com a entrada do app."""
    list_file = os.path.join(hub_apps, f"list-{arch}-1.json")
    data = {"page": 1, "pageCount": 1, "appCount": 0, "apps": []}
    if os.path.isfile(list_file):
        with open(list_file, encoding="utf-8") as f:
            try:
                data = json.load(f)
            except json.JSONDecodeError:
                print(f"[populate] {list_file} inválido; recriando.", file=sys.stderr)

    apps = data.setdefault("apps", [])
    for entry in apps:
        if entry.get("id") == app_id:
            entry["version"] = code
            entry["name"] = name
            entry["description"] = short
            break
    else:
        apps.append({"id": app_id, "name": name, "version": code, "description": short})

    data["appCount"] = len(apps)
    data["pageCount"] = max(1, data.get("pageCount", 1))
    data["page"] = 1
    with open(list_file, "w", encoding="utf-8") as f:
        json.dump(data, f, indent=2, ensure_ascii=False)
        f.write("\n")
    print(f"[populate] atualizado: {list_file}")


def populate(app):
    """Copia o pacote/ícones e escreve os JSONs do hub/apps/<sdk>/."""
    manifest = manifest_of(app)
    if manifest is None:
        return 1

    app_id = manifest["id"]
    code = int(manifest["version.code"])
    name = manifest["name"]
    short = manifest.get("description.short", "")
    desc = manifest.get("description", "")
    target_sdk = manifest.get("target.sdk", "0.8.0-dev")
    platforms = [p.strip() for p in manifest.get("target.platforms", DEFAULT_ARCH).split(",") if p.strip()]

    hub_apps = os.path.join(HUB, "apps", sdk_folder(target_sdk))
    app_dir = os.path.join(APPS, app)
    pkg_src = os.path.join(app_dir, "build", f"{app_id}.app")
    icon_src = os.path.join(app_dir, "icon.svg")
    mono_src = os.path.join(app_dir, "icon_mono.svg")

    if not os.path.isfile(pkg_src):
        print(f"[populate] pacote não encontrado: {pkg_src}", file=sys.stderr)
        print("[populate] rode `build` antes.", file=sys.stderr)
        return 1

    os.makedirs(hub_apps, exist_ok=True)

    # 1) pacote
    shutil.copy(pkg_src, os.path.join(hub_apps, f"{app_id}-{code}.app"))
    print(f"[populate] copiado: {app_id}-{code}.app")

    # 2) ícones
    if os.path.isfile(icon_src):
        shutil.copy(icon_src, os.path.join(hub_apps, f"{app_id}-{code}-icon.svg"))
    if os.path.isfile(mono_src):
        shutil.copy(mono_src, os.path.join(hub_apps, f"{app_id}-{code}-icon-mono.svg"))

    # 3) <id>.json (bate com o manifest de dentro do pacote)
    app_json = {
        "appId": app_id,
        "appVersionName": manifest.get("version.name", ""),
        "appVersionCode": code,
        "appName": name,
        "appDescription": desc,
        "shortDescription": short,
        "targetSdk": target_sdk,
        "targetPlatforms": platforms,
        "requiresDeviceId": [],
        "requiresRam": 0,
        "file": f"{app_id}-{code}.app",
    }
    with open(os.path.join(hub_apps, f"{app_id}.json"), "w", encoding="utf-8") as f:
        json.dump(app_json, f, indent=2, ensure_ascii=False)
        f.write("\n")
    print(f"[populate] escrito: {app_id}.json")

    # 4) lista por arquitetura
    for arch in platforms:
        update_list(hub_apps, arch, app_id, name, code, short)

    print(f"[populate] concluído em: {hub_apps}")
    print("[populate] agora: `git add hub/apps FlowAPP_Hub/Apps/<App>/manifest.properties` e commitar.")
    return 0


# ── Checagem de símbolos exportados ──────────────────────────────────────────
def find_app_elf(app, arch):
    """Caminho do ELF do app recém-compilado, ou None."""
    build_dir = os.path.join(APPS, app, "build", f"cmake-build-{arch}")
    if not os.path.isdir(build_dir):
        return None
    for name in sorted(os.listdir(build_dir)):
        if name.endswith(".app.elf"):
            return os.path.join(build_dir, name)
    return None


def check_symbols(app, arch=DEFAULT_ARCH):
    """Confere os símbolos que o app pede contra a tabela de exportação do firmware.

    Um app que referencia símbolo não exportado compila, empacota e publica sem erro nenhum, mas
    o ELF loader recusa na hora de abrir ("Can't find <symbol>"). Por isso a checagem vem antes do
    populate: devolve False quando falta símbolo e o catálogo não é atualizado.

    Devolve True também quando a checagem não pode rodar (firmware ausente, ELF ausente): nesse
    caso avisa e segue, para não travar quem publica de outra máquina.
    """
    if not os.path.isdir(FIRMWARE):
        print(f"[symbols] firmware não encontrado em {FIRMWARE}; pulando a checagem.")
        return True
    if not os.path.isfile(SYMBOL_CHECK):
        print(f"[symbols] {SYMBOL_CHECK} não encontrado; pulando a checagem.")
        return True
    elf = find_app_elf(app, arch)
    if elf is None:
        print("[symbols] ELF do app não encontrado; pulando a checagem.")
        return True

    # Saída em arquivo (não em pipe) para o script funcionar de qualquer terminal.
    report = os.path.join(tempfile.gettempdir(), f"flowlab-symbols-{app}.txt")
    with open(report, "w", encoding="utf-8") as out:
        subprocess.call(
            [sys.executable, SYMBOL_CHECK, elf, "--sdk", FIRMWARE],
            stdout=out, stderr=subprocess.STDOUT,
        )
    with open(report, encoding="utf-8", errors="replace") as f:
        text = f.read()

    match = re.search(r"Missing\s*:\s*(\d+)", text)
    if match is None:
        print(f"[symbols] não consegui ler o relatório ({report}); seguindo.")
        return True

    missing = int(match.group(1))
    if missing == 0:
        print("[symbols] ok: nenhum símbolo faltando")
        return True

    print(f"[symbols] {missing} símbolo(s) faltando — o app não carrega no aparelho:", file=sys.stderr)
    for line in text.splitlines():
        stripped = line.strip()
        if stripped.startswith("lv_") or stripped.startswith("tt_"):
            print("  " + stripped, file=sys.stderr)
    print(f"[symbols] relatório completo: {report}", file=sys.stderr)
    return False


def publish(app, arch=DEFAULT_ARCH):
    rc = build(app, arch)
    if rc != 0:
        print("[publish] build falhou; catálogo não foi atualizado.", file=sys.stderr)
        return rc
    if not check_symbols(app, arch):
        print("[publish] símbolos faltando; catálogo não foi atualizado.", file=sys.stderr)
        return 1
    return populate(app)


# ── CLI ───────────────────────────────────────────────────────────────────────
def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest="cmd", required=True)

    b = sub.add_parser("build", help="só compila")
    b.add_argument("app")
    b.add_argument("arch", nargs="?", default=DEFAULT_ARCH)

    p = sub.add_parser("populate", help="copia para hub/apps e atualiza os JSONs")
    p.add_argument("app")

    pb = sub.add_parser("publish", help="build + populate")
    pb.add_argument("app")
    pb.add_argument("arch", nargs="?", default=DEFAULT_ARCH)

    c = sub.add_parser("check", help="confere os símbolos que o app pede contra o firmware")
    c.add_argument("app")
    c.add_argument("arch", nargs="?", default=DEFAULT_ARCH)

    args = parser.parse_args()
    if args.cmd == "build":
        rc = build(args.app, args.arch)
    elif args.cmd == "populate":
        rc = populate(args.app)
    elif args.cmd == "publish":
        rc = publish(args.app, args.arch)
    elif args.cmd == "check":
        rc = 0 if check_symbols(args.app, args.arch) else 1
    else:
        parser.print_help()
        return 2
    sys.exit(rc or 0)


if __name__ == "__main__":
    main()
