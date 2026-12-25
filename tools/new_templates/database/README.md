
## Database

This project uses {{database_name}}. `lib/database.d6` opens the connection that
`config/database.json` describes; `DATABASE_CONFIG` names another file:

```ruby
require "lib/database"

db = Database.open()
db.query("SELECT 1 AS answer")   # => [{"answer": 1}]
```

{{database_note}}
