#!/usr/bin/env python3
"""
make_cat.py - Generate and Authenticode-sign a valid Windows Security Catalog (.cat)
for an INF driver package on macOS/Linux (zero Windows/WDK required).

Implements Microsoft CTL (szOID_CTL = 1.3.6.1.4.1.311.10.1) inside CMS/PKCS#7 SignedData:
  - Catalog version 2 (SHA-256) with OSAttr = "2:10.0" + HWID1 / member entries
  - PE Authenticode digest for .sys/.dll (via osslsigncode / PE image hash) and flat SHA-256
    for .inf/.json/.bin so Windows DriverStore & PnP validate SignerScore cleanly.
"""
from __future__ import annotations

import hashlib
import os
import struct
import subprocess
import sys
import tempfile
from pathlib import Path
from typing import Iterable


def der_len(n: int) -> bytes:
    if n < 0x80:
        return bytes([n])
    b = n.to_bytes((n.bit_length() + 7) // 8, "big")
    return bytes([0x80 | len(b)]) + b


def der_tlv(tag: int, val: bytes) -> bytes:
    return bytes([tag]) + der_len(len(val)) + val


def der_seq(items: Iterable[bytes]) -> bytes:
    return der_tlv(0x30, b"".join(items))


def der_set(items: Iterable[bytes]) -> bytes:
    # DER SET must be sorted by encoded byte value
    parts = sorted(items)
    return der_tlv(0x31, b"".join(parts))


def der_int(v: int) -> bytes:
    if v == 0:
        return der_tlv(0x02, b"\x00")
    b = v.to_bytes((v.bit_length() + 8) // 8, "big", signed=True)
    return der_tlv(0x02, b)


def der_oct(b: bytes) -> bytes:
    return der_tlv(0x04, b)


def der_null() -> bytes:
    return b"\x05\x00"


def der_oid(oid: str) -> bytes:
    parts = [int(x) for x in oid.split(".")]
    out = bytearray([40 * parts[0] + parts[1]])
    for p in parts[2:]:
        if p == 0:
            out.append(0)
        else:
            enc = []
            while p:
                enc.append(p & 0x7F)
                p >>= 7
            enc.reverse()
            for i in range(len(enc) - 1):
                out.append(enc[i] | 0x80)
            out.append(enc[-1])
    return der_tlv(0x06, bytes(out))


def der_bmp(s: str) -> bytes:
    return der_tlv(0x1E, s.encode("utf-16-be"))


def der_utctime(s: str) -> bytes:
    return der_tlv(0x17, s.encode("ascii"))


def der_ctx(num: int, val: bytes, constructed: bool = True) -> bytes:
    tag = (0xA0 if constructed else 0x80) | num
    return der_tlv(tag, val)


def pe_authenticode_sha256(path: Path) -> bytes:
    """Compute Authenticode SHA-256 image digest of a PE32/PE32+ file (RFC/MS PECOFF spec)."""
    data = path.read_bytes()
    if len(data) < 0x40 or data[:2] != b"MZ":
        return hashlib.sha256(data).digest()
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    if data[pe:pe + 4] != b"PE\x00\x00":
        return hashlib.sha256(data).digest()
    opt = pe + 24
    magic = struct.unpack_from("<H", data, opt)[0]
    checksum_off = opt + 64
    if magic == 0x20B:  # PE32+
        dd_off = opt + 112
    elif magic == 0x10B:  # PE32
        dd_off = opt + 96
    else:
        return hashlib.sha256(data).digest()
    cert_dd_off = dd_off + 4 * 8
    cert_off, cert_sz = struct.unpack_from("<II", data, cert_dd_off)
    num_sec = struct.unpack_from("<H", data, pe + 6)[0]
    opt_sz = struct.unpack_from("<H", data, pe + 20)[0]
    size_of_headers = struct.unpack_from("<I", data, opt + 60)[0]

    h = hashlib.sha256()
    # 1. Hash from 0 to checksum
    h.update(data[:checksum_off])
    # 2. Skip 4-byte checksum, hash to cert directory entry
    h.update(data[checksum_off + 4:cert_dd_off])
    # 3. Skip 8-byte cert directory entry, hash to end of headers
    h.update(data[cert_dd_off + 8:size_of_headers])

    # 4. Sort sections by PointerToRawData and hash them
    sec_table = opt + opt_sz
    sections = []
    for i in range(num_sec):
        s_off = sec_table + i * 40
        raw_sz, raw_ptr = struct.unpack_from("<II", data, s_off + 16)
        if raw_sz > 0:
            sections.append((raw_ptr, raw_sz))
    sections.sort(key=lambda x: x[0])
    sum_hashed = size_of_headers
    for raw_ptr, raw_sz in sections:
        h.update(data[raw_ptr:raw_ptr + raw_sz])
        sum_hashed = max(sum_hashed, raw_ptr + raw_sz)

    # 5. Hash any remaining trailing data excluding the certificate table
    end_excl_cert = len(data) - cert_sz if (cert_off > 0 and cert_sz > 0 and cert_off + cert_sz == len(data)) else len(data)
    if end_excl_cert > sum_hashed:
        h.update(data[sum_hashed:end_excl_cert])
    return h.digest()


def utf16le_nul(s: str) -> bytes:
    return (s + "\x00").encode("utf-16-le")


# Microsoft Catalog OIDs
OID_SHA256 = "2.16.840.1.101.3.4.2.1"
OID_CTL = "1.3.6.1.4.1.311.10.1"
OID_CATALOG_LIST = "1.3.6.1.4.1.311.12.1.1"
OID_CATALOG_LIST_MEMBER_V2 = "1.3.6.1.4.1.311.12.1.3"
OID_CAT_NAMEVALUE = "1.3.6.1.4.1.311.12.2.1"
OID_CAT_MEMBERINFO = "1.3.6.1.4.1.311.12.2.2"
OID_SPC_INDIRECT_DATA = "1.3.6.1.4.1.311.2.1.4"
OID_SPC_PE_IMAGE_DATA = "1.3.6.1.4.1.311.2.1.15"
OID_SPC_SIPINFO = "1.3.6.1.4.1.311.2.1.30"
OID_SPC_LINK_OBSOLETE = "1.3.6.1.4.1.311.2.1.25"

# Well-known SIP GUIDs (little-endian raw 16 bytes)
# Flat file SIP: {DE351A42-8E59-11D0-8C47-00C04FC295EE}
GUID_FLAT_SIP = bytes.fromhex("421a35de598ed0118c4700c04fc295ee")
# PE image SIP: {C689AAB8-8E78-11D0-8C47-00C04FC295EE}
GUID_PE_SIP = bytes.fromhex("b8aa89c6788ed0118c4700c04fc295ee")
# Catalog member info class IDs
GUID_STR_PE = "{C689AAB8-8E78-11D0-8C47-00C04FC295EE}"
GUID_STR_FLAT = "{DE351A42-8E59-11D0-8C47-00C04FC295EE}"


def make_namevalue_attr(name: str, flags: int, value: bytes) -> bytes:
    # CatNameValue ::= SEQUENCE { name BMPString, flags INTEGER, value OCTET STRING }
    nv = der_seq([der_bmp(name), der_int(flags), der_oct(value)])
    return der_seq([der_oid(OID_CAT_NAMEVALUE), der_set([nv])])


def make_memberinfo_attr(guid_str: str, cert_version: int = 0x200) -> bytes:
    # CatMemberInfo ::= SEQUENCE { subjectGuid BMPString, certVersion INTEGER }
    mi = der_seq([der_bmp(guid_str), der_int(cert_version)])
    return der_seq([der_oid(OID_CAT_MEMBERINFO), der_set([mi])])


def make_spc_indirect_data_attr(is_pe: bool, digest: bytes) -> bytes:
    if is_pe:
        # SpcPeImageData ::= SEQUENCE { flags BIT STRING, [0] EXPLICIT SpcLink }
        # SpcLink ::= [2] IMPLICIT SpcString (file), SpcString ::= [0] IMPLICIT BMPString ("<<<Obsolete>>>")
        obsolete = der_ctx(0, "<<<Obsolete>>>".encode("utf-16-be"), constructed=False)
        spc_link = der_ctx(2, obsolete, constructed=True)
        pe_data = der_seq([der_tlv(0x03, b"\x00"), der_ctx(0, spc_link, constructed=True)])
        data_attr = der_seq([der_oid(OID_SPC_PE_IMAGE_DATA), pe_data])
    else:
        # SpcSipInfo ::= SEQUENCE { a INTEGER (0x10000), uuid OCTET STRING, b..f INTEGER (0) }
        sip = der_seq([
            der_int(0x00010000),
            der_oct(GUID_FLAT_SIP),
            der_int(0), der_int(0), der_int(0), der_int(0), der_int(0),
        ])
        data_attr = der_seq([der_oid(OID_SPC_SIPINFO), sip])

    alg_id = der_seq([der_oid(OID_SHA256), der_null()])
    digest_info = der_seq([alg_id, der_oct(digest)])
    indirect = der_seq([data_attr, digest_info])
    return der_seq([der_oid(OID_SPC_INDIRECT_DATA), der_set([indirect])])


def build_ctl(pkg_dir: Path, files: list[Path], hwids: list[str]) -> bytes:
    # Catalog identifier (16 random-deterministic bytes)
    id_hash = hashlib.sha256(pkg_dir.name.encode()).digest()[:16]
    entries = []
    for f in sorted(files, key=lambda p: p.name.lower()):
        is_pe = f.suffix.lower() in (".sys", ".dll", ".exe")
        digest = pe_authenticode_sha256(f) if is_pe else hashlib.sha256(f.read_bytes()).digest()
        # Subject identifier for CTL v2 is UTF-16LE uppercase hex of SHA-256 digest (without NUL or with?)
        # Actually Windows makecat v2 uses raw SHA-256 digest bytes as SubjectIdentifier!
        subj_id = digest
        attrs = [
            make_spc_indirect_data_attr(is_pe, digest),
            make_memberinfo_attr(GUID_STR_PE if is_pe else GUID_STR_FLAT, 0x200),
            make_namevalue_attr("File", 0x10010001, utf16le_nul(f.name.lower())),
            make_namevalue_attr("OSAttr", 0x10010001, utf16le_nul("2:10.0")),
        ]
        entries.append(der_seq([der_oct(subj_id), der_set(attrs)]))

    # Top-level catalog attributes (EXPLICIT [0] Extensions/Attributes)
    cat_attrs = [
        make_namevalue_attr("OS", 0x10010001, utf16le_nul("10_ARM64,10_X64,Server10_ARM64")),
        make_namevalue_attr("Attr1", 0x10010001, utf16le_nul("WinSheng")),
    ]
    for idx, hwid in enumerate(hwids, 1):
        cat_attrs.append(make_namevalue_attr(f"HWID{idx}", 0x10010001, utf16le_nul(hwid.lower())))

    # CertificateTrustList ::= SEQUENCE {
    #   version INTEGER DEFAULT v1(0), -- omit for v1, or 0
    #   subjectUsage SEQUENCE OF OID (szOID_CATALOG_LIST),
    #   listIdentifier OCTET STRING,
    #   effectiveDate UTCTime ("200101000000Z"),
    #   subjectAlgorithm AlgorithmIdentifier (szOID_CATALOG_LIST_MEMBER_V2, NULL),
    #   trustedSubjects SEQUENCE OF TrustedSubject,
    #   ctlExtensions [0] EXPLICIT Extensions OPTIONAL
    # }
    ctl = der_seq([
        der_seq([der_oid(OID_CATALOG_LIST)]),
        der_oct(id_hash),
        der_utctime("200101000000Z"),
        der_seq([der_oid(OID_CATALOG_LIST_MEMBER_V2), der_null()]),
        der_seq(entries),
        der_ctx(0, der_seq(cat_attrs), constructed=True),
    ])
    return ctl


def _der_read_tlv(buf: bytes, off: int) -> tuple[int, int, int, int]:
    """Return (tag, hdr_len, val_len, next_off)."""
    tag = buf[off]
    b1 = buf[off + 1]
    if b1 < 0x80:
        return tag, 2, b1, off + 2 + b1
    nlen = b1 & 0x7F
    vlen = int.from_bytes(buf[off + 2:off + 2 + nlen], "big")
    return tag, 2 + nlen, vlen, off + 2 + nlen + vlen


def _cert_issuer_and_serial(cert_der: bytes) -> tuple[bytes, bytes]:
    """Extract raw DER (issuer, serialNumber) from an X.509 certificate."""
    _, hl, _, _ = _der_read_tlv(cert_der, 0)          # Certificate SEQUENCE
    _, thl, _, _ = _der_read_tlv(cert_der, hl)        # tbsCertificate SEQUENCE
    pos = hl + thl
    if cert_der[pos] == 0xA0:                         # optional [0] version
        _, _, _, pos = _der_read_tlv(cert_der, pos)
    _, shl, svl, pos = _der_read_tlv(cert_der, pos)   # serialNumber INTEGER
    serial_der = cert_der[pos - shl - svl:pos]
    _, _, _, pos = _der_read_tlv(cert_der, pos)       # signature AlgorithmIdentifier
    _, ihl, ivl, pos = _der_read_tlv(cert_der, pos)   # issuer Name SEQUENCE
    issuer_der = cert_der[pos - ihl - ivl:pos]
    return issuer_der, serial_der


def sign_cat(ctl_der: bytes, cert_pem: Path, key_pem: Path, out_cat: Path) -> None:
    """Emit a genuine Windows PKCS#7 v1.5 Security Catalog (.cat) — NOT RFC5652 CMS OCTET STRING!"""
    with tempfile.TemporaryDirectory() as td:
        cert_der_path = Path(td) / "cert.der"
        subprocess.check_call([
            "openssl", "x509", "-in", str(cert_pem), "-outform", "DER", "-out", str(cert_der_path)
        ])
        cert_der = cert_der_path.read_bytes()
        issuer_der, serial_der = _cert_issuer_and_serial(cert_der)

        # PKCS#7 v1.5 (RFC 2315 §9.3): for non-data ContentInfo (szOID_CTL),
        # messageDigest is SHA-256 of the inner content octets of ctl_der (excluding outer 0x30+len).
        _, ctl_hl, _, _ = _der_read_tlv(ctl_der, 0)
        ctl_digest = hashlib.sha256(ctl_der[ctl_hl:]).digest()

        oid_signed_data = "1.2.840.113549.1.7.2"
        oid_content_type = "1.2.840.113549.1.9.3"
        oid_msg_digest = "1.2.840.113549.1.9.4"
        oid_rsa_enc = "1.2.840.113549.1.1.1"
        oid_spc_stmt = "1.3.6.1.4.1.311.2.1.11"
        oid_spc_indiv = "1.3.6.1.4.1.311.2.1.21"

        auth_attrs_list = [
            der_seq([der_oid(oid_content_type), der_set([der_oid(OID_CTL)])]),
            der_seq([der_oid(oid_msg_digest), der_set([der_oct(ctl_digest)])]),
            der_seq([der_oid(oid_spc_stmt), der_set([der_seq([der_oid(oid_spc_indiv)])])]),
        ]
        # Sign the DER SET (tag 0x31) of authenticatedAttributes per PKCS#7 §9.3
        auth_attrs_set = der_set(auth_attrs_list)
        to_sign = Path(td) / "attrs.der"
        sig_path = Path(td) / "attrs.sig"
        to_sign.write_bytes(auth_attrs_set)
        subprocess.check_call([
            "openssl", "dgst", "-sha256", "-sign", str(key_pem),
            "-out", str(sig_path), str(to_sign)
        ])
        sig_bytes = sig_path.read_bytes()

        # In SignerInfo, authenticatedAttributes is [0] IMPLICIT SET OF Attribute (replace 0x31 with 0xA0)
        _, ahl, _, _ = _der_read_tlv(auth_attrs_set, 0)
        auth_attrs_implicit = der_ctx(0, auth_attrs_set[ahl:], constructed=True)

        sha256_alg = der_seq([der_oid(OID_SHA256), der_null()])
        rsa_alg = der_seq([der_oid(oid_rsa_enc), der_null()])
        signer_info = der_seq([
            der_int(1),
            der_seq([issuer_der, serial_der]),
            sha256_alg,
            auth_attrs_implicit,
            rsa_alg,
            der_oct(sig_bytes),
        ])

        # ContentInfo for szOID_CTL: [0] EXPLICIT ctl_der (NO OCTET STRING wrapper!)
        encap_ctl = der_seq([
            der_oid(OID_CTL),
            der_ctx(0, ctl_der, constructed=True),
        ])

        signed_data = der_seq([
            der_int(1),
            der_set([sha256_alg]),
            encap_ctl,
            der_ctx(0, cert_der, constructed=True),
            der_set([signer_info]),
        ])
        pkcs7 = der_seq([
            der_oid(oid_signed_data),
            der_ctx(0, signed_data, constructed=True),
        ])
        out_cat.write_bytes(pkcs7)


def parse_inf_hwids(inf_path: Path) -> list[str]:
    hwids = []
    for line in inf_path.read_text(errors="replace").splitlines():
        s = line.strip()
        if not s or s.startswith(";"):
            continue
        if "ACPI\\" in s.upper() or "PCI\\" in s.upper():
            for part in s.split(","):
                p = part.strip()
                if p.upper().startswith(("ACPI\\", "PCI\\")):
                    if p not in hwids:
                        hwids.append(p)
    return hwids


def main() -> int:
    if len(sys.argv) < 5:
        print("Usage: make_cat.py <pkg_dir> <out_cat> <cert_pem> <key_pem>", file=sys.stderr)
        return 2
    pkg_dir = Path(sys.argv[1])
    out_cat = Path(sys.argv[2])
    cert_pem = Path(sys.argv[3])
    key_pem = Path(sys.argv[4])

    files = [
        p for p in pkg_dir.iterdir()
        if p.is_file() and p.suffix.lower() not in (".cat", ".cer", ".pnf")
    ]
    inf = next((p for p in files if p.suffix.lower() == ".inf"), None)
    hwids = parse_inf_hwids(inf) if inf else []
    ctl = build_ctl(pkg_dir, files, hwids)
    sign_cat(ctl, cert_pem, key_pem, out_cat)
    print(f"[OK] Signed catalog: {out_cat} ({out_cat.stat().st_size} bytes, {len(files)} files, hwids={hwids})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
