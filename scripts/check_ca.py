#!/usr/bin/env python3
"""Comprueba que los certificados raiz del firmware siguen validando a GitHub.

Uso: check_ca.py <paquete x509_crt_bundle> <host> [<host> ...]

Repite lo que hace el ESP32: busca en el paquete el emisor del ultimo
certificado que envia cada servidor y verifica su firma. Asi un cambio de
autoridad en GitHub se detecta aqui y no cuando el equipo deje de actualizarse.
"""
import re
import subprocess
import sys

from cryptography import x509
from cryptography.hazmat.primitives.asymmetric import ec, padding, rsa
from cryptography.hazmat.primitives.serialization import load_der_public_key


def leer_paquete(ruta):
    datos = open(ruta, "rb").read()
    raices, pos = {}, 2
    for _ in range(int.from_bytes(datos[:2], "big")):
        n = int.from_bytes(datos[pos:pos + 2], "big")
        k = int.from_bytes(datos[pos + 2:pos + 4], "big")
        pos += 4
        raices[datos[pos:pos + n]] = datos[pos + n:pos + n + k]
        pos += n + k
    return raices


def ultimo_certificado(host):
    # -verify_return_error no se usa: aqui solo interesa que cadena se envia
    r = subprocess.run(["openssl", "s_client", "-connect", host + ":443", "-servername", host, "-showcerts"],
                       input=b"", capture_output=True, timeout=30)
    pems = re.findall(rb"-----BEGIN CERTIFICATE-----.+?-----END CERTIFICATE-----", r.stdout, re.S)
    if not pems:
        raise RuntimeError("no se recibio ningun certificado")
    return x509.load_pem_x509_certificate(pems[-1])


def verificar(cert, clave_der):
    clave = load_der_public_key(clave_der)
    if isinstance(clave, rsa.RSAPublicKey):
        clave.verify(cert.signature, cert.tbs_certificate_bytes, padding.PKCS1v15(), cert.signature_hash_algorithm)
    else:
        clave.verify(cert.signature, cert.tbs_certificate_bytes, ec.ECDSA(cert.signature_hash_algorithm))


raices = leer_paquete(sys.argv[1])
print(len(raices), "certificados raiz en el firmware")
fallos = 0
for host in sys.argv[2:]:
    try:
        cert = ultimo_certificado(host)
        emisor = cert.issuer.rfc4514_string()
        clave = raices.get(cert.issuer.public_bytes())
        if clave is None:
            raise RuntimeError("la raiz no esta en el firmware: " + emisor)
        verificar(cert, clave)
        print("OK   ", host, "<-", emisor)
    except Exception as e:  # noqa: BLE001 - se informa de todos los hosts
        fallos += 1
        print("FALLO", host, "-", repr(e))
sys.exit(1 if fallos else 0)
