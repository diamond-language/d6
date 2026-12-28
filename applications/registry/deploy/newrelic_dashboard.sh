#!/usr/bin/env bash
# Creates or updates the New Relic dashboard, alerts and alert email for the services on rolld6.codes.
# Run it in your own terminal:
#
#   bash newrelic_dashboard.sh
#
# It asks for a user key (it starts with NRAK-, from "API keys" in New Relic's user menu; not the
# license key the servers send with) and for the address alerts go to. Neither is stored here. Running
# it again updates what it made. For an account in Europe set NEW_RELIC_REGION=eu.
# DRY_RUN=1 prints every request instead, and asks for nothing.
set -euo pipefail

name="d6 services"
case "${NEW_RELIC_REGION:-us}" in
  us) api=https://api.newrelic.com/graphql ;;
  eu) api=https://api.eu.newrelic.com/graphql ;;
  *) echo "NEW_RELIC_REGION is us or eu" >&2; exit 1 ;;
esac
for tool in curl jq; do command -v "$tool" >/dev/null || { echo "This needs $tool." >&2; exit 1; }; done

if [[ -n "${DRY_RUN:-}" ]]; then
  key=dry-run; email=you@example.com
else
  read -rsp "New Relic user key (NRAK-...): " key; echo
  [[ "$key" == NRAK-* ]] || { echo "That isn't a user key; those start with NRAK-." >&2; exit 1; }
  read -rp "Email address for alerts (empty for none): " email
fi

# call QUERY VARIABLES prints the answer's data, or stops with New Relic's own words. The key goes to
# curl on a file descriptor, so it isn't in the process list.
call() {
  local body answer
  body=$(jq -n --arg query "$1" --argjson variables "$2" '{query: $query, variables: $variables}')
  if [[ -n "${DRY_RUN:-}" ]]; then jq -c . <<<"$body" >&2; echo '{}'; return; fi
  answer=$(curl -sS --max-time 30 -H @<(printf 'API-Key: %s\n' "$key") -H 'Content-Type: application/json' \
    --data-binary @- "$api" <<<"$body")
  if ! jq -e . >/dev/null 2>&1 <<<"$answer"; then echo "New Relic didn't answer with JSON." >&2; exit 1; fi
  if jq -e '(.errors // []) + ([.data | .. | objects | .errors? // empty | arrays | .[]]) | length > 0' >/dev/null <<<"$answer"; then
    echo "New Relic refused:" >&2
    jq -r '(.errors // []) + ([.data | .. | objects | .errors? // empty | arrays | .[]]) | .[] | "  " + (.message // .description // tostring)' <<<"$answer" >&2
    exit 1
  fi
  jq .data <<<"$answer"
}
pick() { jq -r "$1 // empty"; }

accounts=$(call '{ actor { accounts { id name } } }' '{}')
account="${NEW_RELIC_ACCOUNT:-}"
if [[ -n "${DRY_RUN:-}" ]]; then account=1; fi
if [[ -z "$account" ]]; then
  if [[ $(jq '.actor.accounts | length' <<<"$accounts") != 1 ]]; then
    echo "This key reaches these accounts; run again with NEW_RELIC_ACCOUNT=ID:" >&2
    jq -r '.actor.accounts[] | "  \(.id)  \(.name)"' <<<"$accounts" >&2
    exit 1
  fi
  account=$(jq '.actor.accounts[0].id' <<<"$accounts")
fi

