#!/usr/bin/env python3
"""Add only the owned DHCP job to the exact local iOS6 XPC cache; never install it."""
from pathlib import Path
import argparse
import copy
import hashlib
import json
import os
import plistlib
import struct
import subprocess

INPUT_SHA256 = "99cba4a9b24480cab864a8c3a598f26c48097ce993065138a4fa95122eff9f0d"
INPUT_BYTES = 240625750
SECTION_SHA256 = "cc362a6a12f5074f5f7548dcae779fda6b572395946b3c2b3f0fb07c9c604cb0"
SECTION_OFFSET = 0x13ea8
SECTION_BYTES = 82263
JOB_SHA256 = "43ad27c3ededb52f8210afaf190354c0dd835ceefd25e7c88e9a0b3873d7ac91"
JOB_KEY = "/System/Library/LaunchDaemons/com.htcleo.wifi-dhcp.plist"
IMAGE_PATH = "/System/Library/Caches/com.apple.xpcd/xpcd_cache.dylib"
EXECUTABLE = "/usr/local/libexec/leo-wifi-dhcp"
EXPECTED_JOB = {
    "KeepAlive": True,
    "Label": "com.htcleo.wifi-dhcp",
    "ProgramArguments": [EXECUTABLE],
    "RunAtLoad": True,
    "StandardErrorPath": "/private/var/log/leo-wifi-dhcp.log",
    "StandardOutPath": "/private/var/log/leo-wifi-dhcp.log",
    "ThrottleInterval": 30,
    "UserName": "root",
}


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def deep_equal(a, b):
    """Keep CFBoolean distinct from CFNumber, including inside dictionaries."""
    if type(a) is not type(b):
        return False
    if isinstance(a, dict):
        return a.keys() == b.keys() and all(deep_equal(a[k], b[k]) for k in a)
    if isinstance(a, (list, tuple)):
        return len(a) == len(b) and all(deep_equal(x, y) for x, y in zip(a, b))
    return a == b


def mappings(data):
    require(len(data) >= 64 and data[:16].startswith(b"dyld_v1"), "not a dyld cache")
    off, count = struct.unpack_from("<II", data, 16)
    require(0 < count <= 16 and off + count * 32 <= len(data), "cache mappings")
    rows = [struct.unpack_from("<QQQII", data, off + i * 32) for i in range(count)]
    for address, size, fileoff, maximum, initial in rows:
        require(size > 0 and fileoff + size <= len(data), "mapping outside cache")
        require(initial & ~maximum == 0, "mapping protection")
    return rows


def image_section(data):
    rows = mappings(data)

    def a2o(address, size=1):
        for address0, extent, offset, _, _ in rows:
            if address0 <= address and address + size <= address0 + extent:
                return offset + address - address0
        raise ValueError("image VM outside cache")

    off, count = struct.unpack_from("<II", data, 24)
    require(0 < count < 10000 and off + 32 * count <= len(data), "image table")
    found = []
    for i in range(count):
        address, _, _, pathoff, _ = struct.unpack_from("<QQQII", data, off + 32 * i)
        require(pathoff < len(data), "image path")
        end = data.find(b"\0", pathoff, pathoff + 4096)
        require(end >= 0, "unterminated image path")
        if data[pathoff:end].decode("utf-8") == IMAGE_PATH:
            found.append(address)
    require(len(found) == 1, "exact XPC image absent/duplicate")
    header = a2o(found[0], 28)
    require(struct.unpack_from("<I", data, header)[0] == 0xfeedface, "XPC Mach-O")
    ncmds, cmdbytes = struct.unpack_from("<II", data, header + 16)
    require(ncmds < 128 and cmdbytes < 65536, "XPC load commands")
    pos = header + 28
    end = pos + cmdbytes
    sections = []
    for _ in range(ncmds):
        require(pos + 8 <= end, "truncated command")
        command, size = struct.unpack_from("<II", data, pos)
        require(size >= 8 and pos + size <= end, "command extent")
        if command == 1:
            require(size >= 56, "segment extent")
            count = struct.unpack_from("<I", data, pos + 48)[0]
            require(56 + count * 68 <= size, "section extent")
            for j in range(count):
                section = pos + 56 + j * 68
                name = data[section:section + 16].rstrip(b"\0")
                segment = data[section + 16:section + 32].rstrip(b"\0")
                address, extent = struct.unpack_from("<II", data, section + 32)
                if name == b"__xpcd_cache" and segment == b"__TEXT":
                    sections.append((a2o(address, extent), extent, address))
        pos += size
    require(pos == end and len(sections) == 1, "XPC section absent/duplicate")
    require(sections[0][:2] == (SECTION_OFFSET, SECTION_BYTES), "unapproved XPC layout")
    return sections[0], rows


