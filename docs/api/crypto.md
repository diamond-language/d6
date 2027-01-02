# Crypto and encoding

[API reference](index.md) · Previous: [Databases](database.md) · Next: [Tensor](tensor.md)

Hashing, signing, encryption, random tokens, compression, Base64 and version
strings. Binary input and output are plain Strings: these functions read and
write bytes, so use `bytesize()`, `byteslice()` and `getbyte()` on their
results rather than the character methods. The cryptography comes from
OpenSSL, bcrypt from the system's libxcrypt, and gzip and zlib from zlib.

Checks that can fail on bad input in normal use (a wrong password, a forged
signature, a tampered ciphertext) return `false` or `nil` instead of raising.

## Digest

### `Digest.sha256(data) -> String`

The SHA-256 digest of `data`, as 64 lowercase hex characters.

```ruby
Digest.sha256("abc")   # => "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"
```

### `Digest.sha1(data) -> String`

The SHA-1 digest, as 40 hex characters. SHA-1 is weak; use it only where a
protocol requires it.

## HMAC

### `HMAC.sha256(key, data) -> String`

The HMAC-SHA256 of `data` under `key`, as 64 hex characters.

### `HMAC.sha1(key, data) -> String`

The HMAC-SHA1, as 40 hex characters, for protocols such as TOTP.

### `HMAC.verify(key, data, signature) -> Bool`

Whether `signature` equals `HMAC.sha256(key, data)`, compared in constant
time. The arguments come in the same order as `HMAC.sha256`'s, or by name in
any order:

```ruby
signature = HMAC.sha256("secret", "payload")
HMAC.verify("secret", "payload", signature)                          # => true
HMAC.verify(key: "secret", data: "payload", signature: "forged")    # => false
```

Before 2.0 the positional order was `(data, key, signature)`. Swapped
arguments don't raise; verification just returns `false`. The keyword form
means the same in every version.

## PBKDF2

### `PBKDF2.sha256(password, salt, iterations, length = 32) -> String`

Derives a key of `length` bytes from `password` with PBKDF2-HMAC-SHA256. The
result is raw bytes, not hex. Use it for a protocol or file format that calls
for PBKDF2, and [BCrypt](#bcrypt) to store passwords. `length` is at most 1024;
an `iterations` or `length` out of range raises `ArgumentError`.

```ruby
key = PBKDF2.sha256("correct horse", "a random salt", 4096)
key.bytesize()   # => 32
```

## BCrypt

### `BCrypt.hash(password, cost) -> String`

A `$2b$` bcrypt hash of `password`. `cost` runs from `4` to `31`, each step
doubling the work; outside that range raises `ArgumentError`, and so does a
password with a NUL byte in it. bcrypt reads only the first 72 bytes of a
password.

### `BCrypt.verify(password, digest) -> Bool`

Whether `password` matches `digest`. A `digest` that is not a bcrypt hash, or
a `password` with a NUL byte in it, gives `false`.

```ruby
digest = BCrypt.hash("hunter2", 4)
BCrypt.verify("hunter2", digest)   # => true
BCrypt.verify("wrong", digest)     # => false
```

## Cipher

AES-256-GCM authenticated encryption.

### `Cipher.encrypt(key, plaintext) -> String`

Encrypts with a fresh random nonce and returns one binary String holding the
nonce, the authentication tag and the ciphertext. `key` must be 32 bytes,
or it raises `ArgumentError`.

### `Cipher.decrypt(key, blob) -> String | Nil`

The plaintext, or `nil` when the key is wrong or `blob` was altered.

```ruby
key = SecureRandom.bytes(32)
blob = Cipher.encrypt(key, "session data")
Cipher.decrypt(key, blob)                      # => "session data"
Cipher.decrypt(SecureRandom.bytes(32), blob)   # => nil
```

## SecureRandom

### `SecureRandom.bytes(n) -> String`

`n` cryptographically random bytes.

### `SecureRandom.hex(n) -> String`

`n` random bytes as `2 * n` hex characters.

```ruby
SecureRandom.hex(16).length()   # => 32
```

## Gzip

### `Gzip.compress(data) -> String`

`data` compressed in gzip format.

### `Gzip.decompress(data, max_size) -> String`

Decompresses gzip or zlib data. Raises `IOError` if the output would exceed
`max_size` bytes or the input is corrupt, so untrusted input cannot expand
without bound.

```ruby
Gzip.decompress(Gzip.compress("some text"), 1024)   # => "some text"
```

## Zlib

The same compression with zlib's smaller wrapping, which git objects, PNG
images and HTTP's `deflate` encoding use.

### `Zlib.deflate(data) -> String`

`data` compressed in zlib format.

### `Zlib.inflate(data, max_size) -> String`

Decompresses zlib or gzip data, with `Gzip.decompress`'s `max_size` limit.

```ruby
Zlib.deflate("some text").getbyte(0)                  # => 120
Zlib.inflate(Zlib.deflate("some text"), 1024)       # => "some text"
```

## Base64

### `Base64.encode(data) -> String`

Standard Base64 with padding.

### `Base64.decode(text) -> String`

The decoded bytes. Malformed input raises `ArgumentError`.

```ruby
Base64.encode("hello world")        # => "aGVsbG8gd29ybGQ="
Base64.decode("aGVsbG8gd29ybGQ=")   # => "hello world"
```

## SemVer

Semantic version strings, with the rules the `facet` package manager uses. A
leading `v` is allowed.

### `SemVer.valid?(text) -> Bool`

Whether `text` is a valid version.

### `SemVer.compare(a, b) -> Int`

`-1`, `0` or `1`. A prerelease sorts before its release, and build metadata
is ignored. A malformed version raises `ArgumentError`.

```ruby
SemVer.compare("1.2.0-rc.1", "1.2.0")   # => -1
```

### `SemVer.satisfies?(version, range) -> Bool`

Whether `version` is in `range`: `^1.2.0`, `~1.2.0` or comparisons such as
`>=1.0.0 <2.0.0`. Below 1.0 a caret range stays within one minor version.

```ruby
SemVer.satisfies?("0.4.1", "^0.4.0")   # => true
SemVer.satisfies?("0.5.0", "^0.4.0")   # => false
```