# ---- The dashboard. Each line is: page | kind | width | title | query. ----
widgets() { cat <<'W'
Overview|billboard|12|Last hour|SELECT count(http.server.request.duration) AS 'requests', percentile(http.server.request.duration, 95) * 1000 AS 'p95 ms', filter(count(http.server.request.duration), WHERE numeric(http.response.status_code) >= 500) AS 'server errors' FROM Metric SINCE 1 hour ago
Overview|line|6|Requests a minute|SELECT rate(count(http.server.request.duration), 1 minute) FROM Metric FACET service.name TIMESERIES
Overview|line|6|Request time, 95th percentile (s)|SELECT percentile(http.server.request.duration, 95) FROM Metric FACET service.name TIMESERIES
Overview|line|6|Time in the queue, 95th percentile (s)|SELECT percentile(http.server.queue.duration, 95) FROM Metric FACET service.name TIMESERIES
Overview|line|6|Worker delay, 95th percentile (s)|SELECT percentile(worker.delay, 95) FROM Metric FACET service.name TIMESERIES
Overview|line|4|Server errors|SELECT filter(count(http.server.request.duration), WHERE numeric(http.response.status_code) >= 500) FROM Metric FACET service.name TIMESERIES
Overview|line|4|Memory (MB)|SELECT latest(process.memory.usage) / 1e6 FROM Metric FACET service.name TIMESERIES
Overview|line|4|CPU seconds a minute|SELECT rate(sum(process.cpu.time), 1 minute) FROM Metric FACET service.name TIMESERIES
Deploys|table|12|Deploys and rollbacks|SELECT service.name, name, deployment.status, service.version, process.runtime.version, duration.ms / 1000 AS 'seconds', trace.id FROM Span WHERE deployment.status IS NOT NULL SINCE 1 week ago LIMIT 100
Deploys|table|12|Running now|SELECT latest(service.version) AS 'application', latest(process.runtime.version) AS 'd6', latest(process.uptime) / 3600 AS 'hours up' FROM Metric WHERE service.version IS NOT NULL FACET service.name SINCE 10 minutes ago
Deploys|line|6|Request time by version, 95th percentile (s)|SELECT percentile(http.server.request.duration, 95) FROM Metric FACET service.name, service.version TIMESERIES SINCE 1 day ago
Deploys|line|6|Server errors by version|SELECT filter(count(http.server.request.duration), WHERE numeric(http.response.status_code) >= 500) FROM Metric FACET service.name, service.version TIMESERIES SINCE 1 day ago
Deploys|bar|12|Time by step, average (s)|SELECT average(duration.ms) / 1000 FROM Span WHERE deployment.name IS NOT NULL AND deployment.status IS NULL FACET name SINCE 1 week ago
GraphQL|table|12|Operations|SELECT count(http.server.request.duration) AS 'requests', average(http.server.request.duration) * 1000 AS 'average ms', percentile(http.server.request.duration, 95) * 1000 AS 'p95 ms' FROM Metric WHERE graphql.root_field IS NOT NULL FACET service.name, graphql.root_field LIMIT 50 SINCE 1 day ago
GraphQL|line|6|Time by stage (s)|SELECT average(graphql.stage.duration) FROM Metric FACET graphql.stage TIMESERIES
GraphQL|bar|6|Errors by code|SELECT count(http.server.request.duration) FROM Metric WHERE graphql.error_code IS NOT NULL FACET service.name, graphql.error_code SINCE 1 day ago
GraphQL|table|6|SQL queries in one request|SELECT average(graphql.request.queries) AS 'average', max(graphql.request.queries) AS 'most', average(graphql.request.sql_time) * 1000 AS 'SQL ms' FROM Metric FACET service.name, graphql.root_field LIMIT 50 SINCE 1 day ago
GraphQL|line|6|SQL statement time, 95th percentile (s)|SELECT percentile(db.client.operation.duration, 95) FROM Metric FACET service.name, db.operation.name TIMESERIES
Traces|table|12|Slowest requests|SELECT duration.ms, service.name, name, request_id, trace.id FROM Span WHERE span.kind = 'server' AND service.name != 'nginx' AND duration.ms > 100 SINCE 1 day ago LIMIT 100
Traces|line|6|At nginx, 95th percentile (ms)|SELECT percentile(duration.ms, 95) FROM Span WHERE service.name = 'nginx' FACET name TIMESERIES
Traces|table|6|Steps that take the most time|SELECT sum(duration.ms) AS 'total ms', average(duration.ms) AS 'average ms', count(*) FROM Span WHERE span.kind != 'server' AND deployment.name IS NULL FACET service.name, name LIMIT 50 SINCE 1 day ago
Contents|table|3|Accounts|SELECT latest(goblin.accounts) AS 'Goblin', latest(summit.accounts) AS 'Summit' FROM Metric SINCE 1 hour ago
Contents|table|3|WhatUp|SELECT latest(whatup.accounts) AS 'accounts', latest(whatup.events) AS 'events', latest(whatup.attendances) AS 'going' FROM Metric SINCE 1 hour ago
Contents|bar|3|Skindicate accounts|SELECT latest(skindicate.accounts) FROM Metric FACET origin SINCE 1 hour ago
Contents|bar|3|Pheint accounts|SELECT latest(pheint.accounts) FROM Metric FACET kind SINCE 1 hour ago
Contents|line|6|Skindicate downloads and favorites|SELECT latest(skindicate.downloads), latest(skindicate.favorites) FROM Metric TIMESERIES SINCE 1 week ago
Contents|line|6|Goblin messages|SELECT latest(goblin.messages) FROM Metric TIMESERIES SINCE 1 week ago
Contents|line|4|Mail waiting|SELECT latest(mail.waiting) FROM Metric FACET service.name TIMESERIES
Contents|line|4|Moderation waiting|SELECT latest(skindicate.moderation.waiting) FROM Metric FACET queue TIMESERIES
Contents|line|4|Database size (MB)|SELECT latest(database.file.size) / 1e6 FROM Metric WHERE file = 'main' FACET service.name TIMESERIES SINCE 1 week ago
W
}
# Lays each page out left to right in New Relic's 12 columns, three rows to a widget.
dashboard=$(widgets | jq -Rn --arg name "$name" --argjson account "$account" '
  [inputs | split("|") | {page: .[0], kind: .[1], width: (.[2] | tonumber), title: .[3], query: .[4]}]
  | reduce .[] as $w ({order: [], pages: {}};
      (if .pages[$w.page] then . else .order += [$w.page] | .pages[$w.page] = {column: 1, row: 1, widgets: []} end)
      | .pages[$w.page] |= (
          (if .column + $w.width > 13 then .column = 1 | .row += 3 else . end)
          | .widgets += [{title: $w.title, visualization: {id: ("viz." + $w.kind)},
              layout: {column: .column, row: .row, width: $w.width, height: 3},
              rawConfiguration: {nrqlQueries: [{accountIds: [$account], query: $w.query}]}}]
          | .column += $w.width))
  | . as $all
  | {name: $name, permissions: "PUBLIC_READ_WRITE", pages: [.order[] | {name: ., widgets: $all.pages[.].widgets}]}')

found=$(call 'query($search: String!) { actor { entitySearch(query: $search) { results { entities { guid name accountId } } } } }' \
  "$(jq -n --arg search "type = 'DASHBOARD' AND name = '$name'" '{search: $search}')")
guid=$(jq -r --arg name "$name" --argjson account "$account" \
  '[.actor.entitySearch.results.entities[]? | select(.name == $name and .accountId == $account)][0].guid // empty' <<<"$found")
if [[ -n "$guid" ]]; then
  call 'mutation($guid: EntityGuid!, $dashboard: DashboardInput!) { dashboardUpdate(guid: $guid, dashboard: $dashboard) {
    entityResult { guid } errors { description type } } }' \
    "$(jq -n --arg guid "$guid" --argjson dashboard "$dashboard" '{guid: $guid, dashboard: $dashboard}')" >/dev/null
  echo "Updated the dashboard \"$name\"."