def validate_job(data):
    require(sha(data) == JOB_SHA256, "unapproved owned plist bytes")
    job = plistlib.loads(data)
    require(deep_equal(job, EXPECTED_JOB), "unapproved owned job schema")
    return job


def add_owned_job(original, job):
    require(type(original) is dict, "cache root is not dictionary")
    require(set(original) == {"SystemXPCServicesState", "LaunchDaemons",
                             "SystemLibraryTreeState", "VersionNumber", "CreationDate"},
            "cache root schema")
    jobs = original["LaunchDaemons"]
    require(type(jobs) is dict and JOB_KEY not in jobs, "owned job already present")
    require(len(jobs) == 162, "unapproved original job count")
    require(not any(type(k) is not str or "htcleo" in k or "wifi-dhcp" in k for k in jobs),
            "unexpected owned key")
    require(deep_equal(job, EXPECTED_JOB), "unapproved owned job schema")
    candidate = copy.deepcopy(original)
    candidate["LaunchDaemons"][JOB_KEY] = copy.deepcopy(job)
    verify_dictionary_delta(original, candidate, job)
    return candidate


def verify_dictionary_delta(original, candidate, job):
    require(type(candidate) is dict and type(candidate.get("LaunchDaemons")) is dict,
            "candidate schema")
    restored = copy.deepcopy(candidate)
    require(JOB_KEY in restored["LaunchDaemons"], "new job missing")
    require(deep_equal(restored["LaunchDaemons"].pop(JOB_KEY), job), "new job changed")
    require(deep_equal(restored, original), "other cache dictionary value changed")


def same_size_plist(candidate):
    canonical = plistlib.dumps(candidate, fmt=plistlib.FMT_BINARY, sort_keys=False)
    width, refs, count, top, table = struct.unpack(">6xBBQQQ", canonical[-32:])
    require(table + width * count + 32 == len(canonical), "canonical offset table")
    offsets = [int.from_bytes(canonical[table + i * width:table + (i + 1) * width], "big")
               for i in range(count)]
    # CoreFoundation rejects a padded table at >65535 with 2-byte offsets,
    # even though every object offset fits. Retain the original 4-byte width.
    new_width = 4
    offset_bytes = b"".join(value.to_bytes(new_width, "big") for value in offsets)
    unpadded = table + len(offset_bytes) + 32
    require(unpadded <= SECTION_BYTES, "new plist exceeds exact section")
    padding = SECTION_BYTES - unpadded
    require(table + padding < (1 << (8 * new_width)), "offset width cannot cover table")
    fixed = (canonical[:table] + bytes(padding) + offset_bytes +
             struct.pack(">6xBBQQQ", new_width, refs, count, top, table + padding))
    require(len(fixed) == SECTION_BYTES, "fixed plist length")
    require(deep_equal(plistlib.loads(fixed), candidate), "fixed plist roundtrip")
    return fixed, {"canonical_bytes": len(canonical), "unpadded_bytes": unpadded,
                   "padding_bytes": padding, "offset_width": new_width,
                   "reference_width": refs, "object_count": count,
                   "top_object": top, "offset_table": table + padding}


def verify_apple_plist(section):
    """Required host Apple parser check; this is not native iOS execution."""
    require(len(section) == SECTION_BYTES, "Apple check requires exact section")
    result = subprocess.run(["/usr/bin/plutil", "-lint", "-"], input=section,
                            capture_output=True, timeout=10, check=False)
    require(result.returncode == 0, "host Apple plist parser rejected candidate: " +
            result.stderr.decode(errors="replace").strip())
    return {"tool": "/usr/bin/plutil -lint -", "accepted": True,
            "stdout": result.stdout.decode(errors="replace").strip(),
            "scope": "Host Apple parser; native iOS runtime validation still required"}


