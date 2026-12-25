# arel

Build SQL queries from an immutable expression tree with dialect-specific rendering.

## Installation

A project needs a `Cutfile` first: `facet new` creates one along with the project, and
`facet init` adds one to an existing directory (see the [package guide](https://github.com/diamond-language/d6/blob/main/docs/packages.md)).
Then, from the project directory:

```sh
facet add arel
facet install
```

This installs the cut into `cuts/arel/`; load it with `require_cut "arel"`.

## Usage

```ruby
require_cut "arel"

people = Arel.table("people")
query = Arel.from(people).project([
  people.column("name"),
  people.column("age")
])
active = people.column("active").eq(true)
adult = people.column("age").gteq(18)
query = query.where(active.and_also(adult))
query = query.order(people.column("name").asc()).take(20).skip(5)

sql, params = query.to_sql()
# SELECT "people"."name", "people"."age" FROM "people"
# WHERE ("people"."active" = ? AND "people"."age" >= ?)
# ORDER BY "people"."name" ASC LIMIT ? OFFSET ?
# params: [true, 18, 20, 5]
```

## Running queries

Queries execute against an open connection. This program creates a table, inserts, selects,
updates, and deletes through Arel:

```ruby
require_cut "arel"
require_cut "sqlite3"

db = SQLite3.open(":memory:")
db.execute("CREATE TABLE people (id INTEGER PRIMARY KEY, name TEXT, age INTEGER, active INTEGER)")

people = Arel.table("people")
Arel.insert_into(people).values({"name": "Ada", "age": 36, "active": true}).execute(db)

adults = Arel.from(people).where(people.column("age").gteq(18)).order(people.column("name").asc())
adults.to_a(db)
# => [{"id": 1, "name": "Ada", "age": 36, "active": 1}]

Arel.update(people).set({"age": 37}).where(people.column("name").eq("Ada")).execute(db)
Arel.delete_from(people).where(people.column("age").lt(18)).execute(db)
```

Running a query prepares its SQL once per connection and reuses the statement. Those
statements keep the connection open, even after `close()`. Keep one connection per thread
or worker where you can. If you close connections as you go, call
`Arel::PreparedStatements.release(db)` before `db.close()`. In any case, statements are kept
for at most 16 connections per thread: caching a 17th closes the oldest one's statements.

```ruby
require_cut "sqlite3"

db = SQLite3.open(":memory:")
Arel.from(people).to_a(db)
Arel::PreparedStatements.release(db)
db.close()
```

## Totals and grouping

`Arel.count`, `count_distinct`, `sum`, `avg`, `min` and `max` build aggregate functions, and
`Arel.as` names a result column. Combine them with `group` (and `having`) for per-group totals:

```ruby
require_cut "arel"
require_cut "sqlite3"

db = SQLite3.open(":memory:")
db.execute("CREATE TABLE spending (id INTEGER PRIMARY KEY, category TEXT, cents INTEGER)")
db.execute("INSERT INTO spending (category, cents) VALUES ('food', 450), ('food', 1200), ('rent', 90000)")

spending = Arel.table("spending")
total = Arel.sum(spending.column("cents"))
by_category = Arel.from(spending)
  .project([spending.column("category"), Arel.as(total, "total"), Arel.as(Arel.count(spending.column("id")), "rows")])
  .group([spending.column("category")])
  .order(Arel.desc(total))
by_category.to_a(db)
# => [{"category": "rent", "total": 90000, "rows": 1}, {"category": "food", "total": 1650, "rows": 2}]
```

`Arel.function(name, arguments)` calls any other SQL function; a String, number, Bool or `nil`
argument is bound as a parameter. `Arel.sql(fragment, params)` writes a fragment as is (never
from user input).

Functions, arithmetic and scalar subqueries combine: `add(value)` binds `value`, and
`add_expression(expression)` writes another expression in its place. A correlated count can
be part of a sort key:

```ruby
players = Arel.from(scores).project(Arel.count(scores.column("id")))
  .where(scores.column("game_id").eq(games.column("id"))).correlate(games)
activity = Arel.scalar(players).multiply(2).add_expression(games.column("boost"))
Arel.from(games).order(activity.desc())
```

Most applications put a repository on top of this; see [`active_record`](https://github.com/diamond-language/d6/tree/main/packages/active_record).

## Notes

`to_sql(visitor)` returns SQL and ordered bind values. The default visitor targets SQLite; pass `PostgreSQLVisitor`, `MariaDBVisitor`, or `MySQLVisitor` for those dialects. See [VISITORS.md](https://github.com/diamond-language/d6/blob/main/packages/arel/VISITORS.md) for the renderer protocol.

## Type contracts

Query pagination accessors return `Int | Nil`; table aliases and ordering NULL
placement return `String | Nil`. `Query#count` and write `execute` methods return
`Int`, while statement `to_a` methods return `Array`. Connection decorators must
preserve those query and execution result types.

Write-statement constructors check collection state (`Array`), assignment maps
(`Hash | Nil`), and Boolean flags.
Defaults, explicit `false`, and zero pagination remain valid. Query operands,
visitors, expression children, bound values, and extensible query/node returns
remain dynamic.
The annotation audit and measurements are tracked in
[the ORM annotation notes](https://github.com/diamond-language/d6/blob/main/docs/internal/orm-return-annotations.md).
