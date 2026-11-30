# redis

Connect to Redis using RESP2 or RESP3.

## Installation

A project needs a `Cutfile` first: `facet new` creates one along with the project, and
`facet init` adds one to an existing directory (see the [package guide](https://github.com/diamond-language/d6/blob/main/docs/packages.md)).
Then, from the project directory:

```sh
facet add redis
facet install
```

This installs the cut into `cuts/redis/`; load it with `require_cut "redis"`.

## Usage

A cache in front of a slow lookup, and a per-client rate limit, the two most common jobs
for Redis in a web app:

<!-- doc-check: skip -->
```ruby
require_cut "redis"

# Cache-aside: return the cached copy, or compute it and keep it for five minutes.
def cached_profile(redis, user_id)
  key = "profile:#{user_id}"
  hit = redis.get(key)
  return JSON.parse(hit) unless hit == nil
  profile = {"id": user_id, "name": "Ada"}   # the slow lookup, such as a database query
  redis.setex(key, 300, JSON.stringify(profile))
  profile
end

# Fixed-window rate limit: at most `limit` requests per client per minute.
def allowed?(redis, client, limit)
  window = Time.now().to_i() / 60
  key = "rate:#{client}:#{window}"
  count = redis.incr(key)
  redis.expire(key, 60) if count == 1
  count <= limit
end

redis = Redis.connect(ENV["REDIS_HOST"] || "127.0.0.1", 6379)
cached_profile(redis, 7)   # => {"id": 7, "name": "Ada"}
redis.ttl("profile:7")     # => 300

results = (1..4).map() do |n| allowed?(redis, "10.0.0.5", 3) end
results                    # => [true, true, true, false]
redis.close()
```

The API reference below has an example for each
command: locks with `set` NX/EX, work queues with lists, leaderboards with sorted sets,
sessions in hashes, `multi` transactions, and a pub/sub consumer with `RedisSubscriber`.

## Notes

A connection is not shared between threads; open one per worker and `close` it when
finished. `Redis.connect(host, port)` speaks RESP2; pass `resp3: true` for RESP3 (Redis 6
or later). Error replies raise `RedisError`, and a connection that fails to open raises
`IOError`.
