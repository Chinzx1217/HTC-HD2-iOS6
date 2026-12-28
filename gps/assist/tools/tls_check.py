"""tls_check.py HOST...   can iOS 6 talk to this server? Only handshakes, no request, nothing about the phone is sent.
iOS 6.1.6 speaks TLS 1.0 - 1.2 with AES-CBC and RC4 suites, no GCM. Prints what the server picks and its certificate chain's names and dates."""
import socket
import ssl
import subprocess
import sys

IOS6 = 'ECDHE-ECDSA-AES128-SHA:ECDHE-RSA-AES128-SHA:ECDHE-RSA-AES256-SHA:ECDHE-RSA-AES128-SHA256:ECDHE-RSA-AES256-SHA384:AES128-SHA:AES256-SHA:AES128-SHA256:AES256-SHA256'
for host in sys.argv[1:]:
    for name, v in (('1.2', ssl.TLSVersion.TLSv1_2), ('1.0', ssl.TLSVersion.TLSv1)):
        c = ssl.create_default_context()
        c.check_hostname, c.verify_mode = False, ssl.CERT_NONE
        try:
            c.minimum_version = c.maximum_version = v
            c.set_ciphers(IOS6 + ':@SECLEVEL=0')
            with socket.create_connection((host, 443), 15) as s, c.wrap_socket(s, server_hostname=host) as t:
                print(host, 'TLS', name, 'OK', t.cipher()[0])
                if name == '1.2' and hasattr(t, 'get_unverified_chain'):
                    for der in t.get_unverified_chain():
                        pem = ssl.DER_cert_to_PEM_cert(der)
                        try:
                            print(subprocess.run(['openssl', 'x509', '-noout', '-subject', '-issuer', '-dates', '-fingerprint'], input=pem, text=True, capture_output=True).stdout)
                        except OSError:
                            i = der.find(b'\x55\x04\x03')
                            print('  cert, first names:', [der[k + 5:k + 5 + der[k + 4]].decode('latin1') for k in (i, der.find(b'\x55\x04\x03', i + 3)) if k > 0])
        except Exception as e:  # noqa: BLE001
            print(host, 'TLS', name, 'NO', type(e).__name__, str(e)[:120])
