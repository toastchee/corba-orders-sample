#!/bin/bash
# Starts one component. Every address is passed in here, none are in the C++.
cd "$(dirname "$0")" || exit 1
TAO_HOME=${TAO_HOME:-$(cd ../tao && pwd)}
export ACE_ROOT=$TAO_HOME TAO_ROOT=$TAO_HOME/TAO

NAMING_ADDRESS=${NAMING_ADDRESS:-127.0.0.1:2809}
# 127.0.0.1 keeps everything private to this Mac.
HOST=127.0.0.1
# Servers need fixed ports, because the port is part of every saved reference.
INVENTORY_PORT=${INVENTORY_PORT:-9001}
ORDERS_PORT=${ORDERS_PORT:-9002}
# From inside a pod, 127.0.0.1 is the pod, not this Mac. So the Naming Service also
# listens on a second port, which it advertises under the name pods use for the Mac.
NAMING_POD_PORT=${NAMING_POD_PORT:-2810}
# The Naming Service saves its names here, so they survive a restart.
NAMES_DIR=${NAMES_DIR:-data/names}

FIND_NAMING=(-ORBInitRef "NameService=corbaloc:iiop:$NAMING_ADDRESS/NameService")

component=$1
shift
case $component in
  naming)    mkdir -p "$NAMES_DIR" || exit 1
             exec "$TAO_ROOT/orbsvcs/Naming_Service/tao_cosnaming" -m 0 -u "$NAMES_DIR" \
               -ORBListenEndpoints "iiop://$NAMING_ADDRESS" \
               -ORBListenEndpoints "iiop://$HOST:$NAMING_POD_PORT/hostname_in_ior=host.docker.internal" ;;
  inventory) exec bin/inventory_server -ORBListenEndpoints "iiop://$HOST:$INVENTORY_PORT" "${FIND_NAMING[@]}" ;;
  orders)    exec bin/order_server -ORBListenEndpoints "iiop://$HOST:$ORDERS_PORT" "${FIND_NAMING[@]}" ;;
  # No port: the client's callback address is temporary, so any free port will do.
  client)    exec bin/client -ORBListenEndpoints "iiop://$HOST" "${FIND_NAMING[@]}" "$@" ;;
  names)     exec "$TAO_HOME/bin/tao_nslist" "${FIND_NAMING[@]}" ;;
  *) echo "usage: ./run.sh naming | inventory | orders | client <item> <quantity> | names" >&2; exit 2 ;;
esac
