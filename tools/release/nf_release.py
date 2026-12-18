#!/usr/bin/env python3
"""n-f.pro release tool: checks the catalog, packages plugins and writes the signed launcher manifest.

Commands: keygen, check, fetch, plan, package, manifest, verify. See release/README.md.
The private key is read from the NF_MANIFEST_KEY environment variable or --key-file and is never written to the repo.
"""
import argparse
import base64
import binascii
import datetime as dt
import hashlib
import json
import os
import re
import sys
import urllib.error
import urllib.request
import zipfile
from pathlib import Path

from cryptography.exceptions import InvalidSignature
from cryptography.hazmat.primitives import serialization
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey, Ed25519PublicKey

ROOT = Path(__file__).resolve().parents[2]
CATALOG = ROOT / "release" / "catalog.json"
PUBLIC_KEY = ROOT / "release" / "manifest-public-key.txt"
SCHEMA = 1
CATALOG_TAG = "catalog"
MANIFEST_NAME = "manifest.json"
PACKAGES_NAME = "packages.json"
ZIP_EPOCH = (1980, 1, 1, 0, 0, 0)

VERSION_RE = re.compile(r"(0|[1-9]\d*)\.(0|[1-9]\d*)\.(0|[1-9]\d*)")
ID_RE = re.compile(r"[a-z0-9]+")
TAG_RE = re.compile(r"release-[A-Za-z0-9._-]+")
META_FIELDS = ("id", "name", "series", "type", "category", "tags", "description", "pluginCode")


class ReleaseError(Exception):
    pass


def version_key(text):
    if not isinstance(text, str) or not VERSION_RE.fullmatch(text):
        raise ReleaseError(f"invalid version '{text}', expected x.y.z")
    return tuple(int(part) for part in text.split("."))


def sha256_file(path):
    digest = hashlib.sha256()
    with open(path, "rb") as stream:
        for chunk in iter(lambda: stream.read(1 << 20), b""):
            digest.update(chunk)
    return digest.hexdigest()


def b64(data):
    return base64.b64encode(data).decode("ascii")


def unb64(text, what):
    try:
        return base64.b64decode(text.strip(), validate=True)
    except (binascii.Error, ValueError, AttributeError) as error:
        raise ReleaseError(f"{what} is not valid Base64") from error


def write_text(path, text):
    path.parent.mkdir(parents=True, exist_ok=True)
    with open(path, "w", encoding="utf-8", newline="\n") as stream:
        stream.write(text)


def load_catalog():
    catalog = json.loads(CATALOG.read_text(encoding="utf-8"))
    if catalog.get("schema") != SCHEMA:
        raise ReleaseError("catalog: unsupported schema")
    series = {entry["id"] for entry in catalog["series"]}
    seen = set()
    for plugin in catalog["plugins"]:
        pid = plugin["id"]
        if not ID_RE.fullmatch(pid) or pid in seen:
            raise ReleaseError(f"catalog: bad or duplicate id '{pid}'")
        seen.add(pid)
        version_key(plugin["version"])
        if plugin["series"] not in series:
            raise ReleaseError(f"{pid}: unknown series '{plugin['series']}'")
        if plugin["type"] not in ("effect", "instrument"):
            raise ReleaseError(f"{pid}: unknown type '{plugin['type']}'")
    return catalog


def cmake_info(target):
    path = ROOT / "plugins" / target / "CMakeLists.txt"
    if not path.is_file():
        raise ReleaseError(f"{target}: {path} not found")
    text = path.read_text(encoding="utf-8")
    block = re.search(r"juce_add_plugin\(\s*(\w+)(.*?)\)\s*\n", text, re.S)
    if not block or block.group(1) != target:
        raise ReleaseError(f"{target}: juce_add_plugin({target} ...) not found")
    body = block.group(2)
    product = re.search(r'PRODUCT_NAME\s+"([^"]+)"', body)
    code = re.search(r"PLUGIN_CODE\s+(\S+)", body)
    version = re.search(r'VERSION\s+"([^"]+)"', body)
    if not (product and code and version):
        raise ReleaseError(f"{target}: PRODUCT_NAME, PLUGIN_CODE or VERSION missing")
    return {"product": product.group(1), "code": code.group(1), "version": version.group(1)}


