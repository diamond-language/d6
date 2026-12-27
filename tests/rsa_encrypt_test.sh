#!/usr/bin/env bash
# `__diamond_rsa_encrypt`, the RSA-OAEP step of MySQL's password logins: OpenSSL decrypts what d6
# encrypted, and bad keys and oversized data raise.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
d6="$(realpath "${DIAMOND_BIN:-$root/build/d6}")"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
fail() { echo "rsa_encrypt_test: $*" >&2; exit 1; }

openssl genrsa -out "$work/private.pem" 2048 2>/dev/null
openssl rsa -in "$work/private.pem" -pubout -out "$work/public.pem" 2>/dev/null
cat > "$work/encrypt.d6" <<'D6'
key = File.read(ARGV[0])
output = File.open(ARGV[1], "w")
output.write(__diamond_rsa_encrypt(key, "pass" + 0.chr() + "word"))
output.close()

# 2048-bit OAEP with SHA-1 holds at most 214 bytes.
[["not a key", "x"], [key, "x" * 215]].each() do |bad|
  begin
    __diamond_rsa_encrypt(bad[0], bad[1])
    puts("no raise")
  rescue error: ArgumentError
    puts(error.message())
  end
end
puts(__diamond_rsa_encrypt(key, "x" * 214).bytes().length())
D6
actual="$("$d6" "$work/encrypt.d6" "$work/public.pem" "$work/encrypted")"
expected="not a PEM RSA public key
RSA encryption failed (is the data too long for the key?)
256"
[[ "$actual" == "$expected" ]] || fail "unexpected output: $actual"

decrypted="$(openssl pkeyutl -decrypt -inkey "$work/private.pem" -in "$work/encrypted" \
    -pkeyopt rsa_padding_mode:oaep -pkeyopt rsa_oaep_md:sha1 | od -An -tx1 | tr -d ' \n')"
[[ "$decrypted" == "7061737300776f7264" ]] || fail "decrypted to $decrypted"
echo "RSA encryption test passed"
