# network_safety

Reject local names and private or reserved IPv4 literals before an outbound HTTP request.

## Installation

A project needs a `Cutfile` first: `facet new` creates one along with the project, and
`facet init` adds one to an existing directory (see the [package guide](https://github.com/diamond-language/d6/blob/main/docs/packages.md)).
Then, from the project directory:

```sh
facet add network_safety
facet install
```

This installs the cut into `cuts/network_safety/`; load it with `require_cut "network_safety"`. `http` is installed with it.

## Usage

A public host resolves, and you get the URL's parts back. This needs DNS, so the result
depends on the network:

<!-- doc-check: skip -->
```ruby
require_cut "network_safety"

parsed = resolve_public_hostname("https://api.example.com/data")
# => {"scheme": "https", "host": "api.example.com", "port": 443,
#     "path": "/data", "default_port": 443}
```

A private or reserved address raises `ArgumentError` before anything connects:

```ruby
require_cut "network_safety"

begin
  resolve_public_hostname("http://127.0.0.1/x")
rescue e: ArgumentError
  e.message()   # => "URL host is a private/reserved IPv4 address: 127.0.0.1"
end
```

## In a project

Put the check in front of every outbound request that uses a URL a user can influence, such as
a webhook or an avatar import:

```ruby
require_cut "http"
require_cut "network_safety"

def fetch_public(url)
  resolve_public_hostname(url)    # raises ArgumentError for localhost and private ranges
  http_get(url)
end

begin
  fetch_public("http://localhost/admin")
rescue error: ArgumentError
  # reject the request, e.g. return a 422 to the caller
end
```

## Notes

Call `resolve_public_hostname(url)` before `http_get(url)`. This function checks the URL text; it does not resolve DNS or pin the connection address. A public-looking hostname that resolves to a private address is not blocked. It does not follow redirects either, so fetch without `"follow_redirects": true` and check each `Location` before following it; the API reference below has a webhook sender that does.