def check_catalog(catalog):
    root_cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
    added = set(re.findall(r"^\s*add_subdirectory\(plugins/(\w+)\)", root_cmake, re.M))
    targets = {plugin["target"] for plugin in catalog["plugins"]}
    if added != targets:
        raise ReleaseError(f"catalog and CMake differ: {sorted(added ^ targets)}")
    for plugin in catalog["plugins"]:
        info = cmake_info(plugin["target"])
        if info["code"] != plugin["pluginCode"]:
            raise ReleaseError(f"{plugin['id']}: plugin code {plugin['pluginCode']} != CMake {info['code']}")
        if info["version"] != "${NF_VERSION_" + plugin["target"] + "}":
            raise ReleaseError(f"{plugin['id']}: CMake VERSION must be ${{NF_VERSION_{plugin['target']}}}")


def load_public_key(path):
    if not path.is_file():
        raise ReleaseError(f"public key {path} not found, run keygen first")
    raw = unb64(path.read_text(encoding="ascii"), "public key")
    if len(raw) != 32:
        raise ReleaseError("public key must be 32 bytes")
    return Ed25519PublicKey.from_public_bytes(raw), raw


def load_private_key(key_file):
    text = Path(key_file).read_text(encoding="ascii") if key_file else os.environ.get("NF_MANIFEST_KEY", "")
    if not text.strip():
        raise ReleaseError("signing key missing: set NF_MANIFEST_KEY or pass --key-file")
    raw = unb64(text, "signing key")
    if len(raw) != 32:
        raise ReleaseError("signing key must be 32 bytes")
    return Ed25519PrivateKey.from_private_bytes(raw)


def key_id(public_raw):
    return hashlib.sha256(public_raw).hexdigest()[:16]


def open_envelope(data, public_key_path):
    public_key, public_raw = load_public_key(public_key_path)
    try:
        envelope = json.loads(data)
        payload = unb64(envelope["payload"], "manifest payload")
        signature = unb64(envelope["signature"], "manifest signature")
        if envelope["schema"] != SCHEMA or envelope["keyId"] != key_id(public_raw):
            raise ReleaseError("manifest: wrong schema or signing key")
        public_key.verify(signature, payload)
        manifest = json.loads(payload)
    except InvalidSignature as error:
        raise ReleaseError("manifest signature is INVALID") from error
    except (KeyError, TypeError, ValueError) as error:
        raise ReleaseError("manifest is malformed") from error
    if manifest.get("schema") != SCHEMA or not isinstance(manifest.get("sequence"), int):
        raise ReleaseError("manifest payload is malformed")
    return manifest


def read_manifest(path, public_key_path):
    if not path or not Path(path).is_file():
        return None
    return open_envelope(Path(path).read_bytes(), public_key_path)


def pe_product_version(path):
    """Product version of a DLL, the same value the launcher uses to detect installs. None off Windows."""
    if sys.platform != "win32":
        return None
    import ctypes
    from ctypes import wintypes

    api = ctypes.WinDLL("version.dll", use_last_error=True)
    api.GetFileVersionInfoSizeW.argtypes = [wintypes.LPCWSTR, ctypes.POINTER(wintypes.DWORD)]
    api.GetFileVersionInfoSizeW.restype = wintypes.DWORD
    api.GetFileVersionInfoW.argtypes = [wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD, ctypes.c_void_p]
    api.GetFileVersionInfoW.restype = wintypes.BOOL
    api.VerQueryValueW.argtypes = [ctypes.c_void_p, wintypes.LPCWSTR, ctypes.POINTER(ctypes.c_void_p),
                                   ctypes.POINTER(wintypes.UINT)]
    api.VerQueryValueW.restype = wintypes.BOOL
    handle = wintypes.DWORD()
    size = api.GetFileVersionInfoSizeW(str(path), ctypes.byref(handle))
    if not size:
        raise ReleaseError(f"{path}: no version resource")
    buffer = ctypes.create_string_buffer(size)
    if not api.GetFileVersionInfoW(str(path), 0, size, buffer):
        raise ReleaseError(f"{path}: cannot read version resource")
    pointer, length = ctypes.c_void_p(), wintypes.UINT()
    if not api.VerQueryValueW(buffer, "\\", ctypes.byref(pointer), ctypes.byref(length)) or length.value < 52:
        raise ReleaseError(f"{path}: no fixed version info")
    fixed = ctypes.cast(pointer, ctypes.POINTER(wintypes.DWORD * 13)).contents
    high, low = fixed[4], fixed[5]  # dwProductVersionMS / LS
    return f"{high >> 16}.{high & 0xffff}.{low >> 16}"


