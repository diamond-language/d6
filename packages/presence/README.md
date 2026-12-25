# presence

Use `facet add presence` and `facet install`. Each worker can read and renew heartbeats
through its SQLite connection. Run the table statements in a migration.

```ruby
require_cut "presence"
require_cut "sqlite3"
db = SQLite3.open(":memory:")
Presence.statements().each() do |sql| db.execute(sql) end
online = Presence.new(db, ["PLAYING", "AVAILABLE"])
online.heartbeat("chess", "ada", "session-7", "AVAILABLE")
online.statuses("chess", ["ada"]) # => {"ada": "AVAILABLE"}
```

Choose the scope, user and session IDs on the server after authorization. Session IDs
must be unique within a scope. Pass only users the viewer may see. The first listed state
wins across sessions. Missing users are offline. Renew every 30 seconds for the default
90-second lifetime. Call `leave(scope, session)` on exit and `Presence.sweep(db)` periodically.
`count(scope)` counts distinct live users. Based on Goblin's tab presence.