else
  call 'mutation($account: Int!, $dashboard: DashboardInput!) { dashboardCreate(accountId: $account, dashboard: $dashboard) {
    entityResult { guid } errors { description type } } }' \
    "$(jq -n --argjson account "$account" --argjson dashboard "$dashboard" '{account: $account, dashboard: $dashboard}')" >/dev/null
  echo "Made the dashboard \"$name\"."
fi

# ---- The alerts. Each line is: name | above | for how many seconds | query. ----
conditions() { cat <<'C'
Mail is stuck|1800|300|SELECT latest(mail.oldest_age) FROM Metric FACET service.name
Something waits for a moderator|0|3600|SELECT latest(skindicate.moderation.waiting) FROM Metric FACET queue
Workers are held up|1|300|SELECT percentile(worker.delay, 95) FROM Metric FACET service.name
Requests wait in the queue|0.5|300|SELECT percentile(http.server.queue.duration, 95) FROM Metric FACET service.name
Requests fail|2|180|SELECT filter(count(http.server.request.duration), WHERE numeric(http.response.status_code) >= 500) FROM Metric FACET service.name
Memory is high|300|600|SELECT latest(process.memory.usage) / 1e6 FROM Metric FACET service.name
A service went quiet|-|600|SELECT count(process.uptime) FROM Metric FACET service.name
C
}
in_account='$account: Int!'
policy=$(call "query($in_account, \$name: String!) { actor { account(id: \$account) { alerts { policiesSearch(searchCriteria: {name: \$name}) { policies { id name } } } } } }" \
  "$(jq -n --argjson account "$account" --arg name "$name" '{account: $account, name: $name}')" |
  pick "[.actor.account.alerts.policiesSearch.policies[]? | select(.name == \"$name\")][0].id")