def write_zip(bundle, destination):
    files = []
    for path in sorted(bundle.rglob("*"), key=lambda item: item.relative_to(bundle).as_posix()):
        if path.is_symlink():
            raise ReleaseError(f"{path}: symlinks are not allowed in a package")
        if path.is_file():
            files.append(path)
    if not files:
        raise ReleaseError(f"{bundle}: empty bundle")
    with zipfile.ZipFile(destination, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as archive:
        for path in files:
            name = f"{bundle.name}/{path.relative_to(bundle).as_posix()}"
            info = zipfile.ZipInfo(name, ZIP_EPOCH)
            info.compress_type = zipfile.ZIP_DEFLATED
            info.create_system = 3
            info.external_attr = 0o644 << 16
            archive.writestr(info, path.read_bytes(), compresslevel=9)


def select(catalog, ids_text):
    plugins = {plugin["id"]: plugin for plugin in catalog["plugins"]}
    ids = ids_text.replace(",", " ").split() if ids_text != "all" else list(plugins)
    unknown = [pid for pid in ids if pid not in plugins]
    if unknown:
        raise ReleaseError(f"unknown plugin ids: {unknown}")
    return [plugins[pid] for pid in ids]


def cmd_keygen(args):
    private_path = Path(args.out).resolve()
    public_path = Path(args.public_key).resolve()
    if private_path.is_relative_to(ROOT):
        raise ReleaseError("the private key must be stored outside the repository")
    for path in (private_path, public_path):
        if path.exists():
            raise ReleaseError(f"{path} already exists, refusing to replace a signing key")
    key = Ed25519PrivateKey.generate()
    private_raw = key.private_bytes(serialization.Encoding.Raw, serialization.PrivateFormat.Raw,
                                    serialization.NoEncryption())
    public_raw = key.public_key().public_bytes(serialization.Encoding.Raw, serialization.PublicFormat.Raw)
    private_path.parent.mkdir(parents=True, exist_ok=True)
    descriptor = os.open(private_path, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
    with os.fdopen(descriptor, "w", encoding="ascii") as stream:
        stream.write(b64(private_raw) + "\n")
    write_text(public_path, b64(public_raw) + "\n")
    print(f"private key: {private_path}")
    print(f"public key:  {public_path}")
    print(f"key id:      {key_id(public_raw)}")


def cmd_check(args):
    catalog = load_catalog()
    check_catalog(catalog)
    print(f"catalog ok: {len(catalog['plugins'])} plugins, {len(catalog['series'])} series")


def cmd_fetch(args):
    catalog = load_catalog()
    url = f"https://github.com/{catalog['repository']}/releases/download/{CATALOG_TAG}/{MANIFEST_NAME}"
    out = Path(args.out)
    if out.exists():
        out.unlink()
    request = urllib.request.Request(url, headers={"User-Agent": "nf-release"})
    try:
        with urllib.request.urlopen(request, timeout=30) as response:
            data = response.read()
    except urllib.error.HTTPError as error:
        if error.code == 404:
            print("no published manifest yet")
            return
        raise ReleaseError(f"cannot fetch manifest: HTTP {error.code}") from error
    except urllib.error.URLError as error:
        raise ReleaseError(f"cannot fetch manifest: {error.reason}") from error
    manifest = open_envelope(data, Path(args.public_key))
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(data)
    print(f"published manifest verified, sequence {manifest['sequence']}")


def cmd_plan(args):
    catalog = load_catalog()
    check_catalog(catalog)
    manifest = read_manifest(args.manifest, Path(args.public_key))
    published = {entry["id"]: entry["version"] for entry in manifest["plugins"]} if manifest else {}
    due = []
    for plugin in catalog["plugins"]:
        previous = published.get(plugin["id"])
        if previous and version_key(plugin["version"]) < version_key(previous):
            raise ReleaseError(f"{plugin['id']}: catalog {plugin['version']} is older than published {previous}")
        if not previous or version_key(plugin["version"]) > version_key(previous):
            due.append(plugin)
    ids = " ".join(plugin["id"] for plugin in due)
    targets = " ".join(f"{plugin['target']}_VST3" for plugin in due)
    print("due: " + (ids or "nothing"))
    output = os.environ.get("GITHUB_OUTPUT")
    if output:
        with open(output, "a", encoding="utf-8") as stream:
            stream.write(f"ids={ids}\ntargets={targets}\n")


def cmd_package(args):
    catalog = load_catalog()
    check_catalog(catalog)
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    packages = []
    for plugin in select(catalog, args.ids):
        info = cmake_info(plugin["target"])
        product = info["product"]
        bundle = (Path(args.build) / "plugins" / plugin["target"] / f"{plugin['target']}_artefacts" / args.config
                  / "VST3" / f"{product}.vst3")
        binary = bundle / "Contents" / "x86_64-win" / f"{product}.vst3"
        if not binary.is_file():
            raise ReleaseError(f"{plugin['id']}: {binary} not found, build {plugin['target']}_VST3 first")
        built = pe_product_version(binary)
        if built is not None and built != plugin["version"]:
            raise ReleaseError(f"{plugin['id']}: binary is {built}, catalog says {plugin['version']}. Rebuild it.")
        file_name = f"{plugin['id']}-{plugin['version']}-win64.zip"
        destination = out / file_name
        write_zip(bundle, destination)
        packages.append({
            "id": plugin["id"],
            "version": plugin["version"],
            "file": file_name,
            "size": destination.stat().st_size,
            "sha256": sha256_file(destination),
            "bundle": bundle.name,
            "binary": f"{bundle.name}/Contents/x86_64-win/{binary.name}",
        })
        print(f"{file_name}  {destination.stat().st_size / 1e6:.1f} MB")
    write_text(out / PACKAGES_NAME, json.dumps({"schema": SCHEMA, "packages": packages}, indent=2) + "\n")


def cmd_manifest(args):
    if not TAG_RE.fullmatch(args.release_tag):
        raise ReleaseError("release tag must look like release-2026.11.23")
    catalog = load_catalog()
    key = load_private_key(args.key_file)
    public_raw = key.public_key().public_bytes(serialization.Encoding.Raw, serialization.PublicFormat.Raw)
    _, expected = load_public_key(Path(args.public_key))
    if public_raw != expected:
        raise ReleaseError("signing key does not match the public key in the repository")
    previous = read_manifest(args.previous, Path(args.public_key))
    old = {entry["id"]: entry for entry in previous["plugins"]} if previous else {}
    dist = Path(args.dist)
    packages = {entry["id"]: entry for entry in json.loads((dist / PACKAGES_NAME).read_text(encoding="utf-8"))["packages"]}
    plugins_by_id = {plugin["id"]: plugin for plugin in catalog["plugins"]}
    unknown = set(packages) - set(plugins_by_id)
    if unknown:
        raise ReleaseError(f"packages not in catalog: {sorted(unknown)}")
    now = dt.datetime.now(dt.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
    entries = []
    for plugin in catalog["plugins"]:
        entry = {field: plugin[field] for field in META_FIELDS}
        package = packages.get(plugin["id"])
        before = old.get(plugin["id"])
        if package:
            if package["version"] != plugin["version"]:
                raise ReleaseError(f"{plugin['id']}: package {package['version']} != catalog {plugin['version']}")
            if before and version_key(package["version"]) <= version_key(before["version"]):
                raise ReleaseError(f"{plugin['id']}: {package['version']} is not newer than {before['version']}")
            path = dist / package["file"]
            if sha256_file(path) != package["sha256"] or path.stat().st_size != package["size"]:
                raise ReleaseError(f"{plugin['id']}: package does not match {PACKAGES_NAME}")
            entry.update({
                "version": package["version"],
                "notes": plugin.get("notes", ""),
                "releasedAt": now,
                "url": f"https://github.com/{catalog['repository']}/releases/download/{args.release_tag}/{package['file']}",
                "size": package["size"],
                "sha256": package["sha256"],
                "bundle": package["bundle"],
                "binary": package["binary"],
            })
        elif before:
            for field in ("version", "notes", "releasedAt", "url", "size", "sha256", "bundle", "binary"):
                entry[field] = before[field]
        else:
            continue
        entries.append(entry)
    manifest = {
        "schema": SCHEMA,
        "sequence": (previous["sequence"] + 1) if previous else 1,
        "generatedAt": now,
        "repository": catalog["repository"],
        "series": catalog["series"],
        "plugins": entries,
    }
    payload = json.dumps(manifest, ensure_ascii=False, separators=(",", ":"), sort_keys=True).encode("utf-8")
    envelope = {"schema": SCHEMA, "keyId": key_id(public_raw), "payload": b64(payload), "signature": b64(key.sign(payload))}
    write_text(Path(args.out), json.dumps(envelope, indent=2) + "\n")
    print(f"manifest sequence {manifest['sequence']}: {len(entries)} plugins, {len(packages)} updated")


def cmd_verify(args):
    manifest = read_manifest(args.manifest, Path(args.public_key))
    if manifest is None:
        raise ReleaseError(f"{args.manifest} not found")
    checked = 0
    if args.dist:
        for entry in manifest["plugins"]:
            path = Path(args.dist) / entry["url"].rsplit("/", 1)[1]
            if path.is_file():
                if sha256_file(path) != entry["sha256"] or path.stat().st_size != entry["size"]:
                    raise ReleaseError(f"{entry['id']}: package hash mismatch")
                with zipfile.ZipFile(path) as archive:
                    names = archive.namelist()
                    if entry["binary"] not in names or any(not n.startswith(entry["bundle"] + "/") or ".." in n.split("/") for n in names):
                        raise ReleaseError(f"{entry['id']}: unexpected zip layout")
                    if archive.testzip() is not None:
                        raise ReleaseError(f"{entry['id']}: corrupt zip")
                checked += 1
    print(f"manifest ok: sequence {manifest['sequence']}, {len(manifest['plugins'])} plugins, {checked} packages checked")


def build_parser():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--public-key", default=str(PUBLIC_KEY))
    commands = parser.add_subparsers(dest="command", required=True)

    keygen = commands.add_parser("keygen", help="create the Ed25519 signing key (once)")
    keygen.add_argument("--out", required=True, help="private key file, outside the repository")
    keygen.set_defaults(run=cmd_keygen)

    check = commands.add_parser("check", help="validate catalog against CMake")
    check.set_defaults(run=cmd_check)

    fetch = commands.add_parser("fetch", help="download and verify the published manifest")
    fetch.add_argument("--out", required=True)
    fetch.set_defaults(run=cmd_fetch)

    plan = commands.add_parser("plan", help="list plugins whose catalog version is not published yet")
    plan.add_argument("--manifest")
    plan.set_defaults(run=cmd_plan)

    package = commands.add_parser("package", help="zip built plugins")
    package.add_argument("--build", default=str(ROOT / "build"))
    package.add_argument("--config", default="Release")
    package.add_argument("--out", required=True)
    package.add_argument("--ids", default="all", help="'all' or a list of ids")
    package.set_defaults(run=cmd_package)

    manifest = commands.add_parser("manifest", help="write the signed manifest")
    manifest.add_argument("--dist", required=True)
    manifest.add_argument("--previous")
    manifest.add_argument("--release-tag", required=True)
    manifest.add_argument("--out", required=True)
    manifest.add_argument("--key-file")
    manifest.set_defaults(run=cmd_manifest)

    verify = commands.add_parser("verify", help="verify a manifest and optionally its packages")
    verify.add_argument("--manifest", required=True)
    verify.add_argument("--dist")
    verify.set_defaults(run=cmd_verify)
    return parser


def main():
    args = build_parser().parse_args()
    try:
        args.run(args)
    except ReleaseError as error:
        print(f"error: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
