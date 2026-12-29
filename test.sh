#!/bin/bash
# Starts everything on separate ports, checks the behaviour, then stops it all.
cd "$(dirname "$0")" || exit 1
port=${TEST_PORT:-12809}  # uses this port and the next three
export NAMING_ADDRESS=127.0.0.1:$port INVENTORY_PORT=$((port + 1)) ORDERS_PORT=$((port + 2))
export NAMING_POD_PORT=$((port + 3))
logs=$(mktemp -d)
export NAMES_DIR=$logs/names  # never touch the real saved names
pids=()
failures=0

cleanup() {
  [ ${#pids[@]} -gt 0 ] && kill "${pids[@]}" 2>/dev/null
  wait 2>/dev/null
}
trap cleanup EXIT

restart() {  # restart <index in pids> <component> <signal>
  kill "-$3" "${pids[$1]}"; wait "${pids[$1]}" 2>/dev/null
  ./run.sh "$2" > "$logs/$2.log" 2>&1 &
  pids[$1]=$!
  # The old name is still listed, so wait for the server's own ready message.
  for _ in $(seq 50); do grep -q ready "$logs/$2.log" && return; sleep 0.1; done
  echo "FAIL  $2 did not restart:"; cat "$logs/$2.log"; exit 1
}

restart_naming() {  # restart_naming <signal>
  kill "-$1" "${pids[0]}"; wait "${pids[0]}" 2>/dev/null
  ./run.sh naming > "$logs/naming.log" 2>&1 &
  pids[0]=$!
  for _ in $(seq 50); do
    ./run.sh names 2>&1 | grep -q "^Naming Service:" && return
    sleep 0.1
  done
  echo "FAIL  naming did not restart:"; cat "$logs/naming.log"; exit 1
}

start() {  # start <component> <text to look for in the name list>
  ./run.sh "$1" > "$logs/$1.log" 2>&1 &
  pids+=($!)
  for _ in $(seq 50); do
    kill -0 $! 2>/dev/null || break
    ./run.sh names 2>&1 | grep -q "$2" && return
    sleep 0.2
  done
  echo "FAIL  $1 did not start:"; cat "$logs/$1.log"; exit 1
}

check() {  # check <description> <expected exit code> <expected text> <client args>
  local output code
  output=$(./run.sh client "$4" "$5" 2>&1); code=$?
  if [ $code -eq "$2" ] && [[ $output == *"$3"* ]]; then
    echo "ok    $1"
  else
    echo "FAIL  $1 (exit $code)"; echo "$output"; failures=$((failures + 1))
  fi
}

for p in $port $INVENTORY_PORT $ORDERS_PORT $NAMING_POD_PORT; do
  if nc -z 127.0.0.1 "$p" 2>/dev/null; then
    echo "Port $p is in use. Try: TEST_PORT=$((port + 10)) ./test.sh"; exit 1
  fi
done

start naming "^Naming Service:"
start inventory Inventory
start orders OrderService

check "order accepted and callback received" 0 "order 1 is SHIPPED" widget 4
check "stock is remembered between orders"   1 "only 6 x widget left" widget 7
check "unknown item refused"                 1 "no such item" sprocket 1
check "bad quantity refused"                 1 "bad quantity" widget -1
check "server still works after refusals"    0 "order 2 is SHIPPED" gadget 3

# The order server keeps running here and must reach the new Inventory by itself.
restart 1 inventory TERM
check "orders work after Inventory restarts" 0 "order 3 is SHIPPED" widget 10
restart 1 inventory KILL
check "orders work after Inventory crashes"  0 "order 4 is SHIPPED" widget 8
restart 2 orders KILL
check "orders work after order server crashes" 0 "order 1 is SHIPPED" gadget 1

# The servers keep running and don't re-register, so the names must come from disk.
restart_naming TERM
check "names survive a Naming Service restart" 0 "is SHIPPED" widget 1
restart_naming KILL
check "names survive a Naming Service crash"   0 "is SHIPPED" widget 1
restart 1 inventory TERM
check "servers can still re-register"          0 "is SHIPPED" widget 1

for i in 2 1; do  # both servers should stop cleanly when asked
  kill "${pids[$i]}"; wait "${pids[$i]}"; code=$?
  if [ $code -eq 0 ]; then echo "ok    server stopped cleanly"
  else echo "FAIL  server exit code $code"; failures=$((failures + 1)); fi
done
unset 'pids[2]' 'pids[1]'

if [ $failures -gt 0 ]; then echo "$failures failed, logs in $logs"; exit 1; fi
rm -r "$logs"
echo "All passed"