if [[ -z "$policy" ]]; then
  policy=$(call "mutation($in_account, \$policy: AlertsPolicyInput!) { alertsPolicyCreate(accountId: \$account, policy: \$policy) { id } }" \
    "$(jq -n --argjson account "$account" --arg name "$name" '{account: $account, policy: {name: $name, incidentPreference: "PER_CONDITION_AND_TARGET"}}')" |
    pick .alertsPolicyCreate.id)
fi
if [[ -n "${DRY_RUN:-}" ]]; then policy=2; fi

existing=$(call "query($in_account, \$policy: ID!) { actor { account(id: \$account) { alerts { nrqlConditionsSearch(searchCriteria: {policyId: \$policy}) { nrqlConditions { id name } } } } } }" \
  "$(jq -n --argjson account "$account" --arg policy "$policy" '{account: $account, policy: $policy}')")
while IFS='|' read -r title above seconds query; do
  # "-" is an alert for silence only: its count is never below zero, so just the lost signal opens it.
  condition=$(jq -n --arg title "$title" --arg above "$above" --argjson seconds "$seconds" --arg query "$query" '
    ($above == "-") as $quiet
    | {name: $title, enabled: true, nrql: {query: $query}, valueFunction: "SINGLE_VALUE", violationTimeLimitSeconds: 86400,
       signal: {aggregationWindow: 60, aggregationMethod: "EVENT_FLOW", aggregationDelay: 120, fillOption: "NONE"},
       terms: [{threshold: (if $quiet then 0 else ($above | tonumber) end), thresholdDuration: (if $quiet then 300 else $seconds end),
         thresholdOccurrences: "ALL", operator: (if $quiet then "BELOW" else "ABOVE" end), priority: "CRITICAL"}],
       expiration: {expirationDuration: (if $quiet then $seconds else 1800 end), openViolationOnExpiration: $quiet,
         closeViolationsOnExpiration: ($quiet | not)}}')
  id=$(jq -r --arg title "$title" '[.actor.account.alerts.nrqlConditionsSearch.nrqlConditions[]? | select(.name == $title)][0].id // empty' <<<"$existing")
  if [[ -n "$id" ]]; then
    call "mutation($in_account, \$id: ID!, \$condition: AlertsNrqlConditionUpdateStaticInput!) { alertsNrqlConditionStaticUpdate(accountId: \$account, id: \$id, condition: \$condition) { id } }" \
      "$(jq -n --argjson account "$account" --arg id "$id" --argjson condition "$condition" '{account: $account, id: $id, condition: $condition}')" >/dev/null
  else
    call "mutation($in_account, \$policy: ID!, \$condition: AlertsNrqlConditionStaticInput!) { alertsNrqlConditionStaticCreate(accountId: \$account, policyId: \$policy, condition: \$condition) { id } }" \
      "$(jq -n --argjson account "$account" --arg policy "$policy" --argjson condition "$condition" '{account: $account, policy: $policy, condition: $condition}')" >/dev/null
  fi
  echo "Alert: $title"
done < <(conditions)

# ---- Email. A destination (the address), a channel to it, and a workflow from the policy to the channel. ----
if [[ -z "$email" ]]; then echo "No email address, so the alerts only show in New Relic."; exit 0; fi
workflow=$(call "query($in_account, \$name: String!) { actor { account(id: \$account) { aiWorkflows { workflows(filters: {name: \$name}) { entities { id name } } } } } }" \
  "$(jq -n --argjson account "$account" --arg name "$name" '{account: $account, name: $name}')" |
  pick "[.actor.account.aiWorkflows.workflows.entities[]? | select(.name == \"$name\")][0].id")
if [[ -n "$workflow" ]]; then
  echo "Alert email was set up before; change the address under Alerts > Destinations."; exit 0
fi
destination=$(call "mutation($in_account, \$destination: AiNotificationsDestinationInput!) { aiNotificationsCreateDestination(accountId: \$account, destination: \$destination) { destination { id } } }" \
  "$(jq -n --argjson account "$account" --arg name "$name" --arg email "$email" \
    '{account: $account, destination: {type: "EMAIL", name: $name, properties: [{key: "email", value: $email}]}}')" |
  pick .aiNotificationsCreateDestination.destination.id)
if [[ -n "${DRY_RUN:-}" ]]; then destination=3; fi
[[ -n "$destination" ]] || { echo "New Relic didn't accept that address. The dashboard and alerts are in place." >&2; exit 1; }
channel=$(call "mutation($in_account, \$channel: AiNotificationsChannelInput!) { aiNotificationsCreateChannel(accountId: \$account, channel: \$channel) { channel { id } } }" \
  "$(jq -n --argjson account "$account" --arg name "$name" --arg destination "$destination" \
    '{account: $account, channel: {type: "EMAIL", name: $name, destinationId: $destination, product: "IINT", properties: []}}')" |
  pick .aiNotificationsCreateChannel.channel.id)
if [[ -n "${DRY_RUN:-}" ]]; then channel=4; fi
[[ -n "$channel" ]] || { echo "New Relic didn't make the email channel. The dashboard and alerts are in place." >&2; exit 1; }
call "mutation($in_account, \$workflow: AiWorkflowsCreateWorkflowInput!) { aiWorkflowsCreateWorkflow(accountId: \$account, createWorkflowData: \$workflow) { workflow { id } errors { description type } } }" \
  "$(jq -n --argjson account "$account" --arg name "$name" --arg channel "$channel" --arg policy "$policy" '
    {account: $account, workflow: {name: $name, workflowEnabled: true, destinationsEnabled: true, enrichmentsEnabled: false,
      mutingRulesHandling: "DONT_NOTIFY_FULLY_MUTED_ISSUES",
      issuesFilter: {name: $name, type: "FILTER", predicates: [{attribute: "labels.policyIds", operator: "EXACTLY_MATCHES", values: [$policy]}]},
      destinationConfigurations: {channelId: $channel, notificationTriggers: ["ACTIVATED", "CLOSED"]}}}')" >/dev/null
echo "Alerts go to that address."
