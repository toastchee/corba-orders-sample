# CORBA order sample (TAO)

    client --place_order--> order_server --reserve--> inventory_server
    client <--status_changed-- order_server

All of them find each other through the Naming Service (`tao_cosnaming`).

## Run it

Build with `make`, then use one terminal tab each, in this order:

    ./run.sh naming
    ./run.sh inventory
    ./run.sh orders
    ./run.sh client widget 2

`./run.sh names` lists what is registered. Ctrl+C stops a component.
`make test` checks everything automatically on separate ports.

Stock starts at 10 widgets and 3 gadgets and lives in memory.

## Files

- `idl/Orders.idl`: the interfaces between components
- `src/`: the two servers, the client, and shared helpers
- `run.sh`: all addresses and ORB options

## Surviving restarts

Either server can restart or crash without restarting the other. That needs:

- a persistent POA with a fixed object ID (`activate_persistent` in `src/common.h`)
- a fixed port (`run.sh`): naming 2809, inventory 9001, orders 9002

The Naming Service can restart too: it saves its names in `data/names`. To start
with an empty list, stop it and delete that folder. Servers that are no longer
running stay listed.

## Inventory in Kubernetes

Everything else still runs on the Mac. Don't run `./run.sh inventory` as well.

    docker build --target inventory -t corba-inventory:v1 .
    ./run.sh naming                        # first tab
    kubectl apply -f k8s/inventory.yaml    # instead of ./run.sh inventory
    ./run.sh orders                        # second tab
    ./run.sh client widget 2

How the two sides find each other:

- Mac to pod: Inventory advertises 127.0.0.1:9001, where its Service appears.
- Pod to Mac: the Naming Service advertises a second address,
  host.docker.internal:2810, that works from inside a pod.

`kubectl delete -f k8s/inventory.yaml` removes it.

## Known limitations

- Stock and order numbers live in memory, so they reset with their server.
- The Mac programs listen on 127.0.0.1 only, but Docker Desktop opens the pod's
  port 9001 on every network interface while the Service exists.
- Calls have no timeout, so a lost connection can block an order for minutes.

## TAO

`../tao` is ACE+TAO 8.0.8, built from `../tao/TAO/lab.mwc` with only the needed
parts. It uses TAO's macOS 12 build settings, the newest it has.
