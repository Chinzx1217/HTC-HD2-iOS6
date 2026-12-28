"""make_roots.py        app\\roots.h: public root certificates out of the Mozilla list (certifi on this PC), as DER"""
import os
import certifi
from cryptography import x509
from cryptography.hazmat.primitives.serialization import Encoding

WANT = ['ISRG Root X1', 'ISRG Root X2', 'ISRG Root YE', 'ISRG Root YR', 'GlobalSign Root CA - R3', 'GlobalSign Root R46', 'GlobalSign Root E46', 'GlobalSign', 'GTS Root R1', 'GTS Root R4', 'Certainly Root R1', 'Certainly Root E1',
        'DigiCert Global Root G2', 'DigiCert Global Root G3', 'USERTrust RSA Certification Authority', 'USERTrust ECC Certification Authority']
with open(certifi.where(), 'rb') as f:
    certs = x509.load_pem_x509_certificates(f.read())
got = []
for c in certs:
    cn = [a.value for a in c.subject.get_attributes_for_oid(x509.NameOID.COMMON_NAME)]
    ou = [a.value for a in c.subject.get_attributes_for_oid(x509.NameOID.ORGANIZATIONAL_UNIT_NAME)]
    if set(cn + ou) & set(WANT):
        got.append(((cn + ou)[0] + (' / ' + ou[0] if ou and cn else ''), c.public_bytes(Encoding.DER)))
got.sort()
text = '/* roots.h: made by tools/make_roots.py from the Mozilla list of public root certificates (MPL 2.0) */\n'
text += ''.join('/* %s, %d bytes */\n' % (n, len(d)) for n, d in got)
text += 'static const unsigned short root_sizes[] = { %s };\n' % ', '.join(str(len(d)) for _n, d in got)
blob = b''.join(d for _n, d in got)
text += 'static const unsigned char root_bytes[] = {\n' + ''.join(','.join(map(str, blob[i:i + 40])) + ',\n' for i in range(0, len(blob), 40)) + '};\n'
out = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'app', 'roots.h')
with open(out, 'w', newline='\n', encoding='utf-8') as f:
    f.write(text)
print(len(got), 'roots,', len(blob), 'bytes;', [n for n, _d in got])
