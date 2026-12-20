# mjolnir

A stateless data mapper on [Arel](https://github.com/diamond-language/d6/tree/main/packages/arel). Entities are plain structs, queries are immutable values, validation is a value too, and one `Repo` object does all the I/O.

## Installation

A project needs a `Cutfile` first: `facet new` creates one along with the project, and
`facet init` adds one to an existing directory (see the [package guide](https://github.com/diamond-language/d6/blob/main/docs/packages.md)).
Then, from the project directory:

```sh
facet add mjolnir
facet install
```

This installs the cut into `cuts/mjolnir/`; load it with `require_cut "mjolnir"`.

## Usage

Migrations create the tables ([Opening SQLite and migrating](#opening-sqlite-and-migrating)). Then declare the entity a table maps to. The entity has no persistence methods; the builder turns a row into one, and builds come back frozen.

```ruby
require_cut "mjolnir"

def migrations() = [
  ["001_users", ["CREATE TABLE users (id INTEGER PRIMARY KEY, name TEXT NOT NULL, email TEXT NOT NULL UNIQUE, age INTEGER)"]]
]
db = Mjolnir.open_sqlite(":memory:")
Mjolnir::Migrations.run(db, migrations())

struct User(id: Int, name: String, email: String, age: Int | Nil)
end

def build_user(row) = User.new(row["id"], row["name"], row["email"], row["age"])

users = Mjolnir::Schema.new("users",
  {"id": :int, "name": :string, "email": :string, "age": :int}, build_user)
repo = Mjolnir::Repo.new(db)
```

Field types are `:int`, `:float`, `:string`, `:bool`, and `:any`. SQLite and MySQL store a boolean as 0 or 1; a `:bool` field reads back as `false` or `true` before the builder sees the row.

`Schema`, `Query` and the `Repo` reads are generic over the entity. A builder with a declared return, `def build_user(row: Hash) -> User`, makes `users` a `Schema[User]`: `repo.get(users, 1)` is then a `User | Nil`, and each built row is checked. `build_user` above declares nothing, so the schema is left open: it reads the same but promises nothing, and does not satisfy a `Schema[User]` annotation.

### Changesets

A changeset whitelists and casts untrusted attributes, then validates them. It is a value: each step returns a new one, and nothing touches the database.

```ruby
def user_changeset(users, entity, attrs)
  Mjolnir::Changeset.cast(users, entity, attrs, ["name", "email", "age"])
    .validate_required(["name", "email"])
    .validate_format("email", /@/)
    .unique_constraint("email")
end
```

`cast(schema, entity, attrs, permitted)` takes `nil` for a new row, or the loaded entity to change. Values are coerced to the field's type (`"36"` becomes `36`); `""` becomes `nil` (so `validate_required` treats it as missing; to store an empty string in a `NOT NULL` column, follow with `put_change(name, "")`); a value that cannot be coerced is an `"is invalid"` error. Only fields that differ from the entity count as changes.

Validations: `validate_required`, `validate_length(name, min, max)`, `validate_format(name, pattern)` (a `Regexp` or its source String), `validate_inclusion(name, list)`, `validate_number(name, min, max)`, plus `add_error` and `put_change`.

### Writing

`insert` and `update` return `Ok(entity)` or `Err(changeset)`. The result is sealed, so a `case` over it is checked for exhaustiveness.

```ruby
result = repo.insert(user_changeset(users, nil, {"name": "Ada", "email": "ada@example.com", "age": "36"}))

case result
when Mjolnir::Ok  then result.value().name()        # "Ada"
when Mjolnir::Err then result.error().errors()      # {"email": ["has already been taken"]}
end

ada = result.value()
repo.update(user_changeset(users, ada, {"age": 37}))   # writes only age
repo.delete(users, ada.id())                           # rows removed
```

A `UNIQUE` over several columns is declared once, with all its columns in the index's order; the error lands on the field you name:

```ruby
.unique_constraint("slug", columns: ["game_id", "slug"])   # UNIQUE (game_id, slug)
```

An invalid changeset is returned as `Err` without a query. A failed constraint declared with `unique_constraint` becomes a field error; any other database error raises. Updating a row that no longer exists raises `Mjolnir::StaleEntryError`.

### Querying

```ruby
adults = users.query().where(users.column("age").gteq(18)).order_by("name").limit(10)
repo.all(adults)                         # Array of User
repo.one(users.query().where({"email": "ada@example.com"}))
repo.get(users, 1)
repo.count(adults)                       # every adult: the order and limit are ignored
```

`count` and `count_by` ignore a query's orderings, limit and offset, so the count of a page is the count of everything its conditions match. `count_by` leaves out values with no rows.

Queries are immutable: every method returns a new one. `where` takes a Hash (ANDed equality; `nil` means `IS NULL`) or any Arel predicate from `users.column(name)`. `query.arel()` is the underlying `Arel::Query` for anything else Arel can express. A misspelled field raises `Mjolnir::UnknownFieldError` instead of generating bad SQL.

Beyond `all`/`one`/`get`/`count`:

```ruby
repo.get_by(users, {"email": "ada@example.com"})   # first row matching fields, or nil
repo.exists?(users.query().where({"age": 36}))      # Bool
users.query().where({"id": [1, 2, 3]})              # an Array is IN (an empty one matches nothing)
users.query().order_by(Arel.sql("RANDOM()"))        # a raw Arel expression orders as is
repo.update_all(users.query().where({"role": "guest"}), {"role": "user"})   # rows changed
repo.delete_all(users.query().where({"age": 0}))                             # rows removed
repo.count_by(posts.query().where({"user_id": [1, 2, 3]}), "user_id")      # {1: 4, 3: 1}: rows per value, one GROUP BY
repo.pluck(users.query().order_by("name"), "email")                         # Array of one field's values
repo.pluck(users.query(), ["id", "name"])                                   # Array of Hashes of just those fields
per_user = posts.query().arel().project([posts.column("user_id"), Arel.max(posts.column("id")).as("latest")])
repo.rows(per_user.group([posts.column("user_id")]))                        # any Arel select, as Hashes
mine = memberships.query().where({"user_id": 1}).select("team_id")          # one field as an Arel subquery
teams.query().where({"id": mine})                                           # IN (subquery)
teams.query().where(teams.column("id").not_in_subquery(mine))               # NOT IN (subquery)
```

`upsert(changeset, conflict, update)` inserts, or updates the row already holding the `conflict` columns, in one statement. `update` lists the fields to take from the changeset (by default every changed field outside `conflict`), or is a Hash from field to value; an `Arel.expression` value can read the stored row:

```ruby
hit = Mjolnir::Changeset.cast(views, nil, {"page": "/", "hits": 1}, ["page", "hits"])
repo.upsert(hit, ["page"], {"hits": Arel.expression(views.column("hits").add(1))})   # a counter: 1, then 2, ...
```

`insert_or_ignore(changeset, conflict)` inserts unless a row with the `conflict` columns is stored, and returns `Ok(nil)` when it was. Other constraint failures still fail: MySQL and MariaDB don't get `INSERT IGNORE`.

`update!` finds the row by the loaded entity's own primary key, so a permitted `id` field that a form submits cannot aim the UPDATE at another row; changing the key itself updates the loaded row to the new value. `update_all` raises `Mjolnir::UnknownFieldError` for a column the schema does not declare.

`insert` and `update` hand the written row back with `RETURNING *` where the database has it (SQLite 3.35 or later, PostgreSQL, and MariaDB for `INSERT`). Where it does not (MariaDB `UPDATE`, MySQL for both), `Repo` runs the statement and reads the row back by its key: the values the `INSERT` supplied plus the connection's last insert id for a generated key, or the key after an `UPDATE` that changed it. The `Repo` finds out from the Arel visitor you pass it (`Mjolnir::Repo.new(db, Arel::MySQLVisitor.new())`); with none it assumes SQLite. A declared `unique_constraint` becomes a field error on every one of these databases: SQLite, PostgreSQL (by the columns in the error detail) and MySQL/MariaDB (by the index name, which defaults to the constraint's first column; pass the constraint name to `unique_constraint` for a composite one). `packages/mjolnir/test_dialects.sh` runs the same assertions against live MariaDB, MySQL and PostgreSQL containers.

`update_all` and `delete_all` refuse a query with no condition. `insert!` and `update!` return the entity and raise `Mjolnir::InvalidChangesetError` (carrying the changeset) instead of returning `Err`.

### Associations

Declare them once, after the schemas exist, and load them explicitly. There is no lazy loading: an association is only ever fetched by `preload`, which runs one query for any number of entities.

```ruby
users.has_many("posts", posts, "user_id")
posts.belongs_to("author", users, "user_id")

listed = repo.all(users.query().limit(20))
posts_by_user = repo.preload(users, listed, "posts")
posts_by_user[listed[0].id()]            # Array of Post (empty when none)

authors = repo.preload(posts, some_posts, "author")
authors[some_posts[0].id()]              # a User, or nil
```

The result is a Hash keyed by each entity's primary key. An optional fourth argument is a `Query` on the target schema, applied before the lookup: `repo.preload(users, listed, "posts", posts.query().order_by("id", :desc))`.

### Timestamps

`Schema.new(..., "id", true)` (or `timestamps: true`) requires `created_at` and `updated_at` integer fields. `insert` stamps both with the current epoch seconds, and `update` and `update_all` refresh `updated_at`, unless the changeset sets them itself.

### Composite primary keys

Pass an Array of field names as `primary_key:` for a table keyed by several columns, such as a join table. `get`, `update` and `delete` then take the key parts as an Array, in the order declared:

```ruby
seen = Mjolnir::Schema.new("seen", fields, build_seen, primary_key: ["game_id", "player_id"])
repo.get(seen, [1, 2])
repo.delete(seen, [1, 2])
```

There is no autoincrement, so every part is supplied on insert. To turn inserting a key that already exists into a field error, declare a `unique_constraint` over exactly the key's columns: `.unique_constraint("player_id", columns: ["game_id", "player_id"])`. It matches on every database, including MySQL and MariaDB, which name the key's index `PRIMARY`. `schema.primary_key()` raises for a composite key (use `primary_keys()`), and `preload` does not support composite keys.

### Transactions

```ruby
repo.transaction() do |tx|
  tx.insert(user_changeset(users, nil, attrs))
end
```

The block's value is returned. A returned `Err` or a raised exception rolls back; anything else commits. On SQLite a transaction starts with `BEGIN IMMEDIATE`, taking the write lock up front: a read followed by a write cannot fail partway through because another connection wrote in between, and a competing writer waits for the connection's busy timeout (`PRAGMA busy_timeout`) instead. On MySQL and MariaDB, which can't prepare `BEGIN`, it turns autocommit off for the block and back on afterwards.

### Opening SQLite and migrating

`Mjolnir.open_sqlite(path)` opens a database set up for a server: foreign keys enforced, WAL journaling, a five-second busy timeout, and `synchronous = NORMAL` (a power loss can drop the last few commits but cannot corrupt the database; pass `synchronous: "FULL"` when it must not).

`Mjolnir::Migrations.run(db, migrations)` applies each `[version, steps]` pair not yet recorded in `schema_migrations`, in order, and returns the versions it applied. A step is a SQL String, a `Mjolnir::Table`, or a function that takes the connection. Each migration runs in its own transaction (`BEGIN IMMEDIATE` on SQLite) and checks again inside it, so every server worker can migrate as it starts without two of them applying one migration twice.

```ruby
require_cut "mjolnir"

def migrations() = [
  ["001_users", ["CREATE TABLE users (id INTEGER PRIMARY KEY, name TEXT NOT NULL)"]],
  ["002_notes", [
    "CREATE TABLE notes (id INTEGER PRIMARY KEY, user_id INTEGER NOT NULL REFERENCES users(id), text TEXT NOT NULL)",
    "CREATE INDEX notes_user_idx ON notes(user_id)"
  ]]
]

db = Mjolnir.open_sqlite(":memory:")
Mjolnir::Migrations.run(db, migrations())   # => ["001_users", "002_notes"]
Mjolnir::Migrations.run(db, migrations())   # => []
```

Never edit or reorder a released migration; add a new one. On MySQL and MariaDB, DDL commits implicitly, so make those migrations safe to run again (`CREATE TABLE IF NOT EXISTS`). Pass the Arel visitor as the third argument for a database other than SQLite, and `table:` / `column:` to keep an existing bookkeeping table.

### Defining tables

`Mjolnir::Table` writes the `CREATE TABLE` for you, in the form each database accepts, so one migration runs on SQLite, PostgreSQL, MySQL and MariaDB. A `Table` is a migration step on its own:

```ruby
require_cut "mjolnir"

def users() = Mjolnir::Table.new("users")
  .id()
  .column("email", :string, null: false, unique: true)
  .column("admin", :bool, null: false, default: false)
  .column("bio", :text, null: false, default: "")

def posts() = Mjolnir::Table.new("posts")
  .id()
  .column("user_id", :int, null: false, references: "users", on_delete: :cascade)
  .column("title", :string, size: 120, null: false)
  .column("position", :int, null: false, default: 0)
  .unique(["user_id", "position"])
  .index(["user_id", "title"])
  .check("position >= 0")

def add_nickname(db) = Mjolnir::Migrations.add_column(db, "users", "nickname", :string, size: 40)

db = Mjolnir.open_sqlite(":memory:")
Mjolnir::Migrations.run(db, [["001_users", [users()]], ["002_posts", [posts()]], ["003_nickname", [add_nickname]]])   # => ["001_users", "002_posts", "003_nickname"]
```

On MySQL and MariaDB, set the table's default character set when the database
default might be too restrictive for user input. For example, this table can
store emoji even in a database that defaults to `latin1`.

```ruby
require_cut "mjolnir"

def bits() = Mjolnir::Table.new("bits", charset: "utf8mb4").id()
  .column("body", :string, size: 280, null: false)
```

Omit `charset:` to inherit the database default. The name must be a plain
identifier supported by the server. SQLite and PostgreSQL ignore the option.
Creating a table again leaves its existing character set unchanged.

| Type | SQLite | PostgreSQL | MySQL, MariaDB |
|---|---|---|---|
| `:int` | `INTEGER` | `BIGINT` | `BIGINT` |
| `:string` (`size:`, default 255) | `VARCHAR(n)` | `VARCHAR(n)` | `VARCHAR(n)` |
| `:text` | `TEXT` | `TEXT` | `LONGTEXT` |
| `:bool` | `INTEGER` | `BOOLEAN` | `BOOLEAN` |
| `:float` | `REAL` | `DOUBLE PRECISION` | `DOUBLE` |

`id()` is an auto-incrementing 64-bit key. `:int` is 64 bits on every database, so a `references` column always matches the key it points at. MySQL requires that, and it ignores a `REFERENCES` written on the column, so foreign keys go in as table constraints. `on_delete` is `:cascade`, `:set_null`, `:restrict` or `:no_action`. `primary_key([...])` makes a composite key. `unique([...])` adds a unique constraint. `index([...], name:, unique:)` adds an index, named `<table>_<columns>_idx` by default. `check(sql)` adds a `CHECK`. Every name must be a plain identifier.

`create(db)` runs `CREATE TABLE IF NOT EXISTS`, then creates each index the catalog doesn't already list (MySQL has no `CREATE INDEX IF NOT EXISTS`). So a retried migration is safe even where DDL commits on its own. `table.statements(:postgres)` returns the SQL without running it.

Changing a table later:

- `Mjolnir::Migrations.add_column(db, table, name, type, ...)` adds a column only if it's missing, and returns whether it did. It takes the options of `column` except `unique` and `primary_key`.
- `Mjolnir::Migrations.column?` and `index?` read the catalog. Probing with a failing `SELECT` aborts the migration's transaction on PostgreSQL.
- `Mjolnir::Migrations.missing_columns(db, schema)` lists the fields a schema declares that its table lacks: a start-up or test check that code and database agree.

## Notes

The default visitor targets SQLite; pass `Mjolnir::Repo.new(db, Arel::PostgreSQLVisitor.new())` for another dialect. Mjolnir keeps no identity map and no change tracking, and makes database access explicit. Query counts depend on the operation and
dialect: writes on databases without `RETURNING` may issue a follow-up read,
and preloads and transactions can execute several statements.