def verify_outside_block(original, candidate, offset=SECTION_OFFSET, size=SECTION_BYTES):
    require(len(candidate) == len(original), "cache size changed")
    require(candidate[:offset] == original[:offset] and
            candidate[offset + size:] == original[offset + size:],
            "cache bytes outside XPC section changed")


def prepare(cache, jobbytes):
    require(len(cache) == INPUT_BYTES and sha(cache) == INPUT_SHA256,
            "unapproved input full cache")
    require(struct.unpack_from("<Q", cache, 48)[0] == 0, "input cache signature field nonzero")
    (offset, size, address), rows = image_section(cache)
    original = cache[offset:offset + size]
    require(sha(original) == SECTION_SHA256, "unapproved original section")
    decoded = plistlib.loads(original)
    job = validate_job(jobbytes)
    changed = add_owned_job(decoded, job)
    section, encoding = same_size_plist(changed)
    verify_dictionary_delta(decoded, plistlib.loads(section), job)
    apple_check = verify_apple_plist(section)
    result = cache[:offset] + section + cache[offset + size:]
    verify_outside_block(cache, result)
    pages = []
    for page in range(offset // 4096, (offset + size + 4095) // 4096):
        start = page * 4096
        before, after = cache[start:start + 4096], result[start:start + 4096]
        if before == after:
            continue
        vm = []
        for base, extent, fileoff, _, initial in rows:
            if fileoff <= start and start + len(before) <= fileoff + extent:
                vm.append({"address": base + start - fileoff, "initial_protection": initial,
                           "executable": bool(initial & 4)})
        require(len(vm) == 1, "changed page mapping ambiguous")
        pages.append({"page_index": page, "file_offset": start, "bytes": len(before),
                      "before_sha256": sha(before), "after_sha256": sha(after), **vm[0]})
    manifest = {
        "operation": "Add exactly one owned DHCP job to local XPC cache dictionary",
        "input_sha256": sha(cache), "output_sha256": sha(result), "cache_bytes": len(cache),
        "input_signature_offset_field_at_48": 0, "output_signature_offset_field_at_48": 0,
        "signature_claim": "Unsigned cache remains unsigned; no Apple CMS or ad-hoc cache signature made",
        "section": {"offset": offset, "address": address, "bytes": size,
                    "before_sha256": sha(original), "after_sha256": sha(section), **encoding},
        "job_key": JOB_KEY, "job_plist_sha256": sha(jobbytes), "job": job,
        "old_job_count": 162, "new_job_count": 163,
        "host_apple_plist_check": apple_check,
        "all_other_dictionary_values_deep_identical": True,
        "all_cache_bytes_outside_section_identical": True,
        "changed_pages": pages,
        "changed_executable_pages": [p["page_index"] for p in pages if p["executable"]],
        "rootfs_modified": False, "kernel_modified": False, "helper_modified": False,
        "installed_or_executed": False,
        "local_integrity_authority_update_required": True,
        "inverse": "Require this exact output SHA256, restore section.original.bin at section.offset; resulting cache must equal input_sha256",
    }
    return result, original, manifest


def exclusive_write(path, data):
    with Path(path).open("xb") as stream:
        stream.write(data)
        stream.flush()
        os.fsync(stream.fileno())


def emit(directory, result, inverse, manifest):
    directory = Path(directory)
    directory.mkdir(mode=0o755, parents=False, exist_ok=False)
    # Never replace a prior artifact, even on a failed/retried invocation.
    exclusive_write(directory / "dyld_shared_cache_armv7", result)
    exclusive_write(directory / "section.original.bin", inverse)
    exclusive_write(directory / "MANIFEST.json",
                    (json.dumps(manifest, indent=2) + "\n").encode())
    return directory


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cache")
    parser.add_argument("output_directory")
    parser.add_argument("--job", default=str(Path(__file__).with_name("com.htcleo.wifi-dhcp.plist")))
    args = parser.parse_args()
    result, inverse, manifest = prepare(Path(args.cache).read_bytes(), Path(args.job).read_bytes())
    out = emit(args.output_directory, result, inverse, manifest)
    print(json.dumps({"directory": str(out.resolve()), "cache_sha256": manifest["output_sha256"],
                      "changed_executable_pages": manifest["changed_executable_pages"]}, indent=2))


if __name__ == "__main__":
    main()
